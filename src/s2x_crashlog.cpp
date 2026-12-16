#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <string>

#include "s2x.h"
#include "s2x_crashlog.h"
#include "s2x_hot.h"

namespace
{
    s2cl::Mod g_mods[3];
    int g_nm = 0;
    int g_self = -1;
    HANDLE g_log = INVALID_HANDLE_VALUE;
    PVOID g_veh = nullptr;
    std::atomic<bool> g_on{false};
    SRWLOCK g_lk = SRWLOCK_INIT;
    s2cl::Seen g_seen;

    bool code_range(HMODULE h, const char* name, s2cl::Mod& out)
    {
        if (!h) return false;
        auto* base = reinterpret_cast<uint8_t*>(h);
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
        auto* s = IMAGE_FIRST_SECTION(nt);
        for (int i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++s)
            if (std::memcmp(s->Name, ".text", 5) == 0)
            {
                out.name = name;
                out.base = reinterpret_cast<uint64_t>(base);
                out.lo = out.base + s->VirtualAddress;
                out.hi = out.lo + s->Misc.VirtualSize;
                return true;
            }
        return false;
    }

    HMODULE self_module()
    {
        HMODULE h = nullptr;
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&self_module), &h);
        return h;
    }

    std::wstring ue4ss_log()
    {
        HMODULE m = GetModuleHandleW(L"UE4SS.dll");
        if (!m) return {};
        wchar_t b[MAX_PATH] = {};
        DWORD n = GetModuleFileNameW(m, b, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) return {};
        std::wstring p(b, n);
        size_t s = p.find_last_of(L"\\/");
        return s == std::wstring::npos ? std::wstring() : p.substr(0, s + 1) + L"UE4SS.log";
    }

    int scan(const CONTEXT* c, uint64_t* out, int cap)
    {
        auto* tib = reinterpret_cast<NT_TIB*>(NtCurrentTeb());
        uint64_t lo = c->Rsp, hi = reinterpret_cast<uint64_t>(tib->StackBase);
        if (lo < reinterpret_cast<uint64_t>(tib->StackLimit) || lo >= hi) return 0;
        int nw = (int)((hi - lo) / 8);
        if (nw > s2cl::kScanWords) nw = s2cl::kScanWords;
        __try { return s2cl::hits(reinterpret_cast<const uint64_t*>(lo), nw, g_mods, g_nm, out, cap); }
        __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
    }

    void write_line(const char* text, int len)
    {
        if (g_log == INVALID_HANDLE_VALUE || len <= 0) return;
        SYSTEMTIME st;
        GetLocalTime(&st);
        char pre[48];
        int pn = std::snprintf(pre, sizeof pre, "[%04u-%02u-%02u %02u:%02u:%02u.%03u0000] ", st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
        DWORD put = 0;
        if (pn > 0) WriteFile(g_log, pre, (DWORD)pn, &put, nullptr);
        WriteFile(g_log, text, (DWORD)len, &put, nullptr);
        WriteFile(g_log, "\n", 1, &put, nullptr);
        FlushFileBuffers(g_log);
    }

    LONG CALLBACK veh(EXCEPTION_POINTERS* e)
    {
        if (!g_on.load(std::memory_order_relaxed) || !e || !e->ExceptionRecord || !e->ContextRecord) return EXCEPTION_CONTINUE_SEARCH;
        const EXCEPTION_RECORD* r = e->ExceptionRecord;
        if (r->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) return EXCEPTION_CONTINUE_SEARCH;
        uint64_t ip = reinterpret_cast<uint64_t>(r->ExceptionAddress);
        if (g_self >= 0 && s2cl::mod_of(ip, g_mods, g_nm) == g_self) return EXCEPTION_CONTINUE_SEARCH;
        if (!TryAcquireSRWLockExclusive(&g_lk)) return EXCEPTION_CONTINUE_SEARCH;
        if (s2cl::take(g_seen, ip))
        {
            uint64_t hs[s2cl::kMaxHits];
            int nh = scan(e->ContextRecord, hs, s2cl::kMaxHits);
            uint64_t rw = r->NumberParameters >= 2 ? r->ExceptionInformation[0] : 99;
            uint64_t addr = r->NumberParameters >= 2 ? r->ExceptionInformation[1] : 0;
            char b[1600];
            int n = s2cl::line(b, sizeof b, rw, addr, ip, (unsigned)GetCurrentThreadId(), x0::on_game_thread(), hs, nh, g_mods, g_nm);
            write_line(b, n);
        }
        ReleaseSRWLockExclusive(&g_lk);
        return EXCEPTION_CONTINUE_SEARCH;
    }

    void down()
    {
        g_on = false;
        if (g_veh) RemoveVectoredExceptionHandler(g_veh);
        g_veh = nullptr;
        AcquireSRWLockExclusive(&g_lk);
        if (g_log != INVALID_HANDLE_VALUE) CloseHandle(g_log);
        g_log = INVALID_HANDLE_VALUE;
        ReleaseSRWLockExclusive(&g_lk);
    }

    void init()
    {
        g_nm = 0;
        if (code_range(GetModuleHandleW(nullptr), "exe", g_mods[g_nm])) ++g_nm;
        if (code_range(self_module(), "main", g_mods[g_nm])) g_self = g_nm++;
        if (code_range(GetModuleHandleW(L"UE4SS.dll"), "UE4SS", g_mods[g_nm])) ++g_nm;
        std::wstring path = ue4ss_log();
        if (!path.empty())
            g_log = CreateFileW(path.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        g_on = x0::fi("crashlog", 1) == 1;
        g_veh = AddVectoredExceptionHandler(0, &veh);
        x0::hot::on_shutdown([] { down(); });
        x0::on_flag(x0::Mod::x0, "crashlog", [](const std::string&, const x0::Val&, const x0::Val& after) { g_on = after.integer() == 1; });
        x0::logf("NOLA crashlog: crashlog=%d (1 = an access violation outside NolaNative writes its place and the return addresses on its stack to UE4SS.log, for crash reports without a dump; 0 = off) modules=%d handler=%s log=%s",
                 (int)g_on.load(), g_nm, g_veh ? "ok" : "erro", g_log != INVALID_HANDLE_VALUE ? "ok" : "erro");
    }

    void reg_init() { init(); }
    ::x0::ModReg g_reg(::x0::Mod::x0, "crashlog", &reg_init);
}
