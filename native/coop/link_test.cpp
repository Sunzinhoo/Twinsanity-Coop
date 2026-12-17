// clang++ -std=gnu++2c -static native/coop/link_test.cpp -lws2_32 -lbcrypt -o build/link_test.exe
#include "../../src/platform/native/coop_link.h"
#include "Effects.h"
#include "Crates.h"
#include <cassert>
#include <cstdio>
#include <limits>

using namespace Coop;
constexpr char Code[] = "0123456789abcdef0123456789abcdef";

static void TestChat()
{
    Chat a,b;
    a.Update(100,15,true,true);
    b.Update(100,16,true,true);
    a.editing = true;
    a.draft = "  Oi, tudo bem?  ";
    a.Submit();
    auto first = a.Due();
    assert(first && first->text == "Oi, tudo bem?" && !a.Due());
    assert(b.Receive(first->id,first->text,110));
    a.Update(340,15,true,true);
    assert(a.Due() && b.Receive(first->id,first->text,340) && b.lines.size() == 1);
    a.Confirm(first->id);
    assert(!a.Due() && first->state == Chat::State::Delivered);
    assert(!b.Receive(2,"",350) && !b.Receive(2," \n",350) && !b.Receive(2,"   ",350));
    assert(!b.Receive(2,std::string(Chat::Limit+1,'a'),350));
    assert(b.Receive(2,"a\xe7\xe3o",360) && !b.Receive(1,"replay",370));
    a.editing = true;
    a.draft = "Oi";
    a.Submit();
    a.Update(8500,15,false,true);
    assert(!a.Due() && a.lines.back().state == Chat::State::Failed);
    a.Update(9000,17,true,true);
    assert(a.lines.empty() && !a.Due());
}

static void TestCrates()
{
    CrateStream sender, receiver;
    CrateKey first{-228,0,45,3}, stacked{-228,8,45,3}, other{-255,0,74,3};
    unsigned seen = 0;
    auto hide = [&](CrateKey key, uint64_t) {
        assert(key == (seen ? other : stacked));
        ++seen;
    };
    assert(CrateRespawnMs == 6000);
    assert(sender.Add(first,10));
    assert(!sender.Add(first,12)); // Drop and sound of the same crate.
    receiver.Receive(sender.Pack(15),15,hide); // No history on join.
    assert(sender.Add(stacked,100));
    auto lost = sender.Pack(101);
    assert(sender.Add(other,120));
    auto resent = sender.Pack(240);
    receiver.Receive(resent,240,hide);
    receiver.Receive(lost,250,hide);
    receiver.Receive(resent,260,hide);
    assert(seen == 2 && sender.Pack(621).events[0].serial == 0);
    assert(receiver.Add(first,800) && sender.Add(first,800));
    receiver.Receive(sender.Pack(820),820,hide); // Simultaneous local break.
    receiver.Reset();
    receiver.Receive(sender.Pack(860),860,hide); // Reconnect.
    assert(seen == 2);

    CrateKey switchBox{182,292,26,DetonatorCrate}, distant{135,292,131,NitroCrate};
    assert(!sender.LinkedBlast(distant,1000));
    assert(sender.Add(switchBox,1000));
    assert(sender.LinkedBlast(distant,1250));
    assert(!sender.LinkedBlast(distant,1501));
    sender.Reset();
    CrateKey tnt{43,-23,363,TntCrate};
    assert(sender.Add(tnt,2000));
    assert(!sender.LinkedBlast(distant,2100));
    uint64_t tick = 2000;
    for (CrateKey target : {CrateKey{30,-23,363,NitroCrate}, {17,-22,364,NitroCrate},
                            {5,-20,364,NitroCrate}, {-7,-21,366,NitroCrate},
                            {-20,-21,367,NitroCrate}, {-33,-19,367,NitroCrate}})
    {
        tick += 220;
        assert(sender.LinkedBlast(target,tick));
        assert(sender.Add(target,tick));
        assert(!sender.Add(target,tick+1));
    }
    sender.Reset();
    assert(!sender.LinkedBlast(tnt,tick+1));
}

