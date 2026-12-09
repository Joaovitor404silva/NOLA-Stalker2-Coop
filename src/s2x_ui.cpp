#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef RC_UNREAL_DISABLE_PROPERTY_DEPRECATION_WARNINGS
#define RC_UNREAL_DISABLE_PROPERTY_DEPRECATION_WARNINGS
#endif
#include <Windows.h>
#include "s2x_int.h"
#include "s2x_ui.h"
#include "s2x_tut_logic.h"
#include "s2x_uiq.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <vector>

#include <Unreal/FText.hpp>
#include <Unreal/NameTypes.hpp>
#include <Unreal/UClass.hpp>
#include <Unreal/UObject.hpp>
#include <Unreal/UObjectGlobals.hpp>

using namespace RC;
using namespace RC::Unreal;

namespace x0::in
{
    namespace
    {
        struct Msg
        {
            Ref w, tb, world;
            std::string txt;
        };
        std::unordered_map<int, Msg>& widgets()
        {
            static std::unordered_map<int, Msg> m;
            return m;
        }
        int g_uiErr = 0;
        int g_nextH = 0;

        void ui_log(const std::string& s)
        {
            if (++g_uiErr <= 20) log("NOLA x0 screen_text: " + s);
        }

        Ref local_pc()
        {
            for (const Ref& r : all_of(L"PlayerController"))
                if (call_b(r, L"IsLocalPlayerController", false)) return r;
            return Ref{};
        }

        bool set_obj(UObject* self, const wchar_t* name, UObject* v)
        {
            if (!self) return false;
            auto** p = self->GetValuePtrByPropertyNameInChain<UObject*>(name);
            if (!p) return false;
            *p = v;
            return true;
        }

        bool set_text(const Ref& tb, const std::string& txt0)
        {
            if (!tb) return false;
            // \x01Style\x02 ... \x01/\x02 are rich text tags for the message window; the plain text block drops them
            std::string txt;
            for (size_t k = 0; k < txt0.size(); k++)
            {
                if (txt0[k] != '\x01') { txt += txt0[k]; continue; }
                size_t e = txt0.find('\x02', k);
                if (e == std::string::npos) break;
                k = e;
            }
            int sz = FText::StaticSize();
            if (sz <= 0 || sz > 0x30) return false;
            FText ft(u2w(txt).c_str());
            alignas(8) uint8_t tmp[0x30]{};
            ft.CopyBorrowedTo(tmp);
            Call c(tb, L"SetText");
            c.raw(L"InText", tmp, sz);
            return c.run();
        }

        UObject* make(UClass* cls, UObject* outer)
        {
            if (!cls || !outer) return nullptr;
            FStaticConstructObjectParameters P{cls, outer};
            return UObjectGlobals::StaticConstructObject(P);
        }

        bool create(Msg& m, const std::string& txt, std::string& why, double y, bool top)
        {
            Ref pc = local_pc();
            if (!pc) { why = "sem PlayerController"; return false; }
            auto* cU = static_cast<UClass*>(find_path(L"/Script/UMG.UserWidget").get());
            auto* cT = static_cast<UClass*>(find_path(L"/Script/UMG.WidgetTree").get());
            auto* cB = static_cast<UClass*>(find_path(L"/Script/UMG.TextBlock").get());
            if (!cU || !cT || !cB) { why = "classes UMG ausentes"; return false; }
            UObject* w = make(cU, pc.get());
            if (!w) { why = "UserWidget nao criado"; return false; }
            UObject* tr = make(cT, w);
            if (!tr) { why = "WidgetTree nao criado"; return false; }
            UObject* tb = make(cB, tr);
            if (!tb) { why = "TextBlock nao criado"; return false; }
            if (!set_obj(w, L"WidgetTree", tr) || !set_obj(tr, L"RootWidget", tb)) { why = "WidgetTree/RootWidget sem propriedade"; return false; }
            Ref rw = Ref::of(w), rtb = Ref::of(tb);
            if (!set_text(rtb, txt)) { why = "SetText falhou"; return false; }
            Call(rtb, L"SetJustification").i(L"InJustification", 1).run();
            double so[2] = {2, 2};
            Call(rtb, L"SetShadowOffset").raw(L"InShadowOffset", so, (int)sizeof so).run();
            float sc[4] = {0, 0, 0, 1};
            Call(rtb, L"SetShadowColorAndOpacity").raw(L"InShadowColorAndOpacity", sc, (int)sizeof sc).run();
            double rt[2] = {0, y};
            Call(rtb, L"SetRenderTranslation").raw(L"Translation", rt, (int)sizeof rt).run();
            if (!Call(rw, L"SetVisibility").i(L"InVisibility", 3).run()) { why = "SetVisibility falhou"; return false; }
            if (!Call(rw, L"AddToViewport").i(L"ZOrder", 1000).run()) { why = "AddToViewport falhou"; return false; }
            if (top)
            {
                Call(rtb, L"SetAutoWrapText").b(L"InAutoTextWrap", true).run();
                double an[4] = {0, 0, 1, 1};
                Call(rw, L"SetAnchorsInViewport").raw(L"Anchors", an, (int)sizeof an).run();
                double al[2] = {0, 0};
                Call(rw, L"SetAlignmentInViewport").raw(L"Alignment", al, (int)sizeof al).run();
            }
            m.w = rw;
            m.tb = rtb;
            m.world = world();
            m.txt = txt;
            return true;
        }

