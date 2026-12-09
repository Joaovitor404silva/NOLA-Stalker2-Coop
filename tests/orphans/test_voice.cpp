#include "fake_or.h"
#include "s2m_wshot.h"
#include "s2m_wvoice_logic.h"

#include <cstdio>
#include <string>

using fo::Obj;
using fo::W;

namespace
{
    int g_fail = 0, g_n = 0;
    void ck(bool ok, const char* name)
    {
        ++g_n;
        if (!ok) ++g_fail;
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    }
    int count(const std::string& needle)
    {
        int n = 0;
        for (auto& s : W().trace)
            if (s.find(needle) != std::string::npos) ++n;
        return n;
    }
    std::string out_ws() { return W().tags["WS"](); }
    Obj* sub(Obj* owner, const std::string& cls, const std::string& n)
    {
        Obj* o = fo::make(cls, n);
        o->owner = owner;
        return o;
    }
    int g_id = 0;
    Obj* npc(const std::string& n, double x, double y)
    {
        Obj* p = fo::make("BP_NPC_C", n);
        p->pawn = true;
        p->loc = {x, y, 0};
        p->mesh = sub(p, "SkeletalMeshComponent", n + "_mesh");
        p->ai = sub(p->mesh, "AnimInstance", n + "_ai");
        p->mesh->ai = p->ai;
        p->ai->face = sub(p->ai, "SkeletalMeshComponent", n + "_face");
        p->ai->face->ai = sub(p->ai->face, "AnimInstance", n + "_fai");
        return p;
    }
    Obj* line(Obj* p, const std::string& sid, double len, double blend)
    {
        std::string full = "/Game/_STALKER2/Animations/CharacterHead/Zalissya/Bark/EN/AS_FAC_EN_VoiceA_" + sid + ".AS_FAC_EN_VoiceA_" + sid;
        Obj* m = fo::make("AnimMontage", "Mont_" + sid + "_" + std::to_string(++g_id), false, full);
        m->len = len;
        m->blend = blend;
        m->pos = 0;
        p->ai->face->ai->mont = m;
        return m;
    }
    void quiet(Obj* p) { p->ai->face->ai->mont = nullptr; }
    double g_t = 5000;
    void tick(double dt = 0.3)
    {
        g_t += dt;
        fo::advance(g_t);
        W().rows["wshotWs"]();
    }
    void reset(const char* role)
    {
        s2m_wshot::reset();
        W().role = role;
        W().nviews = 1;
        W().you = 1;
        W().x1.clear();
        W().trace.clear();
        W().flags.clear();
        W().hostCopy = false;
        W().nat.clear();
        W().snap = x0::Snap{};
        W().snap.ok = true;
        g_t += 50;
        fo::advance(g_t);
    }
    void host(int stop)
    {
        reset("host");
        W().flags["wvoice"] = x0::Val::I(1);
        W().flags["wvface"] = x0::Val::I(1);
        W().flags["wsply"] = x0::Val::I(0);
        if (stop >= 0) W().flags["wvstop"] = x0::Val::I(stop);
        W().snap.has_pos = true;
        W().snap.x = 1000;
        W().snap.y = 1000;
    }
    void client(int stop, int own)
    {
        reset("client");
        W().flags["wvoice"] = x0::Val::I(1);
        W().flags["wsfx"] = x0::Val::I(2);
        W().flags["wsply"] = x0::Val::I(0);
        W().flags["wvsw"] = x0::Val::I(1);
        if (stop >= 0) W().flags["wvstop"] = x0::Val::I(stop);
        if (own >= 0) W().flags["wvown"] = x0::Val::I(own);
    }
    int g_sq = 0;
    void rx(const std::string& body)
    {
        W().x1 = "#WS:" + std::to_string(++g_sq) + "," + body;
    }
}