static void TestEffects()
{
    EffectHistory history;
    EffectQueue queue;
    Pose pose{};
    pose.h.root.m[3][0] = 4.f;
    unsigned heard = 0;
    auto play = [&](SoundEvent e, float x, float, float) {
        assert(e.id == 0x85 && e.volume == 100 && e.pitch == 90 && x == 4.f);
        ++heard;
    };
    assert(!history.Add(0, 0xffff, 1, 1));
    assert(!history.Add(0, 0x89, 1, std::numeric_limits<float>::quiet_NaN()));
    assert(history.Add(10, 0x89, -1, 1));
    pose.sounds = history.Pack(20);
    queue.Receive(pose,20,40); // join after a jump
    assert(history.Add(50, 0x85, -1, .9f));
    pose.sounds = history.Pack(70); // lost first copy, 20 ms old on resend
    queue.Receive(pose,70,40);
    pose.h.root.m[3][0] = 8.f;
    queue.Receive(pose,80,40);
    queue.Tick(89,play);
    assert(!heard);
    queue.Tick(90,play);
    queue.Receive(pose,100,40);
    queue.Tick(170,play);
    assert(heard == 1);
    assert(history.Add(200, 0x86, -1, 1));
    pose.sounds = history.Pack(200);
    queue.Receive(pose,200,40);
    queue.Reset(); // pause before playback
    queue.Receive(pose,220,40);
    queue.Tick(280,play);
    assert(heard == 1);
    assert(history.Pack(381).events[0].serial == 0);
    pose.sounds.events[0] = {99,0xffff,0,100,100,0,0};
    pose.sounds.events[1] = {100,0x89,0,100,100,2,0};
    pose.sounds.events[2] = {101,0x89,999,100,100,0,0};
    queue.Receive(pose,400,40);
    queue.Tick(450,play);
    assert(heard == 1);

    // A missed packet while running must not drag a step along with the next pose.
    history.Clear();
    assert(!history.Step(500,128,false,true,1,1,8,0));
    assert(!history.Step(500,10,false,true,1,1,NAN,0));
    assert(history.Step(500,10,true,true,.3f,1,8.25f,-.5f));
    pose.sounds = history.Pack(510,&pose.h.root);
    assert(pose.sounds.events[0].group == 144);
    pose.h.root.m[3][0] = 9.f;
    pose.sounds = history.Pack(530,&pose.h.root);
    queue.Receive(pose,530,40);
    queue.Receive(pose,531,40);
    queue.Tick(541,[&](SoundEvent e,float x,float,float z){
        assert(IsStep(e.id) && (e.id & StepSecond) && (e.id & StepSurfaceMask) == 10);
        assert(x == 8.25f && z == -.5f && e.volume == 30);
        ++heard;
    });
    assert(heard == 2);
    pose.h.root.m[3][0] = 20.f;
    assert(!history.Pack(550,&pose.h.root).events[0].serial);
}