        bool same_world(const Msg& m)
        {
            Ref cur = world();
            return m.world && cur && m.world.same(cur);
        }

        int w_create(const std::string& txt, double y = 160, bool top = false)
        {
            Msg m;
            std::string why;
            if (!create(m, txt, why, y, top)) { ui_log(why); return 0; }
            int h = ++g_nextH;
            widgets()[h] = m;
            return h;
        }

        bool w_set(int h, const std::string& txt)
        {
            auto it = widgets().find(h);
            if (it == widgets().end()) return false;
            if (!set_text(it->second.tb, txt)) { ui_log("SetText falhou"); return false; }
            it->second.txt = txt;
            return true;
        }

        void w_remove(int h)
        {
            auto it = widgets().find(h);
            if (it == widgets().end()) return;
            Msg m = it->second;
            widgets().erase(it);
            if (m.w && same_world(m)) call0(m.w, L"RemoveFromParent");
        }

        bool w_alive(int h)
        {
            auto it = widgets().find(h);
            return it != widgets().end() && it->second.w && it->second.tb && same_world(it->second);
        }

        struct Top
        {
            int h = 0;
            std::string txt;
            double until = 0;
        };

        std::unordered_map<std::string, Top>& tops()
        {
            static std::unordered_map<std::string, Top> m;
            return m;
        }

        void top_drop(const std::string& id)
        {
            auto it = tops().find(id);
            if (it == tops().end()) return;
            int h = it->second.h;
            tops().erase(it);
            w_remove(h);
        }

        void top_show(const std::string& id, const std::string& txt, double secs)
        {
            double until = secs > 0 ? now() + secs : 0;
            auto it = tops().find(id);
            if (it != tops().end() && w_alive(it->second.h))
            {
                if (it->second.txt != txt && w_set(it->second.h, txt)) it->second.txt = txt;
                it->second.until = until;
                return;
            }
            top_drop(id);
            int h = w_create(txt, 320, true);
            if (!h) return;
            tops()[id] = Top{h, txt, until};
            log("NOLA x0 ui: top " + id + " shown (viewport widget, " + (secs > 0 ? std::to_string((int)secs) + " s" : std::string("until cleared")) + ")");
        }

