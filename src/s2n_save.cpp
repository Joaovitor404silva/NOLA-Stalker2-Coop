#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <string>
#include <cwctype>
#include <Windows.h>
#ifndef S2N_SAVE_TEST
#include <LuaMadeSimple/LuaMadeSimple.hpp>
using namespace RC;
#endif

namespace s2n_save
{
    static SRWLOCK g_fl = SRWLOCK_INIT;
    static std::wstring g_folder = L"SaveGames";

    static auto folder() -> std::wstring
    {
        AcquireSRWLockShared(&g_fl);
        std::wstring f = g_folder;
        ReleaseSRWLockShared(&g_fl);
        return f;
    }

    static auto narrow(const std::wstring& w) -> std::string
    {
        if (w.empty()) return {};
        int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
        std::string s(n, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
        return s;
    }

    static auto suffix() -> std::wstring
    {
        std::wstring cl = GetCommandLineW() ? GetCommandLineW() : L"";
        std::wstring lo = cl;
        for (auto& c : lo) c = (wchar_t)std::towlower(c);
        const std::wstring key = L"-saveddirsuffix=";
        size_t p = lo.find(key);
        if (p == std::wstring::npos) return {};
        p += key.size();
        bool q = p < cl.size() && cl[p] == L'"';
        if (q) ++p;
        size_t e = p;
        while (e < cl.size() && (q ? cl[e] != L'"' : (cl[e] != L' ' && cl[e] != L'\t'))) ++e;
        return cl.substr(p, e - p);
    }

    static auto saved_dir() -> std::wstring
    {
        wchar_t buf[MAX_PATH * 2] = {};
        DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
        if (n == 0 || n >= sizeof(buf) / sizeof(buf[0])) return {};
        std::wstring d = std::wstring(buf, n) + L"\\Stalker2\\Saved";
        std::wstring s = suffix();
        if (!s.empty()) d += L"_" + s;
        return d + L"\\";
    }

    static auto stat(const std::wstring& p, ULONGLONG& mt, ULONGLONG& sz) -> bool
    {
        WIN32_FILE_ATTRIBUTE_DATA a{};
        if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) return false;
        mt = ((ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
        sz = ((ULONGLONG)a.nFileSizeHigh << 32) | a.nFileSizeLow;
        return true;
    }

    static auto scan(const std::wstring& dir, std::string& stamp) -> std::wstring
    {
        const wchar_t* plats[] = {L"STEAM", L"NULL"};
        std::wstring best, fo = folder();
        ULONGLONG bestMt = 0;
        stamp.clear();
        for (auto* pl : plats)
        {
            ULONGLONG mt = 0, sz = 0;
            bool ok = stat(dir + pl + L"\\" + fo + L"\\CampaignsSave.sav", mt, sz);
            if (!stamp.empty()) stamp += ";";
            stamp += narrow(pl) + "=" + (ok ? (std::to_string(mt) + ":" + std::to_string(sz)) : std::string("-"));
            if (ok && (best.empty() || mt > bestMt)) { best = pl; bestMt = mt; }
        }
        return best;
    }

    static auto data(const std::wstring& dir, const std::wstring& plat, bool all) -> std::string
    {
        if (plat.empty()) return {};
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW((dir + plat + L"\\" + folder() + L"\\Data\\*.sav").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return {};
        std::string out;
        ULONGLONG bestMt = 0;
        do
        {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            std::wstring nm = fd.cFileName;
            if (nm.size() > 4) nm.resize(nm.size() - 4);
            ULONGLONG mt = ((ULONGLONG)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
            if (all) { if (!out.empty()) out += ","; out += narrow(nm); }
            else if (out.empty() || mt > bestMt) { out = narrow(nm); bestMt = mt; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
        return out;
    }

    static auto is_file(const std::wstring& p) -> bool
    {
        DWORD a = GetFileAttributesW(p.c_str());
        return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
    }

    static auto has_saves(const std::wstring& d) -> bool
    {
        if (is_file(d + L"\\CampaignsSave.sav")) return true;
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW((d + L"\\Data\\*.sav").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) return false;
        bool any = false;
        do
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) any = true;
        while (!any && FindNextFileW(h, &fd));
        FindClose(h);
        return any;
    }

    // Copies src into dst without overwriting anything; follows linked folders (depth cap). n counts copied files, fail the ones that could not be copied.
    static auto copy_tree(const std::wstring& src, const std::wstring& dst, int& n, int& fail, int depth) -> void
    {
        if (depth > 8) { ++fail; return; }
        if (!CreateDirectoryW(dst.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) { ++fail; return; }
        WIN32_FIND_DATAW fd{};
        HANDLE h = FindFirstFileW((src + L"\\*").c_str(), &fd);
        if (h == INVALID_HANDLE_VALUE) { if (GetLastError() != ERROR_FILE_NOT_FOUND) ++fail; return; }
        do
        {
            std::wstring nm = fd.cFileName;
            if (nm == L"." || nm == L"..") continue;
            std::wstring s = src + L"\\" + nm, d = dst + L"\\" + nm;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { copy_tree(s, d, n, fail, depth + 1); continue; }
            if (nm.size() > 5 && nm.compare(nm.size() - 5, 5, L".part") == 0) continue;
            if (GetFileAttributesW(d.c_str()) != INVALID_FILE_ATTRIBUTES) continue;
            // copy beside the target and rename: a copy cut short by a crash never leaves a half file under the real name
            std::wstring part = d + L".part";
            if (!CopyFileW(s.c_str(), part.c_str(), FALSE)) { ++fail; continue; }
            if (MoveFileExW(part.c_str(), d.c_str(), MOVEFILE_WRITE_THROUGH)) ++n;
            else { DWORD e = GetLastError(); DeleteFileW(part.c_str()); if (e != ERROR_ALREADY_EXISTS && e != ERROR_FILE_EXISTS) ++fail; }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }

    static const wchar_t* kSeedMark = L"nola_seeded.txt";

    // One-time copy of the normal store into an empty co-op store, per platform folder (STEAM, NULL). Saves from before
    // v1.3.1 sit in the normal store; without this the co-op menu shows none of them. The marker file stops a second copy.
    static auto seed(const std::wstring& dir, const std::wstring& normal, const std::wstring& coop) -> std::string
    {
        std::string note;
        const wchar_t* plats[] = {L"STEAM", L"NULL"};
        for (auto* pl : plats)
        {
            std::wstring a = dir + pl + L"\\" + normal, b = dir + pl + L"\\" + coop;
            std::string tag = narrow(pl) + "=";
            if (is_file(b + L"\\" + kSeedMark)) tag += "marcado";
            else if (!has_saves(a)) tag += "normal vazio";
            else
            {
                int n = 0, fail = 0;
                long long ms = 0;
                std::wstring busy = b + L"\\nola_seeding.txt";
                bool had = has_saves(b) && !is_file(busy);  // a copy cut short last time continues, it is not "co-op had saves"
                if (!had)
                {
                    CreateDirectoryW(b.c_str(), nullptr);
                    HANDLE f = CreateFileW(busy.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
                    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
                    else ++fail;
                    ULONGLONG t0 = GetTickCount64();
                    if (!fail) copy_tree(a, b, n, fail, 0);
                    ms = (long long)(GetTickCount64() - t0);
                }
                if (fail == 0)
                {
                    HANDLE f = CreateFileW((b + L"\\" + kSeedMark).c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
                    if (f != INVALID_HANDLE_VALUE)
                    {
                        const char t[] = "NOLA copied the normal saves into this co-op folder once. Delete this file to copy them again.\r\n";
                        DWORD w = 0;
                        WriteFile(f, t, (DWORD)(sizeof t - 1), &w, nullptr);
                        CloseHandle(f);
                        if (!had) DeleteFileW(busy.c_str());
                    }
                    else ++fail;
                }
                tag += had ? std::string("co-op ja tinha saves") : ("copiados " + std::to_string(n) + " em " + std::to_string(ms) + " ms");
                if (fail) tag += " falhas " + std::to_string(fail);
            }
            if (!note.empty()) note += "; ";
            note += tag;
        }
        return note;
    }

#ifndef S2N_SAVE_TEST
    static auto lua_info(const LuaMadeSimple::Lua& lua) -> int
    {
        std::wstring dir = saved_dir();
        if (dir.empty()) { lua.set_nil(); lua.set_string("LOCALAPPDATA ausente"); return 2; }
        std::string stamp;
        std::wstring plat = scan(dir, stamp);
        lua.set_string(narrow(dir));
        lua.set_string(stamp);
        lua.set_string(narrow(plat));
        lua.set_string(data(dir, plat, false));
        return 4;
    }

    static auto lua_list(const LuaMadeSimple::Lua& lua) -> int
    {
        std::wstring dir = saved_dir();
        std::string stamp;
        std::wstring plat = dir.empty() ? std::wstring() : scan(dir, stamp);
        lua.set_string(data(dir, plat, true));
        return 1;
    }
#endif
}

extern "C" bool s2n_save_api_info(std::string* dir, std::string* stamp, std::string* plat, std::string* newest)
{
    std::wstring d = s2n_save::saved_dir();
    if (d.empty()) return false;
    std::string st;
    std::wstring pl = s2n_save::scan(d, st);
    *dir = s2n_save::narrow(d);
    *stamp = st;
    *plat = s2n_save::narrow(pl);
    *newest = s2n_save::data(d, pl, false);
    return true;
}

extern "C" bool s2n_save_api_list(std::string* out)
{
    std::wstring d = s2n_save::saved_dir();
    std::string st;
    std::wstring pl = d.empty() ? std::wstring() : s2n_save::scan(d, st);
    *out = s2n_save::data(d, pl, true);
    return true;
}

extern "C" void s2n_save_api_set_folder(const std::wstring* f)
{
    if (!f || f->empty()) return;
    AcquireSRWLockExclusive(&s2n_save::g_fl);
    s2n_save::g_folder = *f;
    ReleaseSRWLockExclusive(&s2n_save::g_fl);
}

extern "C" bool s2n_save_api_seed(const std::wstring* normal, const std::wstring* coop, std::string* note)
{
    if (!normal || !coop || !note || normal->empty() || coop->empty() || *normal == *coop) return false;
    std::wstring d = s2n_save::saved_dir();
    if (d.empty()) return false;
    *note = s2n_save::seed(d, *normal, *coop);
    return true;
}

extern "C" bool s2n_save_api_folder(std::wstring* out)
{
    if (!out) return false;
    *out = s2n_save::folder();
    return true;
}

#ifndef S2N_SAVE_TEST
void s2n_save_register(RC::LuaMadeSimple::Lua& l)
{
    l.register_function("s2n_save_info", s2n_save::lua_info);
    l.register_function("s2n_save_list", s2n_save::lua_list);
}
#endif