int main()
{
    TestEffects();
    TestChat();
    TestCrates();
    Packet p{};
    p.h = {Magic,1,1,25,10,5,20,0};
    p.h.root.m[3][3] = 1;
    for (auto& j : p.joints) j.m[3][3] = 1;
    Receiver r;
    assert(!r.Accept(p,1));
    ++p.h.sequence; // lose part 1 and start a new frame
    p.h.part = 1;
    assert(!r.Accept(p,2));
    assert(!r.Accept(p,3));
    p.h.part = 0;
    assert(r.Accept(p,4));
    assert(!r.Accept(p,5));
    assert(r.current.h.fruit == 10 && r.current.h.sequence == 2);
    ++p.h.sequence;
    p.h.count = 1;
    p.joints[0].m[0][0] = std::numeric_limits<float>::quiet_NaN();
    assert(!r.Accept(p,6));
    p.joints[0].m[0][0] = 0;
    p.h.count = 256;
    assert(!r.Accept(p,7));
    p.h.count = 1;
    p.h.session = 2;
    assert(!r.Accept(p,8));
    assert(r.Accept(p,2200));
    assert(Newer(0,0xffffffffu) && !Newer(1,2));
    assert(PrivateAddress(0x64400001) && !PrivateAddress(0x64800000));
    sockaddr_in local{}, remote{};
    assert(!PrivateAddress(0x1a010203));
    assert(!ConfigureAddresses(local,remote,"26.1.2.3",nullptr));
    assert(!ConfigureAddresses(local,remote,"26.1.2.3","10.0.0.2"));
    assert(!ConfigureAddresses(local,remote,"8.8.8.8","26.4.5.6"));
    assert(!ConfigureAddresses(local,remote,"26.255.255.255","26.4.5.6"));
    assert(!ConfigureAddresses(local,remote,"26.0.0.0","26.4.5.6"));
    assert(ConfigureAddresses(local,remote,"26.1.2.3","26.4.5.6"));
    assert(ntohl(local.sin_addr.s_addr)==0x1a040506 && ntohl(remote.sin_addr.s_addr)==0x1a010203);
    Pose a{};
    a.h = p.h;
    a.h.count = 97;
    EffectHistory effects;
    assert(effects.Add(50, 0x89, -1, 1));
    a.sounds = effects.Pack(65);
    CrateStream crates;
    CrateKey key{-228,0,45,3};
    assert(crates.Add(key,60));
    a.crates = crates.Pack(65);
    a.h.root.m[3][1] = -88.f;
    for (U i=0; i<a.h.count; ++i)
    {
        a.joints[i].m[3][3] = 1;
        a.joints[i].m[2][1] = float(i);
    }
    {
        Link host, guest;
        assert(host.Open("127.0.0.1",Code,55661,55662));
        assert(guest.Open("127.0.0.1",Code,55662,55661));
        assert(host.Send(a));
        assert(guest.Send(a));
        Sleep(50);
        assert(host.Poll(5000) && guest.Poll(5000));
        assert(guest.rx.current.joints[96].m[2][1] == 96.f);
        assert(guest.rx.current.sounds.events[0].id == 0x89);
        assert(guest.rx.current.sounds.events[0].ageMs == 15);
        assert(guest.rx.current.crates.events[0].key == key);
        assert(host.rx.current.h.root.m[3][1] == -88.f);
        a.h.count = 96;
        assert(host.Send(a));
        Sleep(50);
        assert(guest.Poll(5050) && !guest.rx.current.sounds.tag);
        assert(!guest.rx.current.crates.tag);
        assert(guest.rx.current.joints[95].m[2][1] == 95.f);
        a.h.count = 0;
        assert(host.Send(a));
        Sleep(50);
        assert(guest.Poll(5100) && !guest.rx.current.h.count);
        Chat h,g;
        h.Update(5100,host.rx.current.h.session,true,true);
        g.Update(5100,guest.rx.current.h.session,true,true);
        h.editing = true;
        h.draft = "Ol\xe1!";
        h.Submit();
        auto line = h.Due();
        host.SendChat(Chat::Message,line->id,line->text);
        host.SendChat(Chat::Message,line->id,line->text);
        guest.SendChat(Chat::Message,1,"Tudo bem?");
        host.SendSkin(2,5110);
        guest.SendSkin(3,5110);
        Sleep(30);
        assert(!guest.Poll(5150,&g) && g.lines.size() == 1 && g.lines.front().text == line->text);
        Sleep(30);
        assert(!host.Poll(5180,&h) && h.lines.size() == 2 && h.lines.back().text == "Tudo bem?");
        assert(h.lines.front().state == Chat::State::Delivered && guest.rx.seen == 5100);
        assert(host.PeerSkin()==3 && guest.PeerSkin()==2);
        assert(host.Send(a));
        host.SendSkin(0,5181);
        Sleep(30);
        assert(guest.Poll(5220,&g) && guest.PeerSkin()==0);
        std::puts("PASS: independent skins on both sides, reset to original");
    }
    {
        Link host, guest;
        assert(host.Open("127.0.0.1",Code,55663,55664));
        assert(guest.Open("127.0.0.1","1123456789abcdef0123456789abcdef",55664,55663));
        assert(host.Send(a));
        Sleep(50);
        assert(!guest.Poll(5200));
    }
    std::puts("PASS: loopback, animation, idle, wrong room, dropped/duplicate/reordered packets, invalid matrices, restart");
}