        // 2 = the NOLA message window shows message msg, 1 = msg is still waiting on the board, 0 = it is gone (defined below)
        int msg_where(const std::string& msg);
        bool board_in_window();
        // ui_boxes: UMG Images without a texture (drawn as solid rectangles in their ColorAndOpacity) on one canvas,
        // placed from the top centre of the screen.
        struct BoxSet
        {
            std::vector<Ref> w;
            Ref world;
            double until = 0;
            bool inTitle = false;  // tied to the message window: dropped when it stops showing our message
            std::string msg;       // with inTitle: the board message id the icon belongs to (empty: any NOLA message)
            bool follow = false;   // placed right of the window's title; moved with it every tick
            std::vector<Ref> slots;
            std::vector<double> rx, ry;
            double fx = -1e9, fy = -1e9, iw = 0;
        };
        struct TitleWait
        {
            std::vector<UiBox> boxes;
            double secs = 0, giveUp = 0;
            std::string msg;              // the board message id the icon belongs to (empty: any NOLA message)
            double lx = -1e9, ly = -1e9;  // title position at the last tick
            int still = 0;                // ticks it has not moved
        };
        std::unordered_map<std::string, TitleWait>& titlewaits()
        {
            static std::unordered_map<std::string, TitleWait> m;
            return m;
        }
        std::unordered_map<std::string, BoxSet>& boxsets()
        {
            static std::unordered_map<std::string, BoxSet> m;
            return m;
        }
        void boxes_drop(const std::string& id)
        {
            auto it = boxsets().find(id);
            if (it == boxsets().end()) return;
            BoxSet s = it->second;
            boxsets().erase(it);
            Ref cur = world();
            if (!(s.world && cur && s.world.same(cur))) return;
            for (const Ref& w : s.w)
                if (w) call0(w, L"RemoveFromParent");
        }
        // One full-screen viewport widget (anchored like the text messages, which are known to show) whose root is a
        // CanvasPanel; every box is an Image added with AddChildToCanvas, and its canvas slot is anchored to the top
        // centre and given position and size. The earlier version (one widget per box, sized through
        // SetDesiredSizeInViewport) never appeared on screen.
        // at = viewport point (top-left anchored): the boxes are placed with their left edge there, centred on it
        // vertically. Without it they hang from the top centre of the screen at their own x/y.
        void boxes_show(const std::string& id, const std::vector<UiBox>& boxes, double secs, const double* at = nullptr, const std::string& msg = {})
        {
            float mx = 1e9f, my = 1e9f, My = -1e9f;
            for (const UiBox& b : boxes) mx = std::min(mx, b.x), my = std::min(my, b.y), My = std::max(My, b.y + b.h);
            std::vector<Ref> slotv;
            std::vector<double> rxv, ryv;
            boxes_drop(id);
            Ref pc = local_pc();
            auto* cU = static_cast<UClass*>(find_path(L"/Script/UMG.UserWidget").get());
            auto* cT = static_cast<UClass*>(find_path(L"/Script/UMG.WidgetTree").get());
            auto* cC = static_cast<UClass*>(find_path(L"/Script/UMG.CanvasPanel").get());
            auto* cI = static_cast<UClass*>(find_path(L"/Script/UMG.Image").get());
            if (!pc || !cU || !cT || !cC || !cI) { ui_log("boxes: no PlayerController or UMG classes"); return; }
            UObject* w = make(cU, pc.get());
            UObject* tr = w ? make(cT, w) : nullptr;
            UObject* cv = tr ? make(cC, tr) : nullptr;
            if (!cv || !set_obj(w, L"WidgetTree", tr) || !set_obj(tr, L"RootWidget", cv)) { ui_log("boxes: widget not created"); return; }
            Ref rw = Ref::of(w), rc = Ref::of(cv);
            int made = 0, slots = 0, z = 0;
            for (const UiBox& bx : boxes)
            {
                UObject* im = make(cI, tr);
                if (!im) continue;
                Ref ri = Ref::of(im);
                made++;
                Call(ri, L"SetColorAndOpacity").raw(L"InColorAndOpacity", bx.c, (int)sizeof bx.c).run();
                Call add(rc, L"AddChildToCanvas");
                add.o(L"Content", ri);
                if (!add.run()) continue;
                Ref sl = add.ro();
                if (!sl) continue;
                slots++;
                double an[4] = {at ? 0.0 : 0.5, 0, at ? 0.0 : 0.5, 0};
                Call(sl, L"SetAnchors").raw(L"InAnchors", an, (int)sizeof an).run();
                double al[2] = {0, 0};
                Call(sl, L"SetAlignment").raw(L"InAlignment", al, (int)sizeof al).run();
                const double rx = bx.x - mx, ry = bx.y - my - (My - my) / 2;
                double ps[2] = {at ? at[0] + rx : bx.x, at ? at[1] + ry : bx.y};
                slotv.push_back(sl), rxv.push_back(rx), ryv.push_back(ry);
                Call(sl, L"SetPosition").raw(L"InPosition", ps, (int)sizeof ps).run();
                double sz[2] = {bx.w, bx.h};
                Call(sl, L"SetSize").raw(L"InSize", sz, (int)sizeof sz).run();
                Call(sl, L"SetZOrder").i(L"InZOrder", z++).run();
            }
            Call(rw, L"SetVisibility").i(L"InVisibility", 3).run();
            bool added = Call(rw, L"AddToViewport").i(L"ZOrder", 1001).run();
            if (added)
            {
                double an[4] = {0, 0, 1, 1};
                Call(rw, L"SetAnchorsInViewport").raw(L"Anchors", an, (int)sizeof an).run();
                double al[2] = {0, 0};
                Call(rw, L"SetAlignmentInViewport").raw(L"Alignment", al, (int)sizeof al).run();
                BoxSet s;
                s.world = world();
                s.until = secs > 0 ? now() + secs : 0;
                s.w.push_back(rw);
                if (at)
                {
                    s.inTitle = s.follow = true;
                    s.msg = msg;
                    s.slots = slotv, s.rx = rxv, s.ry = ryv, s.fx = at[0], s.fy = at[1];
                    float Mx = -1e9f;
                    for (const UiBox& b : boxes) Mx = std::max(Mx, b.x + b.w);
                    s.iw = Mx - mx;
                }
                boxsets()[id] = s;
            }
            static int logged = 0;
            if (++logged <= 5)
                log("NOLA x0 ui: boxes " + id + ": " + std::to_string(made) + " images, " + std::to_string(slots) + " canvas slots of " +
                    std::to_string(boxes.size()) + (added ? ", on screen" : ", AddToViewport failed"));
        }
        std::string cls_of(const Ref& r)
        {
            if (!r) return "none";
            std::string n = full_name(r);
            size_t sp = n.find(' ');
            return sp == std::string::npos ? n : n.substr(0, sp);
        }
        // Builds a SizeBox holding a CanvasPanel with the boxes (shifted so the top-left box corner is 0,0) and adds it
        // to the row that holds the message window's title. Returns false when that is not possible.
        // Viewport point just right of the message window's title text, vertically in its middle: the title's cached
        // geometry (FGeometry, its size found by trying) and its desired size go through LocalToViewport.
        // right edge (viewport x) of the message body text, from its cached geometry; false if unknown
        bool body_right(double& x)
        {
            Ref body = tut::text();
            Ref lib = find_path(L"/Script/UMG.Default__SlateBlueprintLibrary");
            Ref pc = local_pc();
            if (!body || !lib || !pc) return false;
            alignas(16) uint8_t g[0x80]{};
            int gs = 0;
            Call cg(body, L"GetCachedGeometry");
            if (!cg.run()) return false;
            for (int sz : {0x38, 0x40, 0x30, 0x48, 0x50})
                if (cg.rraw(g, sz)) { gs = sz; break; }
            float lw = 0;
            std::memcpy(&lw, g, 4);
            if (!gs || lw <= 0) return false;
            Call lv(lib, L"LocalToViewport");
            double lc[2] = {lw, 0};
            lv.o(L"WorldContextObject", pc).raw(L"Geometry", g, gs).raw(L"LocalCoordinate", lc, (int)sizeof lc);
            double vp[2] = {0, 0};
            if (!lv.run() || !lv.rraw(vp, (int)sizeof vp, L"ViewportPosition")) return false;
            x = vp[0];
            return true;
        }
        bool title_at(double out[2], double iw = 0)
        {
            Ref ttl = tut::title();
            if (!ttl) return false;
            static int logged = 0;
            Call ds(ttl, L"GetDesiredSize");
            double dsz[2] = {0, 0};
            if (!ds.run() || !ds.rraw(dsz, (int)sizeof dsz) || dsz[0] <= 0) return false;
            alignas(16) uint8_t g[0x80]{};
            int gs = 0;
            Call cg(ttl, L"GetCachedGeometry");
            if (!cg.run()) return false;
            for (int sz : {0x38, 0x40, 0x30, 0x48, 0x50})
                if (cg.rraw(g, sz)) { gs = sz; break; }
            if (!gs) { if (++logged <= 3) log("NOLA x0 ui: title geometry: size not recognised"); return false; }
            float lw = 0;
            std::memcpy(&lw, g, 4);
            if (lw <= 0) return false;
            Ref lib = find_path(L"/Script/UMG.Default__SlateBlueprintLibrary");
            Ref pc = local_pc();
            if (!lib || !pc) return false;
            Call lv(lib, L"LocalToViewport");
            double lc[2] = {dsz[0] + fd("uiboxpad", 14), dsz[1] / 2};
            lv.o(L"WorldContextObject", pc).raw(L"Geometry", g, gs).raw(L"LocalCoordinate", lc, (int)sizeof lc);
            double vp[2] = {0, 0};
            if (!lv.run() || !lv.rraw(vp, (int)sizeof vp, L"ViewportPosition")) { if (++logged <= 3) log("NOLA x0 ui: title geometry: LocalToViewport failed"); return false; }
            if (++logged <= 3)
                log("NOLA x0 ui: title geometry " + std::to_string(gs) + " bytes, local width " + std::to_string(lw) + ", text " + std::to_string(dsz[0]) + "x" + std::to_string(dsz[1]) +
                    " -> viewport " + std::to_string(vp[0]) + "," + std::to_string(vp[1]));
            out[0] = vp[0], out[1] = vp[1];
            double br = 0;
            if (iw > 0 && fi("uiboxright", 1) == 1 && body_right(br)) out[0] = std::max(vp[0], br - iw - fd("uiboxinset", 0));
            return true;
        }
        // Shown only once the window has finished sliding in: the title must stay put for uiboxstill ticks (0.1 s each).
        bool title_put(const std::string& id, TitleWait& tw)
        {
            if (!tw.msg.empty() && msg_where(tw.msg) != 2) return false;
            double at[2];
            float mx = 1e9f, Mx = -1e9f;
            for (const UiBox& b : tw.boxes) mx = std::min(mx, b.x), Mx = std::max(Mx, b.x + b.w);
            if (!title_at(at, Mx - mx)) return false;
            if (std::abs(at[0] - tw.lx) < 0.5 && std::abs(at[1] - tw.ly) < 0.5) tw.still++;
            else tw.still = 0;
            tw.lx = at[0], tw.ly = at[1];
            if (tw.still < (int)fi("uiboxstill", 0)) return false;
            boxes_show(id, tw.boxes, tw.secs, at, tw.msg);
            return boxsets().count(id) > 0;
        }
        void boxes_tick()
        {
            std::vector<std::string> gone;
            double t = now();
            for (auto& [id, s] : boxsets())
                if ((s.until > 0 && t >= s.until) || (s.inTitle && (!tut::title() || (!s.msg.empty() && msg_where(s.msg) != 2)))) gone.push_back(id);
            for (const auto& id : gone) boxes_drop(id);
            std::vector<std::string> done;
            for (auto& [id, tw] : titlewaits())
            {
                if (title_put(id, tw)) { done.push_back(id); continue; }
                // the message went away before it was shown: no icon either
                const int w = tw.msg.empty() ? 2 : msg_where(tw.msg);
                if (w == 0) { done.push_back(id); continue; }
                if (t < tw.giveUp) continue;
                // still queued for the message window (behind other lines, or the window is not up yet): keep waiting with it
                if (w == 1 && board_in_window()) continue;
                boxes_show(id, tw.boxes, tw.secs);
                done.push_back(id);
            }
            for (const auto& id : done) titlewaits().erase(id);
        }

