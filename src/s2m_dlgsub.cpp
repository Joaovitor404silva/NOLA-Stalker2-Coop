// dlgsub (#39): the joiner sees the subtitles of the host's conversations.
//
// Host: every subtitle the game shows goes through one native call, FUN_140c968da(channel, FString* speaker,
// FString* text, ...): the ambient voice-over path (FUN_140c966c4: speaker name + line text) and
// CinematicManager::OnSubtitleSectionStart (FUN_146affb3a) both post it to the same channel DAT_14a2c8640 that the
// SubtitleView widget (styles DialogueSubtitles / DialogueSubtitlesSpeaker) reads. A detour copies speaker and text;
// while the host is in a dialog window or a cutscene the line rides in the snapshots as tag SU.
//
// Joiner: a new line near the host (dlgsubr cm, the range of an ambient bark) is shown with the game's own subtitle
// call CinematicManager::OnSubtitleSectionStart(text, speaker) (localized lookup first, the raw text when there is
// no key, so the host's text shows as it is) and closed with OnSubtitleSectionEnd after its time. Never over the
// joiner's own dialog or cutscene (scene dialogs the joiner follows as its own copy, #115/#116). The voice of the line
// is already mirrored by wvoice (s2m_wshot.cpp).
#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <vector>

#include <polyhook2/Detour/x64Detour.hpp>
#include "s2x_hot.h"

#include "s2m_bodies.h"
#include "s2m_dlgsub_logic.h"
#include "s2m_lock.h"
#include "s2x.h"

namespace
{
    uint8_t* exe() { return reinterpret_cast<uint8_t*>(GetModuleHandleW(nullptr)); }