int main()
{
    using namespace wvoice;
    fo::init_modules();
    fo::make("AkGameplayStatics", "AkGS", true, "/Script/AkAudio.Default__AkGameplayStatics");
    fo::make("AkAudioEvent", "VO_1", true, "/Game/_STALKER2/Audio/WwiseAudio/Events/Voiceover/X/VO_1.VO_1");
    fo::make("AkAudioEvent", "VO_2", true, "/Game/_STALKER2/Audio/WwiseAudio/Events/Voiceover/X/VO_2.VO_2");
    fo::make("AkAudioEvent", "SFX_AK74_Oneshot", true, "/Game/_STALKER2/Audio/WwiseAudio/Events/Weapons/AR/AK74/AK74_Fire/SFX_AK74_Oneshot.SFX_AK74_Oneshot");
    fo::make("AkSwitchValue", "Voice-A", true, "/Game/_STALKER2/Audio/WwiseAudio/Switches/Voiceover/Voice/Voice-A.Voice-A");
    Obj* me = fo::make("BP_Stalker2Character_C", "Me");
    me->pawn = true;

    ck(cut(2.0, 6.0, 0.25) && !cut(5.4, 6.0, 0.25) && !cut(5.35, 6.0, 0.25) && cut(5.3, 6.0, 0.25), "cut: a line that stops before length - blend out - 2 polls was cut");
    ck(!cut(2.0, -1, 0.25) && !cut(2.0, 0, 0) && !cut(-1, 6.0, 0.25), "cut: unknown length or position is never a cut");
    ck(leaf("Voiceover/X/VO_9") == "VO_9" && leaf("/Game/A/VO_9.VO_9") == "VO_9" && leaf("VO_9") == "VO_9", "leaf: event name of a short and a full path");
    ck(gap_cap(true, 1.0, false, false) && gap_cap(true, 1.0, true, true) && !gap_cap(true, 1.0, true, false) && !gap_cap(true, 1.6, false, true) && !gap_cap(false, 0, false, true),
       "gap: the 1.5 s cap stays for the same line; another line passes only with wvstop");
    ck(own_gate(true, true, true, false) == Own::mute && own_gate(true, false, true, false) == Own::hold && own_gate(true, false, true, true) == Own::play && own_gate(true, false, false, false) == Own::play &&
           own_gate(false, true, true, false) == Own::play,
       "own gate: local speech mutes, a host dialog copy holds once, flag off plays");
    {
        auto e = s2m_wshot::pure::ws_parse("7,Bandit_1,x,Voiceover/X/VO_1,0;8,Bandit_1,v,Voiceover/X/VO_2,65");
        ck(e.size() == 2 && e[0].k == "x" && e[0].nm == "Bandit_1" && e[0].pl == "Voiceover/X/VO_1" && e[1].k == "v", "parse: the stop entry kind x is read");
    }

    {
        host(1);
        Obj* b = npc("HBandit_1", 1500, 1000);
        tick();
        tick();
        Obj* m = line(b, "123", 6.0, 0.25);
        tick();
        ck(out_ws().find("HBandit_1,v,Voiceover/Zalissya/VO_Bark/VO_123,65") != std::string::npos, "host: the line start is sent");
        m->pos = 2.0;
        tick();
        ck(out_ws().find(",x,") == std::string::npos, "host: no stop while the line plays");
        quiet(b);
        tick();
        ck(out_ws().find("HBandit_1,x,Voiceover/Zalissya/VO_Bark/VO_123,0") != std::string::npos, "host: a line cut at 2.0 of 6.0 s sends a stop (skip mirrored)");
        ck(count("cortada aqui em 2.0 de 6.0 s") == 1, "host: the cut is logged");
        b->alive = false;
    }
    {
        host(1);
        Obj* b = npc("HBandit_2", 1500, 1000);
        tick();
        tick();
        Obj* m = line(b, "124", 6.0, 0.25);
        tick();
        m->pos = 5.5;
        tick();
        quiet(b);
        tick();
        ck(out_ws().find(",x,") == std::string::npos, "host: a line that ends by itself sends no stop");
        b->alive = false;
    }
    {
        host(1);
        Obj* b = npc("HBandit_3", 1500, 1000);
        tick();
        tick();
        Obj* m = line(b, "125", 6.0, 0.25);
        tick();
        m->pos = 1.0;
        tick();
        line(b, "126", 4.0, 0.25);
        tick();
        std::string o = out_ws();
        ck(o.find("HBandit_3,v,Voiceover/Zalissya/VO_Bark/VO_126,65") != std::string::npos && o.find("HBandit_3,x,Voiceover/Zalissya/VO_Bark/VO_125,0") != std::string::npos,
           "host: a line replaced early sends the new line and the stop of the old one");
        b->alive = false;
    }
    {
        host(1);
        Obj* b = npc("HBandit_4", 1500, 1000);
        tick();
        tick();
        Obj* m = line(b, "127", 0, 0.25);
        tick();
        m->pos = 1.0;
        tick();
        quiet(b);
        tick();
        ck(out_ws().find(",x,") == std::string::npos, "host: a line without a known length never sends a stop");
        b->alive = false;
    }
    {
        host(0);
        Obj* b = npc("HBandit_5", 1500, 1000);
        tick();
        tick();
        Obj* m = line(b, "128", 6.0, 0.25);
        tick();
        m->pos = 2.0;
        tick();
        quiet(b);
        tick();
        ck(out_ws().find(",x,") == std::string::npos && count("Montage_GetPosition") == 0, "host: wvstop=0 sends no stop (old behaviour)");
        b->alive = false;
    }

    Obj* c1 = npc("CBandit_1", 300, 0);
    {
        client(1, 0);
        W().nat["Bandit_1"] = c1;
        rx("Bandit_1,v,Voiceover/X/VO_1,1");
        tick();
        ck(count("SpawnAkComponentAtLocation VO_1") == 1 && count("PostAkEventAndWaitForEnd VO_1") == 1 && count("PostEventAtLocation") == 0, "client: a mirrored line plays on its own component");
        W().trace.clear();
        rx("Bandit_1,x,Voiceover/X/VO_2,0");
        tick();
        ck(count(" Stop") == 0, "client: a stop for another line does not stop this one");
        rx("Bandit_1,x,Voiceover/X/VO_1,0");
        tick();
        ck(count(" Stop") == 1 && count("o host cortou a fala") == 1, "client: the host's stop ends the mirrored line");
        W().trace.clear();
        rx("Bandit_1,x,Voiceover/X/VO_1,0");
        tick();
        ck(count(" Stop") == 0 && count("PostEventAtLocation") == 0 && count("SpawnAkComponentAtLocation") == 0, "client: a repeated stop does nothing and plays nothing");
    }
    {
        client(1, 0);
        W().nat["Bandit_1"] = c1;
        rx("Bandit_1,v,Voiceover/X/VO_1,1");
        tick();
        W().trace.clear();
        rx("Bandit_1,v,Voiceover/X/VO_2,1");
        tick();
        ck(count(" Stop") == 1 && count("PostAkEventAndWaitForEnd VO_2") == 1, "client: the next line of the same NPC stops the old one and plays (no overlap)");
        W().trace.clear();
        rx("Bandit_1,v,Voiceover/X/VO_2,1");
        tick();
        ck(count("PostAkEventAndWaitForEnd") == 0 && count(" Stop") == 0, "client: the same line again inside 1.5 s is not played twice");
    }
    {
        client(1, 0);
        W().nat["Bandit_1"] = c1;
        rx("Bandit_1,v,Voiceover/X/VO_1,65");
        tick();
        ck(count("SetSwitch Voice-A") == 1 && count("PostAkEventAndWaitForEnd VO_1") == 1, "client: the voice switch path still plays");
        W().trace.clear();
        rx("Bandit_1,x,Voiceover/X/VO_1,0");
        tick();
        ck(count(" Stop") == 1, "client: a line played with a voice switch is stopped too");
    }
    {
        client(0, 0);
        W().nat["Bandit_1"] = c1;
        rx("Bandit_1,v,Voiceover/X/VO_1,1");
        tick();
        ck(count("PostEventAtLocation VO_1") == 1 && count("SpawnAkComponentAtLocation") == 0, "client: wvstop=0 keeps PostEventAtLocation (old behaviour)");
        W().trace.clear();
        rx("Bandit_1,v,Voiceover/X/VO_2,1");
        tick();
        ck(count("PostEventAtLocation") == 0, "client: wvstop=0 keeps the 1.5 s cap for any line (old behaviour)");
        rx("Bandit_1,x,Voiceover/X/VO_1,0");
        tick();
        ck(count(" Stop") == 0 && count("PostEventAtLocation") == 0 && count("SpawnSystemAtLocation") == 0, "client: wvstop=0 ignores a stop entry and never plays it as a shot");
    }
    {
        client(1, 1);
        W().nat["Bandit_1"] = c1;
        line(c1, "900", 5.0, 0.25);
        rx("Bandit_1,v,Voiceover/X/VO_1,1");
        tick();
        ck(count("SpawnAkComponentAtLocation") == 0 && count("PostEventAtLocation") == 0 && count("copia local ja fala") == 1, "client: no mirrored voice while the local copy speaks (one voice source)");
        quiet(c1);
        W().trace.clear();
        rx("Bandit_1,v,Voiceover/X/VO_2,1");
        tick();
        ck(count("PostAkEventAndWaitForEnd VO_2") == 1, "client: the mirror plays again once the local copy is silent");
        W().trace.clear();
        line(c1, "901", 5.0, 0.25);
        tick(0.1);
        ck(count(" Stop") == 1 && count("a copia local comecou a falar") == 1, "client: a playing mirrored line stops when the local copy starts to speak");
        quiet(c1);
    }
    {
        client(1, 0);
        W().nat["Bandit_1"] = c1;
        line(c1, "902", 5.0, 0.25);
        rx("Bandit_1,v,Voiceover/X/VO_1,1");
        tick();
        ck(count("PostAkEventAndWaitForEnd VO_1") == 1, "client: wvown=0 plays the mirror over the local copy (old behaviour)");
        quiet(c1);
    }
    {
        client(1, 1);
        W().nat["Bandit_1"] = c1;
        W().hostCopy = true;
        rx("Bandit_1,v,Voiceover/X/VO_1,1");
        tick(0.1);
        ck(count("SpawnAkComponentAtLocation") == 0 && count("PostEventAtLocation") == 0, "client: inside a copy of the host's dialog a mirrored line waits");
        line(c1, "903", 5.0, 0.25);
        tick(0.3);
        tick(0.3);
        ck(count("SpawnAkComponentAtLocation") == 0 && count("PostEventAtLocation") == 0, "client: the waiting line is dropped when the local copy speaks it");
        quiet(c1);
        W().trace.clear();
        rx("Bandit_1,v,Voiceover/X/VO_2,1");
        tick(0.1);
        ck(count("SpawnAkComponentAtLocation") == 0, "client: second line waits too");
        tick(0.3);
        tick(0.3);
        ck(count("PostAkEventAndWaitForEnd VO_2") == 1, "client: a waiting line plays after the wait when the local copy stays silent");
    }
    {
        client(1, 1);
        W().nat["Bandit_1"] = c1;
        W().hostCopy = true;
        rx("Bandit_1,v,Voiceover/X/VO_1,1");
        tick(0.1);
        rx("Bandit_1,x,Voiceover/X/VO_1,0");
        tick(0.1);
        tick(0.3);
        tick(0.3);
        ck(count("SpawnAkComponentAtLocation") == 0 && count("PostEventAtLocation") == 0, "client: a waiting line the host cut is never played");
    }

    std::printf("%d/%d passed\n", g_n - g_fail, g_n);
    return g_fail ? 1 : 0;
}