        // every frame: icons tied to the message window move with it and fade with it
        void boxes_frame()
        {
            for (auto& [id, s] : boxsets())
            {
                if (!s.follow || s.w.empty()) continue;
                double at[2];
                if (title_at(at, s.iw) && (std::abs(at[0] - s.fx) >= 0.5 || std::abs(at[1] - s.fy) >= 0.5))
                {
                    s.fx = at[0], s.fy = at[1];
                    for (size_t k = 0; k < s.slots.size(); k++)
                    {
                        double ps[2] = {at[0] + s.rx[k], at[1] + s.ry[k]};
                        Call(s.slots[k], L"SetPosition").raw(L"InPosition", ps, (int)sizeof ps).run();
                    }
                }
                Call(s.w[0], L"SetRenderOpacity").f(L"InOpacity", std::max(0.f, std::min(1.f, tut::opacity()))).run();
            }
        }

        void top_tick()
        {
            std::vector<std::string> gone;
            double t = now();
            for (auto& [id, m] : tops())
                if (!w_alive(m.h) || (m.until > 0 && t >= m.until)) gone.push_back(id);
            for (const auto& id : gone) top_drop(id);
        }

        bool queue_on();
        constexpr int kTutH = 1 << 30;
        tutl::Waiter g_wait;
        std::string g_tutWhy;