    bool eq_seh(const uint8_t* p, const uint8_t* b, size_t n)
    {
        __try { return std::memcmp(p, b, n) == 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    // FUN_140c968da (build 26123434): push one subtitle (speaker, text, flags) to the subtitle channel
    const uint32_t kSubShow = 0xcd0fb2;
    const uint8_t kSubPro[] = {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xec, 0x48, 0x4c, 0x89, 0xc6, 0x48, 0x89, 0xd7, 0x48, 0x89, 0xcb};
    using ShowFn = void (*)(uint64_t, void*, void*, uint64_t, uint64_t, uint64_t);

    struct FStr
    {
        const wchar_t* p;
        int32_t n, max;
    };

    bool fstr_seh(const void* f, wchar_t* out, int cap, int& len)
    {
        len = 0;
        __try
        {
            if (!f) return true;
            const FStr* s = reinterpret_cast<const FStr*>(f);
            int n = s->n;
            if (n <= 0 || !s->p) return true;
            if (n > 4096) return false;
            int k = 0;
            for (int i = 0; i < n && k < cap - 1; ++i)
            {
                wchar_t c = s->p[i];
                if (!c) break;
                out[k++] = c;
            }
            out[k] = 0;
            len = k;
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
    }

    std::string utf8(const wchar_t* w, int n)
    {
        if (n <= 0) return {};
        int m = WideCharToMultiByte(CP_UTF8, 0, w, n, nullptr, 0, nullptr, nullptr);
        if (m <= 0) return {};
        std::string s((size_t)m, '\0');
        WideCharToMultiByte(CP_UTF8, 0, w, n, s.data(), m, nullptr, nullptr);
        return s;
    }

    std::wstring wide(const std::string& s)
    {
        if (s.empty()) return {};
        int m = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
        if (m <= 0) return {};
        std::wstring w((size_t)m, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), m);
        return w;
    }

    struct Cap
    {
        std::string speaker, text;
        double at = -1;  // host_tick time it was first seen (the detour runs off the tick clock)
    };

    uint64_t g_showTr = 0;
    x0::hot::Detour* g_det = nullptr;
    bool g_tried = false, g_hooked = false;
    std::atomic<bool> g_capOn{false};
    std::mutex g_mu;
    std::deque<Cap> g_q;
    std::atomic<int> g_capN{0}, g_capBad{0};

    // raw arguments of the last natural subtitle calls on this machine (diagnostic: the joiner reuses the call)
    struct ArgLog
    {
        uint64_t ch, a4, a5, a6;
        std::string spk, txt;
    };
    std::deque<ArgLog> g_args;
    std::atomic<int> g_argN{0};

    void show_detour(uint64_t ch, void* spk, void* txt, uint64_t a4, uint64_t a5, uint64_t a6)
    {
        if (g_argN.load(std::memory_order_relaxed) < 12)
        {
            wchar_t ws[64], wt[96];
            int ns = 0, nt = 0;
            fstr_seh(spk, ws, 64, ns);
            fstr_seh(txt, wt, 96, nt);
            std::lock_guard<std::mutex> g(g_mu);
            g_args.push_back({ch, a4, a5, a6, utf8(ws, ns), utf8(wt, nt)});
            g_argN.fetch_add(1, std::memory_order_relaxed);
        }
        if (g_capOn.load(std::memory_order_relaxed))
        {
            wchar_t ws[128], wt[1024];
            int ns = 0, nt = 0;
            // live 2026-12-14: the call is (channel, text, speaker): the second argument is the line, the third the name
            if (fstr_seh(txt, ws, 128, ns) && fstr_seh(spk, wt, 1024, nt))
            {
                if (nt > 0 || ns > 0)
                {
                    Cap c{dlgsub::clip(utf8(ws, ns), dlgsub::kMaxSpeaker), dlgsub::clip(utf8(wt, nt), dlgsub::kMaxText)};
                    std::lock_guard<std::mutex> g(g_mu);
                    if (g_q.size() >= 16) g_q.pop_front();
                    g_q.push_back(std::move(c));
                    g_capN.fetch_add(1, std::memory_order_relaxed);
                }
            }
            else g_capBad.fetch_add(1, std::memory_order_relaxed);
        }
        reinterpret_cast<ShowFn>(g_showTr)(ch, spk, txt, a4, a5, a6);
    }

    void install()
    {
        g_tried = true;
        uint8_t* p = exe() + kSubShow;
        if (!eq_seh(p, kSubPro, sizeof kSubPro))
        {
            x0::logf("NOLA dlgsub: chamada de legenda (exe+0x%x) com bytes diferentes do esperado: gancho NAO instalado (legendas do host nao vao aos clientes)", kSubShow);
            return;
        }
        g_det = new x0::hot::Detour((uint64_t)p, (uint64_t)&show_detour, &g_showTr);
        if (!g_det->hook())
        {
            delete g_det;
            g_det = nullptr;
            g_showTr = 0;
            x0::logf("NOLA dlgsub: gancho da legenda (exe+0x%x) falhou", kSubShow);
            return;
        }
        g_hooked = true;
        x0::logf("NOLA dlgsub: gancho da legenda (exe+0x%x) ok: o host manda as legendas dos dialogos e cutscenes dele aos clientes", kSubShow);
    }

    bool on() { return x0::fi("dlgsub", 1) == 1; }

    bool local_cine()
    {
        auto& f = m01::ext().local_cine;
        return f ? f() : false;
    }

    struct Host
    {
        dlgsub::Line cur;
        double at = -100, dlgAt = -100;
        int64_t seq = 0;
        int sent = 0, ambient = 0, logged = 0, capLogged = 0;
        double viewAt = -100;
        std::string viewText;
        std::deque<Cap> wait;  // lines seen outside a dialog: the NPC's first line comes before the dialog window shows
    } H;

    struct Client
    {
        int64_t last = 0;
        bool shown = false;
        double hideAt = 0;
        int ok = 0, distant = 0, own = 0, fail = 0, logged = 0;
        std::vector<std::wstring> prm;
        bool prmRead = false;
    } C;

    double g_statAt = 0;

    // SubtitleView (the widget under the dialog answers and in cutscenes): SpeakerDialogText / TextDialog are W_Text_C,
    // whose CommonTextBlockObj holds the shown text
    bool view_text(const x0::Ref& view, const char* field, std::string& out)
    {
        x0::Ref w, tb;
        if (!x0::prop<x0::Ref>(view, field, w) || !w) return false;
        if (!x0::prop<x0::Ref>(w, "CommonTextBlockObj", tb) || !tb) return false;
        return x0::text_str(tb, out);
    }

    bool view_line(std::string& spk, std::string& txt)
    {
        x0::Ref v = x0::first_of(L"SubtitleView_C");
        if (!v) return false;
        view_text(v, "SpeakerDialogText", spk);
        return view_text(v, "TextDialog", txt);
    }

    void push_line(double now, std::string spk, std::string txt, const char* how)
    {
        H.cur.seq = ++H.seq;
        H.cur.speaker = dlgsub::clip(std::move(spk), dlgsub::kMaxSpeaker);
        H.cur.text = dlgsub::clip(std::move(txt), dlgsub::kMaxText);
        H.cur.dur10 = (int)(dlgsub::dur_for(dlgsub::cps(H.cur.text)) * 10 + 0.5);
        H.cur.full = true;
        H.at = now;
        ++H.sent;
        if (H.logged < 40)
        {
            ++H.logged;
            x0::logf("NOLA dlgsub: host legenda #%lld (%s) '%s': '%s' %.1f s -> clientes", (long long)H.cur.seq, how, H.cur.speaker.c_str(), H.cur.text.c_str(), H.cur.dur10 / 10.0);
        }
    }

    void args_flush()
    {
        std::deque<ArgLog> a;
        {
            std::lock_guard<std::mutex> g(g_mu);
            a.swap(g_args);
        }
        for (auto& x : a)
            x0::logf("NOLA dlgsub diag: chamada natural de legenda ch=0x%llx a4=0x%llx a5=0x%llx a6=0x%llx falante='%s' texto='%s'", (unsigned long long)x.ch, (unsigned long long)x.a4,
                     (unsigned long long)x.a5, (unsigned long long)x.a6, x.spk.c_str(), x.txt.c_str());
    }

    // the dialog window hides while the NPC speaks its answer (live 2026-12-14); the player's interacted actor stays
    // the NPC for the whole conversation, but it is also the NPC merely under the crosshair (dlgsub::conv_track)
    uint64_t interacted_npc()
    {
        x0::Ref p = x0::first_of(L"BP_Stalker2Character_C");
        if (!p) return 0;
        x0::Ref a = x0::call_o(p, L"GetInteractedActor");
        return a && x0::class_name(a).find("AI_") != std::string::npos ? a.address() : 0;
    }

    // a menu of the local player is open (upgrade, trade, PDA): the game shows the mouse cursor for it, not for the
    // dialog window or the HUD (live 2026-12-14)
    bool menu_open()
    {
        for (const x0::Ref& r : x0::all_of(L"PlayerController"))
            if (x0::call_b(r, L"IsLocalPlayerController", false))
            {
                bool c = false;
                return x0::prop<bool>(r, "bShowMouseCursor", c) && c;
            }
        return false;
    }
    dlgsub::Conv g_conv;
    int g_convLog = 0;

    void host_tick(double now)
    {
        bool want = on() && x0::is_host() && g_hooked;
        g_capOn.store(want, std::memory_order_relaxed);
        std::deque<Cap> q;
        {
            std::lock_guard<std::mutex> g(g_mu);
            q.swap(g_q);
        }
        if (!want) return;
        // the dialog window comes and goes between lines: a line up to 2 s after it was last seen still counts
        {
            bool win = s2m_lock::dialog_on_screen(0.5).valid();
            uint64_t npc = interacted_npc();
            uint64_t was = g_conv.npc;
            if (dlgsub::conv_track(g_conv, now, win, npc)) H.dlgAt = now;
            if (was != g_conv.npc && g_convLog < 40)
            {
                ++g_convLog;
                x0::logf("NOLA dlgsub: host conversa %s (janela=%d npc=0x%llx)", g_conv.npc ? "com NPC (janela de dialogo vista)" : "terminou: so mirar um NPC nao conta",
                         win ? 1 : 0, (unsigned long long)npc);
            }
        }
        bool inDlg = now - H.dlgAt < 2.0;
        bool inCine = local_cine();
        for (Cap& c : q)
        {
            c.at = now;
            if (H.capLogged < 60)
            {
                ++H.capLogged;
                x0::logf("NOLA dlgsub: host leu legenda: falante='%s' texto='%s' (dialogo=%d cutscene=%d)", c.speaker.c_str(), c.text.c_str(), inDlg ? 1 : 0, inCine ? 1 : 0);
            }
            H.wait.push_back(std::move(c));
        }
        q.clear();
        // a line waits up to kOpenGrace for the dialog window or cutscene that it opens; after that it was ambient
        const double kOpenGrace = 1.5;
        while (!H.wait.empty())
        {
            bool go = dlgsub::host_send(true, true, inDlg, inCine);
            if (!go && now - H.wait.front().at < kOpenGrace) break;
            Cap c = std::move(H.wait.front());
            H.wait.pop_front();
            if (!go) { ++H.ambient; continue; }
            H.cur.seq = ++H.seq;
            H.cur.speaker = std::move(c.speaker);
            H.cur.text = std::move(c.text);
            H.cur.dur10 = (int)(dlgsub::dur_for(dlgsub::cps(H.cur.text)) * 10 + 0.5);
            H.cur.full = true;
            H.at = now;
            ++H.sent;
            if (H.logged < 40)
            {
                ++H.logged;
                x0::logf("NOLA dlgsub: host legenda #%lld (%s) '%s': %zu bytes, %.1f s -> clientes", (long long)H.cur.seq, inDlg ? "dialogo" : "cutscene", H.cur.speaker.c_str(),
                         H.cur.text.size(), H.cur.dur10 / 10.0);
            }
        }
        // dialog-window NPC lines do not go through the subtitle call: read the game's own subtitle widget
        if ((inDlg || inCine) && now - H.viewAt >= 0.2)
        {
            H.viewAt = now;
            std::string spk, txt;
            if (view_line(spk, txt) && !txt.empty() && txt != H.viewText && txt != H.cur.text)
            {
                H.viewText = txt;
                push_line(now, std::move(spk), std::move(txt), inDlg ? "dialogo, janela" : "cutscene, janela");
            }
        }
    }

    x0::Ref cine_mgr() { return x0::first_of(L"CinematicManager"); }

    bool sub_start(const dlgsub::Line& l)
    {
        x0::Ref cm = cine_mgr();
        if (!cm.valid()) return false;
        if (!C.prmRead)
        {
            C.prmRead = true;
            C.prm = x0::fn_params(cm, L"OnSubtitleSectionStart");
            std::string names;
            for (auto& w : C.prm) names += (names.empty() ? "" : ",") + utf8(w.c_str(), (int)w.size());
            x0::log("NOLA dlgsub: CinematicManager.OnSubtitleSectionStart parametros = " + (names.empty() ? std::string("(nenhum)") : names));
        }
        if (C.prm.size() < 2) return false;
        x0::Call c(cm, L"OnSubtitleSectionStart");
        // live 2026-12-14: NPCSID ends up as the speaker name and DialogSID as the line (a raw text shows as it is)
        c.s(C.prm[0].c_str(), wide(l.speaker)).s(C.prm[1].c_str(), wide(l.text));
        return c.run();
    }

    void sub_end()
    {
        x0::Ref cm = cine_mgr();
        if (cm.valid()) x0::call0(cm, L"OnSubtitleSectionEnd");
    }

    void client_rx(std::string_view v, const x0::Snap& s)
    {
        if (x0::is_host()) return;
        auto l = dlgsub::parse(v);
        if (!l) return;
        double now = x0::now();
        double d2 = 0;
        x0::Vec3 me;
        x0::Ref pw = x0::first_of(L"BP_Stalker2Character_C");
        bool hasMe = pw.valid() && x0::call_v(pw, L"K2_GetActorLocation", me);
        if (hasMe && s.has_pos) d2 = (me.x - s.x) * (me.x - s.x) + (me.y - s.y) * (me.y - s.y) + (me.z - s.z) * (me.z - s.z);
        bool ownDlg = s2m_lock::dialog_on_screen(0.5).valid();
        dlgsub::Show r = dlgsub::client_show(on(), *l, C.last, d2, x0::fd("dlgsubr", dlgsub::kDefRange), ownDlg, local_cine(), menu_open());
        if (r == dlgsub::Show::old || r == dlgsub::Show::off) return;
        if (r == dlgsub::Show::empty && !l->full) return;  // short form of a line missed while it was fresh
        C.last = l->seq;
        bool ok = false;
        if (r == dlgsub::Show::yes)
        {
            ok = sub_start(*l);
            if (ok) { C.shown = true; C.hideAt = now + l->dur10 / 10.0; ++C.ok; }
            else ++C.fail;
        }
        else if (r == dlgsub::Show::distant) ++C.distant;
        else ++C.own;
        if (C.logged < 40)
        {
            ++C.logged;
            x0::logf("NOLA dlgsub: legenda #%lld do host '%s' (%zu bytes, %.1f s, %.0f m): %s%s", (long long)l->seq, l->speaker.c_str(), l->text.size(), l->dur10 / 10.0,
                     std::sqrt(d2) / 100.0, dlgsub::show_name(r), r == dlgsub::Show::yes ? (ok ? " ok=true" : " ok=false (CinematicManager ausente ou chamada falhou)") : "");
        }
    }

    void tick()
    {
        double now = x0::now();
        if (!g_tried) install();
        args_flush();
        host_tick(now);
        if (!x0::is_host() && C.shown && now >= C.hideAt)
        {
            C.shown = false;
            // never close the joiner's own dialog or cutscene subtitle, and never touch an open menu
            if (!s2m_lock::dialog_on_screen(0.5).valid() && !local_cine() && !menu_open()) sub_end();
        }
        if (now - g_statAt >= 10)
        {
            g_statAt = now;
            int capN = g_capN.exchange(0), capBad = g_capBad.exchange(0);
            if (H.sent + H.ambient + capBad > 0 && x0::is_host())
                x0::logf("NOLA dlgsub 10 s (host): legendas_lidas=%d enviadas=%d ambiente_local=%d ilegiveis=%d", capN, H.sent, H.ambient, capBad);
            if (C.ok + C.distant + C.own + C.fail > 0)
                x0::logf("NOLA dlgsub 10 s (cliente): mostradas=%d longe=%d dialogo_ou_cutscene_propria=%d falhou=%d", C.ok, C.distant, C.own, C.fail);
            H.sent = H.ambient = 0;
            C.ok = C.distant = C.own = C.fail = 0;
        }
    }

    void init()
    {
        x0::own_tag(x0::Mod::npc, "SU", [] { return x0::is_host() && on() ? dlgsub::out(H.cur, x0::now() - H.at) : std::string(); });
        x0::on_tag(x0::Mod::npc, "SU", [](std::string_view v, const x0::Snap& s) { client_rx(v, s); });
        x0::every(x0::Mod::npc, "dlgsub", x0::Rate::t100, [] { tick(); });
    }

    ::x0::ModReg g_reg(::x0::Mod::npc, "dlgsub", &init);
}