        bool tut_on() { return fi("uitut", 1) == 1; }

        int b_create(const std::string& txt)
        {
            if (!tut_on() || !queue_on()) return w_create(txt);
            return tutl::create(
                g_wait, g_tutWhy, txt, now(), (double)fi("uitutwait", 2), kTutH, [](const std::string& t, std::string& why) { return tut::show(t, "NOLA", why); }, [](const std::string& t) { return w_create(t); },
                [](const std::string& s) { log("NOLA x0 uitut: " + s); });
        }

        bool b_set(int h, const std::string& txt) { return h == kTutH ? tut::set(txt) : w_set(h, txt); }

        void b_remove(int h)
        {
            if (h == kTutH) tut::release();
            else w_remove(h);
        }

        bool b_alive(int h) { return h == kTutH ? (tut_on() && tut::mine()) : w_alive(h); }

        uiq::Board& board()
        {
            static uiq::Board b = [] {
                uiq::Board x(uiq::Backend{b_create, b_set, b_remove, b_alive});
                x.log = [](const std::string& s) { log("NOLA x0 ui: " + s); };
                return x;
            }();
            return b;
        }

        bool queue_on() { return fi("uiq", 1) == 1; }
        bool g_sessBlock = false;

        // the board goes to the message window (or is about to: no handle yet), not to plain per-line widgets
        bool board_in_window() { return tut_on() && queue_on() && (board().board() == 0 || board().board() == kTutH); }

        int msg_where(const std::string& msg)
        {
            const int w = board().where(msg, now());
            if (w == 2 && !(board().board() == kTutH && tut::mine())) return 1;
            return w;
        }

        void sync_life() { board().max_life = fd("uimaxlife", 120); }

        bool session_id(std::string_view id) { return id.substr(0, 12) == "s2m_session_"; }
        int queue_max() { return (int)fi("uiqmax", 4); }

        void show(const std::string& id, const std::string& txt, double secs)
        {
            sync_life();
            board().show(id, txt, secs, now(), queue_on(), queue_max());
            double life = secs > 0 ? secs : board().max_life;
            if (life > 0) after(Mod::x0, life, [] { board().tick(now(), queue_on(), queue_max()); });
        }

        void clear(const std::string& id) { board().clear(id, now(), queue_on(), queue_max()); }

        void clear_prefix(std::string_view p) { board().clear_prefix(p, now(), queue_on(), queue_max()); }

        std::string ui_status()
        {
            int shown = 0, waiting = 0;
            std::string t = board().compose(now(), queue_max(), &shown, &waiting);
            for (auto& c : t)
                if (c == '\n') c = '|';
            return tut::status() + " uitut=" + std::to_string(tut_on() ? 1 : 0) + " | ui uiq=" + std::to_string(queue_on() ? 1 : 0) + " active=" + std::to_string(board().lines()) + " shown=" + std::to_string(shown) + " waiting=" +
                   std::to_string(waiting) + " widgets=" + std::to_string(widgets().size()) + " top=" + std::to_string(tops().size()) + " board=[" + t + "]";
        }

        std::string ui_cmd(const std::vector<std::string>& a)
        {
            if (a.size() >= 4 && a[1] == "show")
            {
                std::string t;
                for (size_t k = 4; k < a.size(); ++k) t += (t.empty() ? "" : " ") + a[k];
                show(a[2], t, std::atof(a[3].c_str()));
            }
            else if (a.size() >= 3 && a[1] == "clear") clear(a[2]);
            return ui_status();
        }

        void ui_tick()
        {
            tut::tick();
            top_tick();
            boxes_tick();
            sync_life();
            board().tick(now(), queue_on(), queue_max());
            if (board().lines() == 0) g_wait.reset();
        }

        void ui_init()
        {
            cmd(Mod::x0, "ui", &ui_cmd);
            every(Mod::x0, "uitut", Rate::t100, [] { ui_tick(); });
            every(Mod::x0, "uiboxf", Rate::frame, [] { if (!boxsets().empty()) boxes_frame(); });
            on_flag(Mod::x0, "uitut", [](const std::string&, const Val&, const Val&) { board().tick(now(), queue_on(), queue_max()); });
            status(Mod::x0, [] { return ui_status(); });
            for (const char* k : {"uiq", "uiqmax"})
                on_flag(Mod::x0, k, [](const std::string&, const Val&, const Val&) { board().tick(now(), queue_on(), queue_max()); });
        }
        ModReg g_uiReg(Mod::x0, "ui", &ui_init);
    }
}

namespace x0
{
    void screen_text(std::string_view id, std::string_view text)
    {
        std::string i(id), t(text);
        if (!on_game_thread()) { post([i, t] { screen_text(i, t); }); return; }
        try { in::show(i, t, 0); }
        catch (...) { in::ui_log(i + ": exception"); }
    }

    bool text_keep(const Ref& tb, TextKeep& out)
    {
        int sz = FText::StaticSize();
        if (!tb || sz <= 0 || sz > (int)sizeof out.b) return false;
        Call c(tb, L"GetText");
        if (!c.run() || !c.rraw(out.b, sz)) return false;
        out.n = sz;
        return true;
    }

    bool text_put(const Ref& tb, const TextKeep& k)
    {
        if (!tb || k.n <= 0 || k.n != FText::StaticSize()) return false;
        Call c(tb, L"SetText");
        c.raw(L"InText", k.b, k.n);
        return c.run();
    }

    bool text_set(const Ref& tb, std::string_view text) { return in::set_text(tb, std::string(text)); }

    void screen_text_clear(std::string_view id)
    {
        std::string i(id);
        if (!on_game_thread()) { post([i] { screen_text_clear(i); }); return; }
        try { in::clear(i); }
        catch (...) { in::ui_log(i + ": exception"); }
    }

    void ui_msg(std::string_view id, std::string_view text, double secs)
    {
        if (fi("uimsg", 1) != 1) return;
        if (in::g_sessBlock && in::session_id(id)) return;
        std::string i(id), t(text);
        if (!on_game_thread()) { post([i, t, secs] { ui_msg(i, t, secs); }); return; }
        try { in::show(i, t, secs); }
        catch (...) { in::ui_log(i + ": exception"); }
    }

    void ui_top(std::string_view id, std::string_view text, double secs)
    {
        if (fi("uimsg", 1) != 1) return;
        std::string i(id), t(text);
        if (!on_game_thread()) { post([i, t, secs] { ui_top(i, t, secs); }); return; }
        try { in::top_show(i, t, secs); }
        catch (...) { in::ui_log(i + ": exception"); }
    }

    void ui_boxes(std::string_view id, const std::vector<UiBox>& boxes, double secs)
    {
        if (fi("uimsg", 1) != 1) return;
        std::string i(id);
        if (!on_game_thread()) { post([i, boxes, secs] { ui_boxes(i, boxes, secs); }); return; }
        try { in::boxes_show(i, boxes, secs); }
        catch (...) { in::ui_log(i + ": boxes exception"); }
    }

    void ui_boxes_title(std::string_view id, const std::vector<UiBox>& boxes, double secs, std::string_view msg)
    {
        if (fi("uimsg", 1) != 1) return;
        std::string i(id), m(msg);
        if (!on_game_thread()) { post([i, boxes, secs, m] { ui_boxes_title(i, boxes, secs, m); }); return; }
        try
        {
            float mx = 1e9f, Mx = -1e9f;
            for (const UiBox& b : boxes) mx = std::min(mx, b.x), Mx = std::max(Mx, b.x + b.w);
            double at[2];
            if (fi("uiboxstill", 0) == 0 && (m.empty() || in::msg_where(m) == 2) && in::title_at(at, Mx - mx))
            {
                in::titlewaits().erase(i);
                in::boxes_show(i, boxes, secs, at, m);
                return;
            }
            in::boxes_drop(i);
            in::titlewaits()[i] = in::TitleWait{boxes, secs, now() + 4.0, m};
        }
        catch (...) { in::ui_log(i + ": boxes exception"); }
    }

    void ui_top_clear(std::string_view id)
    {
        std::string i(id);
        if (!on_game_thread()) { post([i] { ui_top_clear(i); }); return; }
        try { in::top_drop(i); }
        catch (...) { in::ui_log(i + ": exception"); }
    }

    void ui_session_end()
    {
        in::g_sessBlock = true;
        if (!on_game_thread()) { post([] { ui_session_end(); }); return; }
        try
        {
            in::clear_prefix("s2m_session_");
            in::clear_prefix("s2m_save_");
        }
        catch (...) { in::ui_log("session end: exception"); }
    }

    void ui_session_begin() { in::g_sessBlock = false; }

    bool ui_session_blocked() { return in::g_sessBlock; }
}
