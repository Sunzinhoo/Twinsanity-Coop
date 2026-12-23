// clang++ -std=gnu++2c -static native/coop/link_test.cpp -lws2_32 -lbcrypt -o build/link_test.exe
#include "../../src/platform/native/coop_link.h"
#include "Effects.h"
#include "FieldLanding.h"
#include "SessionSounds.h"
#include "Crates.h"
#include <cassert>
#include <cstdio>
#include <limits>

using namespace Coop;
constexpr char Code[] = "0123456789abcdef0123456789abcdef";

static void TestBossFinish()
{
    BossFinish a,b;
    assert(!a.Complete(3501,5) && !a.Due(10)); // solo
    a.Bind(20,1,2,0);
    assert(!a.Complete(3501,10)); // partner without CBF1
    a.Bind(20,3,2,0);
    b.Bind(10,2,3,0);
    a.Receive(20,1,b.Outgoing(),20);
    b.Receive(10,1,a.Outgoing(),20);
    assert(a.Complete(3501,30) && a.Due(31));
    b.Receive(10,2,a.Outgoing(),40);
    assert(!a.Tick(true,40) && a.waiting && !b.waiting);
    a.Receive(20,2,b.Outgoing(),50); // echo alone is not a win
    assert(a.Tick(true,50)==BossFinish::None && a.waiting);
    a.Receive(20,3,{2,3,0,3753,3501},55); // another fight in the same arena
    assert(!a.Tick(true,55));
    assert(b.Complete(3501,60));
    a.Receive(20,4,b.Outgoing(),70);
    a.Receive(20,3,{2,3,0,0,0},71); // reordered
    assert(a.Tick(true,72)==BossFinish::Together && a.Due(72));
    assert(!b.Tick(true,80) && b.waiting);
    assert(a.Due(530)); // lost release, replay through the cutscene
    b.Receive(10,5,a.Outgoing(),531);
    assert(b.Tick(true,532)==BossFinish::Together);
    assert(!a.Complete(3501,535) && a.Complete(3753,536));
    assert(!a.Tick(true,540));
    a.Bind(20,3,2,1); // shared death while waiting
    a.Receive(20,6,{2,3,0,3753,3753},550);
    a.Receive(20,7,{2,4,1,3753,3753},551);
    a.Receive(21,8,{2,3,1,3753,3753},552);
    assert(!a.waiting && !a.received && !a.won);
    a.Receive(20,9,{2,3,1,0,0},600);
    assert(a.Complete(3501,601));
    assert(!a.Tick(false,8599) && a.Tick(false,8600)==BossFinish::Offline && !a.waiting);
    std::puts("PASS: boss finish, both wins, stages, retries, legacy, attempts, visits and disconnect");
}

static void TestBossDeaths()
{
    BossDeaths a,b;
    assert(!a.Due(0) && !a.Pending() && !a.Died());
    a.Begin(20,1,3);
    b.Begin(10,3,1);
    assert(a.Died() && !a.Died());
    assert(a.Due(1) && !a.Due(60) && a.Due(101)); // first packet lost
    b.Receive(10,a.serial,a.Outgoing());
    assert(b.Pending() && b.Died() && !b.Pending());
    b.Receive(10,a.serial,a.Outgoing());
    assert(b.Due(103));
    a.Receive(20,b.serial,b.Outgoing());
    assert(!a.Pending() && a.losses==1 && b.losses==1);
    a.Respawn();
    a.Receive(20,b.serial+1,b.Outgoing());
    assert(!a.Pending()); // late packet after respawn
    b.Respawn();
    assert(a.Died() && b.Died()); // simultaneous
    assert(a.Due(201) && b.Due(201));
    a.Receive(20,b.serial,b.Outgoing());
    b.Receive(10,a.serial,a.Outgoing());
    a.Respawn();
    b.Respawn();
    assert(!a.Pending() && !b.Pending() && a.losses==2 && b.losses==2);
    b.Receive(10,4,{1,3,5}); // impossible jump
    b.Receive(10,4,{1,5,3}); // wrong visit
    b.Receive(20,4,{1,3,3}); // wrong session
    assert(!b.Pending());
    b.Begin(10,4,2);
    b.Receive(10,5,{1,3,1}); // previous encounter
    assert(!b.Pending() && !b.received);
    std::puts("PASS: boss deaths, loss, duplicate, simultaneous, checkpoint, visit, session");
}

static void TestBossCircle()
{
    BossCircle a,b;
    BossCircle::Point at{5,0,6}, away{9,0,6};
    assert(BossCircle::Inside({7.25f,0,6},at));
    assert(!BossCircle::Inside({5,4,6},at) && !BossCircle::Inside(away,at));
    a.Receive(20,1,{},1);
    b.Receive(10,1,{},1);
    a.Arm(91,at,5);
    a.Update(20,true,true,at,10);
    auto first=a.local;
    b.Receive(10,2,first,20);
    b.Arm(91,{6,0,6},25);
    assert(b.local.center.x==at.x);
    a.Update(20,true,true,away,30);
    assert(!a.local.ticket);
    b.Update(10,true,false,at,40);
    assert(!b.Update(10,true,false,at,290));
    a.Receive(20,2,b.local,300);
    assert(!a.Update(20,true,true,away,301));
    b.Receive(10,3,a.local,302);
    b.Receive(10,2,first,303); // stale arrival
    assert(!b.Update(10,true,false,at,306) && !b.local.echo);
    a.Update(20,true,true,at,310);
    assert(a.local.ticket!=first.ticket && !a.local.echo);
    b.Receive(10,4,a.local,320);
    assert(!b.Update(10,true,false,at,330));
    a.Receive(20,3,b.local,340);
    assert(!a.Update(20,true,true,at,345)); // wait for continuous presence
    assert(a.Update(20,true,true,at,560)==BossCircle::Together);
    b.Receive(10,5,a.local,570);
    assert(b.Update(10,true,false,at,580)==BossCircle::Together);
    a.Clear();
    a.Arm(92,at,700);
    a.Update(20,true,true,at,710);
    assert(!a.Update(20,false,true,at,735) && !a.local.ticket);
    assert(a.Update(20,false,true,at,8700)==BossCircle::Offline);
    b.Receive(11,1,{},9000);
    assert(!b.local.arena && b.peer==11);
    std::puts("PASS: boss circle, departure, stale re-entry, dwell, both inside, pause and disconnect");
}

static void TestSceneVote()
{
    SceneVote a,b;
    assert(!a.Approved(10));
    a.Accept();
    assert(!a.Approved(20) && a.Approved(180));
    a.Begin(2,42,5,7,1);
    b.Begin(1,42,7,5,3);
    b.Accept();
    a.Receive(2,b.local);
    assert(a.otherIcon==3 && a.local.ack && !a.Approved(500));
    b.Receive(1,a.local);
    assert(!b.Approved(800));
    a.Accept();
    // Neither a different partner nor a previous visit can acknowledge us.
    a.Receive(3,{42,7,5,1,1,1});
    a.Receive(2,{42,6,5,1,1,1});
    a.Receive(2,{42,7,4,1,1,1});
    a.Receive(2,{43,7,5,1,1,1});
    assert(!a.Approved(1000));
    b.Receive(1,a.local);
    assert(!b.Approved(1010) && b.Approved(1410));
    b.repeatUntil=3200;
    assert(b.Due(1410) && !b.Due(1411) && b.Due(1490));
    a.Receive(2,b.local);
    a.Receive(2,{42,7,5,3,0,0});
    assert(!a.Approved(1500) && a.Approved(1900));
    assert(!b.Due(3200));
    a.Begin(2,42,6,8,1);
    a.Receive(2,b.local);
    assert(!a.local.ack && !a.local.yes && !a.Approved(3300));
    std::puts("PASS: solo skip, 2/2 vote, loss, stale visits, duplicates and repeat");
}

static void TestSceneHistory()
{
    SyncMode a,b;
    a.host=a.offer=true;
    auto send=[](SyncMode& from,SyncMode& to,U id,uint64_t now) {
        to.Receive(id,++from.serial,from.Outgoing(now,false,{}),now);
    };
    send(a,b,1,10); send(b,a,2,20);
    // Two different directors. Starting, pausing or abandoning one is
    // not proof of completion. Only the game's actual end event counts.
    assert(a.Arrive(42,30,true) && b.Arrive(43,30,true));
    send(b,a,2,40); send(a,b,1,41);
    assert(a.Tick(2,true,42)==BossGate::None);
    send(b,a,2,1600);
    assert(a.Tick(2,true,1600)==BossGate::DifferentScenes);
    send(a,b,1,1610);
    assert(b.Tick(1,true,1610)==BossGate::DifferentScenes);
    a.Started(); b.Started();
    b.LeaveScene();
    assert(!b.FinishedWatching() && b.completed.empty());
    assert(b.Arrive(42,1620,true));
    send(b,a,2,1630);
    assert(!a.Reply(1630).key);
    assert(a.FinishedWatching()==42 && !a.FinishedWatching());
    // The player who already watched can restart or advance to another area.
    a.LeaveScene(); a.Enter(0); a.Enter(300);
    auto lost=a.Reply(1640);
    assert(lost.key==42 && lost.target==b.scene.visit);
    send(a,b,1,1650);
    b.Confirm(999,lost,1660);
    b.Confirm(1,{43,lost.target},1661);
    b.Confirm(1,{42,lost.target+1},1662);
    assert(b.Tick(1,true,1663)==BossGate::None);
    b.LeaveScene();
    assert(b.Arrive(42,1670,true));
    b.Confirm(1,lost,1671);
    assert(b.Tick(1,true,1672)==BossGate::None);
    send(b,a,2,1700);
    auto proof=a.Reply(1701);
    assert(proof.key==42 && proof.target!=lost.target);
    b.Confirm(1,proof,1710); b.Confirm(1,proof,1711);
    assert(b.Tick(1,false,1712)==BossGate::None);
    assert(b.Tick(1,true,1720)==BossGate::PartnerFinished);
    assert(!b.lockedEcho && !b.scene.waiting && b.Tick(1,true,1730)==BossGate::None);
    b.Started();
    assert(b.FinishedWatching()==42);
    assert(b.Arrive(42,1740,true));
    send(b,a,2,1750);
    b.Confirm(1,a.Reply(1750),1750); // both finished, only b restarted
    assert(b.Tick(1,true,1760)==BossGate::None);
    assert(b.Tick(1,true,2240)==BossGate::PartnerFinished && !b.lockedEcho);
    assert(b.Arrive(99,2270,false)); // boss
    b.Confirm(1,{99,b.scene.visit},2270);
    assert(b.Tick(1,true,2280)==BossGate::None);
    assert(a.Arrive(99,2290,false));
    send(a,b,1,2300); send(b,a,2,2310);
    assert(a.Tick(2,true,2310)==BossGate::Together);
    send(a,b,1,2320);
    assert(b.Tick(1,true,2320)==BossGate::Together);
    b.Started();
    assert(!b.FinishedWatching());
    // A completion reply was sent, then both arrived before it was consumed.
    assert(a.Arrive(100,2321,true) && b.Arrive(100,2321,true));
    send(b,a,2,2322); send(a,b,1,2323);
    b.Confirm(1,{100,b.scene.visit},2324);
    assert(b.Tick(1,true,2324)==BossGate::Together && b.lockedEcho==a.scene.visit);
    // A slow double KO cannot force solo on the faster peer. If the
    // checkpoints differ, release the confirmed replay after the grace.
    a.LeaveScene();
    b.restartTogetherUntil=10330;
    assert(b.Arrive(42,2330,true));
    send(b,a,2,2340); send(a,b,1,2341);
    b.Confirm(1,a.Reply(2342),2342);
    assert(b.confirmed && b.Tick(1,true,3000)==BossGate::None);
    send(a,b,1,10320);
    assert(b.Tick(1,true,10329)==BossGate::None);
    assert(b.Tick(1,true,10330)==BossGate::PartnerFinished);
    send(a,b,7,10331);
    assert(b.completed.empty() && !b.confirmed && !b.watching && !b.restartTogetherUntil);
    std::puts("PASS: scene completion, abort, checkpoint, loss, duplicates, new visits, both seen, boss and new session");
}

static void TestSceneBarrier()
{
    // Same list order, unrelated distances between allocations on the two PCs.
    struct Node { Node* next; };
    Node compact[3]{},scattered[10]{};
    compact[0].next=compact+1; compact[1].next=compact+2;
    scattered[0].next=scattered+9; scattered[9].next=scattered+4;
    const U key=SyncMode::SceneStep(77,3487,compact,compact+2);
    assert(key==SyncMode::SceneStep(77,3487,scattered,scattered+4));
    assert(key!=SyncMode::SceneStep(77,3487,scattered,scattered+9));
    assert(key!=SyncMode::SceneStep(78,3487,compact,compact+2));
    assert(key!=SyncMode::SceneStep(77,3488,compact,compact+2));

    SyncMode a,b;
    a.host=a.offer=true;
    auto send=[](SyncMode& from,SyncMode& to,U id,uint64_t now) {
        to.Receive(id,++from.serial,from.Outgoing(now,false,{}),now);
    };
    send(a,b,1,1); send(b,a,2,2);
    assert(a.Arrive(key,3));
    send(a,b,1,4);
    assert(b.Arrive(key+1,5));
    for (U t=10;t<=1510;t+=100)
    {
        send(b,a,2,t);
        assert(a.Tick(2,true,t)==(t<1510 ? BossGate::None : BossGate::DifferentScenes));
    }
    assert(!a.lockedEcho && !a.scene.waiting);
    // The first release was lost. A later heartbeat unblocks B individually.
    send(a,b,1,1800);
    assert(b.Tick(1,true,1800)==BossGate::DifferentScenes && !b.lockedEcho);
    assert(a.Arrive(key,1900));
    for (U t=2000;t<=16000;t+=500)
    {
        send(a,b,1,t); send(b,a,2,t);
        assert(a.Tick(2,true,t)==BossGate::None && a.MissingAtScene()==1);
    }
    assert(b.Arrive(key,16001));
    send(b,a,2,16002); send(a,b,1,16003); send(b,a,2,16004);
    assert(a.Tick(2,true,16005)==BossGate::Together && b.Tick(1,true,16005)==BossGate::Together);
    std::puts("PASS: stable scene IDs across allocations, blocked directors, lost release, normal wait and next visit");
}

static void TestFieldLanding()
{
    FieldLanding f;
    using Point=BossRescue::Point;
    Point first{1,2,3},edge{4,2,3},bad{1,std::numeric_limits<float>::quiet_NaN(),3};
    assert(!f.Stable(true,first,1000));
    assert(!f.Stable(true,first,1000));
    assert(f.Stable(true,first,1150));
    assert(!f.Stable(true,edge,1200)); // discontinuity
    assert(!f.Stable(true,edge,1800)); // missed packets
    assert(!f.Stable(false,edge,1900));
    assert(!f.Stable(true,edge,2100));
    assert(!f.Stable(true,bad,2300));
    f.Observe(true,first,1000);
    f.Observe(false,first,1100);
    f.Observe(true,first,1200);
    f.fall=1300;
    assert(!f.RestorePrevious([](Point){return true;}));
    f.Observe(true,first,1400);
    f.Observe(true,edge,1650);
    f.Observe(true,bad,1900);
    f.fall=2000;
    int tries=0;
    assert(f.RestorePrevious([&](Point p){++tries; return p.x==first.x;}));
    assert(tries==2);
    f.fall=17000;
    assert(!f.RestorePrevious([](Point){return true;}));
    f={};
    f.Observe(true,first,1);
    for (unsigned i=1;i<=FieldLanding::Count+1;i++) f.Observe(true,{float(i),0,0},i*210);
    f.fall=6000;
    tries=0;
    assert(!f.RestorePrevious([&](Point p){++tries; return p.x==1;}));
    assert(tries==FieldLanding::Count);
    std::puts("PASS: field rescue, unstable peer, rejected floor, recent history and expiry");
}

static void TestCaveTransport()
{
    Link link;
    auto& rx=link.rx;
    Packet p{};
    p.h={Magic,7,10,12,0,0,51,0};
    p.h.root.m[3][3]=1;
    for (auto& bone:p.joints) bone.m[3][3]=1;
    auto send=[&](U seq,U part,uint64_t now) {
        p.h.sequence=seq; p.h.part=part;
        return rx.Accept(p,now);
    };
    for (U i=0;i<4;++i) assert(send(10,i,10)==(i==3));
    assert(!send(11,0,20) && !send(11,1,21) && !send(11,2,22));
    assert(!send(12,0,23) && send(11,3,24));
    assert(!send(12,1,25) && !send(12,2,26) && send(12,3,27));
    // One fragment missing from every frame for longer than the old timeout.
    p.h.root.m[3][0]=20;
    for (U seq=13;seq<300;++seq)
        for (U i:{0u,2u,3u}) assert(!send(seq,i,seq*40));
    assert(link.Online(12000) && rx.seen==27 && rx.current.h.sequence==12);
    assert(rx.RecentRoot(12000) && rx.RecentRoot(12000)->m[3][0]==20);
    assert(rx.current.h.root.m[3][0]==0);
    auto pos=rx.position;
    rx.Track(8,300,pos,13000);
    rx.Track(7,299,pos,13000);
    pos.root.m[3][0]=NAN;
    rx.Track(7,300,pos,13000);
    assert(!link.Online(15000) && !rx.RecentRoot(15000));
    assert(link.hud.Receive(7,1,{1,0,3,1,0},15001));
    assert(link.Online(15002) && !link.Online(18000));
    SyncMode a,b;
    a.host=a.offer=true;
    a.Enter(12); b.Enter(12);
    b.Receive(7,1,a.Outgoing(18001,false,{}),18001);
    a.Receive(8,1,b.Outgoing(18002,false,{}),18002);
    assert(!a.StartFieldRescue(9,{},18003));
    assert(a.StartFieldRescue(8,{},18004) && a.field.TimeLeft(18004)==5000);
    assert(a.field.Tick(true,23004)==BossRescue::Expired); // no survivor echo
    a.field={};
    assert(!a.StartFieldRescue(8,{},23005));
    a.Enter(13);
    a.Receive(8,2,b.Outgoing(23006,false,{}),23006);
    assert(!a.StartFieldRescue(8,{},23007));
    std::puts("PASS: interleaved cave poses, partial motion, liveness, timeouts and first rescue echo");
}

static void TestSyncMode()
{
    SyncMode a,b;
    a.host=true;
    assert(!a.Due(10) && !b.Due(10));
    a.offer=true;
    auto send=[](SyncMode& from,SyncMode& to,U id,uint64_t now) {
        to.Receive(id,++from.serial,from.Outgoing(now,false,{}),now);
    };
    assert(!a.Active(10) && !a.Arrive(42,10));
    send(a,b,1,20);
    send(b,a,2,30);
    assert(a.Active(30) && b.Active(30));
    assert(a.Arrive(42,50));
    send(a,b,1,55);
    assert(a.MissingAtScene()==1 && b.MissingAtScene()==0);
    for (U t=1000;t<12000;t+=1000) { send(a,b,1,t); send(b,a,2,t+1); }
    send(b,a,2,12000);
    assert(a.Tick(2,true,12000)==BossGate::None);
    send(a,b,1,12005);
    assert(b.Arrive(42,12010));
    assert(!b.MissingAtScene());
    send(b,a,2,12020);
    assert(!a.MissingAtScene());
    assert(a.Tick(2,true,12021)==BossGate::Together);
    // The first release can be lost. Subsequent heartbeats keep its echo.
    send(a,b,1,12500);
    assert(b.Tick(1,true,12500)==BossGate::Together);
    assert(a.Arrive(42,12550));
    assert(a.MissingAtScene()==1 && !b.MissingAtScene());
    send(a,b,1,12600);
    send(b,a,2,12620);
    assert(a.Tick(2,true,12620)==BossGate::None);
    assert(b.Arrive(43,12700));
    send(b,a,2,12750);
    assert(a.Tick(2,true,12750)==BossGate::None);
    assert(a.MissingAtScene()==1 && b.MissingAtScene()==1);
    assert(a.Tick(2,false,20800)==BossGate::Offline);
    assert(!a.Active(20800));
    assert(!a.MissingAtScene());
    a.Enter(77); b.Enter(77);
    a.field.Bind(2,a.visit,b.visit,0);
    b.field.Bind(1,b.visit,a.visit,0);
    send(a,b,1,21000); send(b,a,2,21001);
    assert(a.field.Fall({1,2,3},21010,SyncMode::Seconds*1000));
    assert(a.field.TimeLeft(21010)==5000);
    send(a,b,1,21011);
    assert(b.field.PartnerDown(21011));
    b.field.Tick(true,21012);
    send(b,a,2,26000);
    assert(a.field.Tick(true,26009)==BossRescue::None);
    assert(a.field.Tick(true,26010)==BossRescue::Revived);
    assert(a.field.shield==28010);
    send(a,b,1,28500); send(b,a,2,28501);
    assert(a.field.Fall({1,2,3},28510,5000));
    assert(b.field.Fall({3,2,1},28510,5000));
    send(a,b,1,28511);
    assert(b.field.Tick(true,28512)==BossRescue::BothDown);
    send(b,a,2,28513);
    assert(a.field.Tick(true,28514,a.PartnerFailed(28514))==BossRescue::BothDown);
    a.offer=false;
    assert(!a.Active(28515));
    std::puts("PASS: host sync, repeated scenes, lost reply, disconnect, 5s revive and double KO");
}

static void TestBossRescue()
{
    BossRescue a,b;
    BossRescue::Point at{1,0,2},away{4,0,2};
    a.Bind(2,10,11,0);
    b.Bind(1,11,10,0);
    a.Receive(3,1,b.local,1);
    auto invalid=b.local;
    invalid.spot.x=NAN;
    a.Receive(2,1,invalid,1);
    assert(!a.Fall(at,2));
    a.Receive(2,1,b.local,10);
    b.Receive(1,1,a.local,10);
    assert(a.Fall(at,20) && !a.Fall(at,21));
    b.Receive(1,2,a.local,30);
    assert(b.PartnerDown(30));
    b.Tick(true,50);
    assert(b.local.aliveFor==1);
    a.Receive(2,2,b.local,60);
    assert(a.Tick(true,410)==BossRescue::None && a.Ghost());
    assert(a.Tick(true,9980)==BossRescue::None);
    b.Receive(1,3,a.local,9981);
    b.Tick(true,9982);
    a.Receive(2,3,b.local,9983);
    assert(a.Tick(true,10019)==BossRescue::None && a.TimeLeft(10019)==1);
    assert(a.Tick(true,10020)==BossRescue::Revived);
    assert(!a.Ghost() && a.Tick(true,10021)==BossRescue::None);
    b.Receive(1,4,a.local,10022);
    assert(!b.local.aliveFor && !b.PartnerDown(10023));
    a.Receive(2,4,b.local,12010);
    assert(!a.Fall(at,12019) && a.Fall(at,12020));
    assert(a.Tick(true,12021)==BossRescue::None);
    auto stale=b.local;
    stale.aliveFor=1;
    a.Receive(2,5,stale,22019);
    assert(a.Tick(true,22020)==BossRescue::Expired);
    assert(a.Tick(true,22021)==BossRescue::None);
    a.Bind(2,10,11,1);
    a.Receive(2,6,b.local,23004);
    assert(!a.Compatible(23005));
    b.Bind(1,11,10,1);
    a.Receive(2,1,b.local,24000);
    b.Receive(1,1,a.local,24000);
    assert(a.Fall(at,24001));
    a.Tick(true,33990);
    b.Receive(1,2,a.local,33991);
    assert(b.Fall(away,33992));
    a.Receive(2,2,b.local,33993);
    assert(a.Tick(true,33994)==BossRescue::BothDown);
    assert(b.Tick(true,33994)==BossRescue::BothDown);
    std::puts("PASS: boss survival, 10s countdown, shield, stale echo and last-second double KO");
}

static void TestCortexBattle()
{
    CortexBattle host,guest;
    assert(!host.Due(1));
    host.Bind(2,10,12,0,true);
    guest.Bind(1,12,10,0,false);
    assert(host.Due(0) && !host.Due(10) && host.Due(25));
    uint64_t change=0;
    host.Choose(true,false,10,change);
    assert(!host.local.aim);
    host.Choose(true,true,4710,change);
    assert(host.local.aim);
    host.Choose(true,false,4711,change);
    assert(!host.local.aim);
    host.Choose(false,true,4712,change);
    assert(host.local.aim);
    auto& state=host.local;
    state.player={3,-16,-5};
    state.pose[0]={594,0,{2,-12,0},0,0,0,1};
    state.rays[2]={8,{2,-12,0},{3,-16,-5}};
    assert(!guest.Receive(9,1,state,80));
    assert(guest.Receive(1,2,state,100));
    assert(guest.Fresh(699) && !guest.Fresh(700));
    assert(!guest.Receive(1,2,state,101) && !guest.Receive(1,1,state,102));
    state.rays[2].to.x=NAN;
    assert(!guest.Receive(1,3,state,103));
    state.rays[2].to.x=1;
    state.pose[0].w=100;
    assert(!guest.Receive(1,3,state,104));
    state.pose[0].w=1;
    state.pose[0].kind=10;
    assert(!guest.Receive(1,3,state,105));
    state.pose[0].kind=594;
    guest.Bind(1,12,10,1,false);
    assert(!guest.Receive(1,4,state,107));
    assert(!guest.received && !guest.remote.rays[2].number);
    std::puts("PASS: battle aim, ghost retarget, packet loss, retries, stale attempt and invalid poses");
}

static void TestSessionHud()
{
    SessionHud hud;
    assert(!hud.Welcome(42,10));
    hud.visible=true;
    assert(!hud.Welcome(42,20));
    hud.paired=true;
    assert(!hud.Welcome(0,30) && hud.Welcome(42,40));
    assert(hud.Slide(40)<-280 && hud.Slide(430)>0 && hud.Slide(580)==0);
    assert(!hud.Welcome(42,600));
    hud.paired=false;
    hud.visible=false;
    assert(!hud.Welcome(42,3000));
    hud.paired=hud.visible=true;
    assert(!hud.Welcome(42,9000) && hud.Slide(9000)==0);
    assert(hud.Welcome(43,9010) && hud.Slide(9010)<-280);
    std::puts("PASS: welcome animation and sound once per session across pause and reconnect");
    RowMotion motion;
    SessionInfo::State portrait{30,0,3,1,SessionInfo::Playing};
    motion.Update(portrait,false,1500);
    motion.Update(portrait,true,2000);
    assert(!motion.strike);
    motion.Update(portrait,true,2150);
    assert(motion.nameX && motion.nameY && motion.strike>0 && motion.strike<1);
    portrait.status=SessionInfo::Ghost;
    portrait.icon=2;
    motion.Update(portrait,true,2600);
    assert(motion.strike==1 && !motion.nameX && !motion.nameY);
    motion.Update(portrait,false,2800);
    motion.Update(portrait,false,2980);
    assert(!motion.strike && motion.nameY<-3 && motion.hop>0);
    motion.Update(portrait,false,3400);
    assert(!motion.nameY && !motion.hop);
    std::puts("PASS: HUD strike, rescue continuity, skin changes and return");

    hud.other.data={60,0,3,1,SessionInfo::Playing};
    assert(!hud.PartnerFell());
    hud.mine.data.status=SessionInfo::Dead;
    assert(!hud.PartnerFell());
    hud.mine.data.status=SessionInfo::Playing;
    hud.other.data.status=SessionInfo::Dead;
    assert(hud.PartnerFell() && !hud.PartnerFell());
    hud.other.data={}; // stale HUD cannot count as revival
    assert(!hud.PartnerFell());
    hud.other.data={60,1,2,2,SessionInfo::Ghost};
    assert(!hud.PartnerFell());
    hud.other.data.status=SessionInfo::Playing;
    assert(!hud.PartnerFell());
    hud.reviveMs=9800;
    assert(hud.PartnerFell());
    hud.other.data.status=SessionInfo::Ghost;
    hud.reviveMs=0;
    assert(!hud.PartnerFell());
    assert(hud.Welcome(44,10000) && !hud.PartnerFell());
    std::puts("PASS: remote nickname only, one cue per fall, no stale or late join replay");

    SessionSounds cue;
    int16_t buffer[512]{};
    cue.Mix(buffer,512);
    assert(!cue.join.cursor);
    cue.join.Play();
    int peak=0;
    size_t frames=0;
    do {
        std::fill_n(buffer,512,0);
        cue.Mix(buffer,512);
        for (int i=0;i<512;i+=2) {
            assert(buffer[i]==buffer[i+1]);
            peak=std::max(peak,std::abs(int(buffer[i])));
        }
        frames+=256;
    } while(cue.join.cursor);
    assert(peak>1000 && frames>=96000 && frames<101000);
    for (int test=0;test<2;++test) {
        cue.muted=test==0;
        cue.gain=test==0 ? 1.f : 0.f;
        cue.join.Play();
        std::fill_n(buffer,512,125);
        do { cue.Mix(buffer,512); } while(cue.join.cursor);
        for (int sample:buffer) assert(sample==125);
    }
    std::puts("PASS: join PCM stereo, duration, mute and volume");
    cue.gain=1.f;
    cue.death.Play();
    cue.Mix(buffer,512);
    assert(cue.death.cursor && !cue.join.cursor);
    cue.join.Play();
    cue.Mix(buffer,512);
    assert(cue.death.cursor && cue.join.cursor);
    while (cue.death.cursor) cue.Mix(buffer,512);
    assert(cue.join.cursor);
    SessionInfo info;
    SessionInfo::State state{200,0,4,1,SessionInfo::Playing};
    assert(!info.Due(0,state,10));
    assert(info.Due(1,state,10) && !info.Due(1,state,609) && info.Due(1,state,610));
    state.status=SessionInfo::Ghost;
    assert(info.Due(1,state,611));
    assert(info.Receive(1,2,state,615) && info.remote.died==0);
    state.icon=2;
    state.status=SessionInfo::Dead;
    state.died=230;
    state.lives=3;
    assert(info.Due(1,state,616) && info.Receive(1,4,state,620));
    assert(!info.Receive(1,3,state,622) && !info.Receive(1,4,state,623));
    assert(info.Fresh(1,3019) && !info.Fresh(1,3020) && !info.Fresh(2,620));
    state.icon=4;
    assert(!info.Receive(1,5,state,650));
    state.icon=3;
    state.lives=101;
    assert(!info.Receive(1,5,state,660));
    state.lives=0;
    state.status=4;
    assert(!info.Receive(1,5,state,670));
    state.status=SessionInfo::Playing;
    assert(info.Due(2,state,680) && info.Receive(2,1,state,690) && !info.remote.lives);
    std::puts("PASS: session HUD, stale updates, skin, real death, ghost and zero lives");
}

static void TestMechaBattle()
{
    CortexBattle a,b;
    a.Bind(2,11,22,0,true,true);
    b.Bind(1,22,11,0,false,true);
    assert(a.Protocol()==a.MechaKind && !a.Hold(3595,0));
    assert(a.Receive(2,1,b.local,20) && b.Receive(1,1,a.local,20));
    assert(a.Hold(a.Rockets,30));
    assert(a.Hold(a.Rockets,70));
    assert(b.Receive(1,2,a.local,80));
    assert(!b.Hold(b.Rockets,90));
    assert(a.Receive(2,2,b.local,100));
    assert(!a.Hold(a.Rockets,100));
    assert(a.local.wave==b.local.wave);
    // Two consecutive volleys are distinct. A lost acknowledgement
    // cannot stall the fight, including a peer already in a new phase.
    assert(a.Hold(a.Rockets,110));
    assert(a.local.wave!=b.local.wave);
    assert(a.Hold(a.Rockets,459) && !a.Hold(a.Rockets,460));
    b.local.phase=2;
    assert(a.Receive(2,3,b.local,500));
    assert(!a.Hold(a.Saw,510));
    assert(!b.Hold(b.Charge,1300));
    auto s=b.local;
    s.phase=36;
    assert(!a.Receive(2,4,s,1300));
    s.phase=8;
    s.wave=3595;
    assert(!a.Receive(2,4,s,1300));
    s.wave=0;
    s.pose[0]={b.Boss,0,{1,2,3},0,0,0,1};
    assert(!a.Receive(2,4,s,1300));
    s.pose[0].kind=b.Robot;
    s.pose[1]={b.Missile,1,{2,-14,3},0,0,0,1};
    assert(a.Receive(2,4,s,1300));
    assert(!a.Receive(2,3,s,1301));
    assert(a.Bind(2,11,22,1,true,true));
    assert(!a.Receive(2,5,s,1302) && !a.local.wave && !a.waiting);
    b.Bind(1,22,11,1,false,true);
    assert(a.Receive(2,1,b.local,1400));
    assert(a.Hold(a.Jump,1400));
    for (unsigned n=2;n<=7;++n)
    {
        assert(a.Receive(2,n,b.local,900+500*n));
        assert(a.Hold(a.Jump,900+500*n));
    }
    assert(b.Receive(1,1,a.local,4410) && !b.Hold(b.Jump,4410));
    assert(a.Receive(2,8,b.local,4420) && !a.Hold(a.Jump,4420));
    assert(a.Bind(2,11,22,1,true) && a.Protocol()==a.Kind);
    std::puts("PASS: Mecha wind-ups, repeated volleys, timeout, phase, invalid object and retry");
}

static void TestMechaLife()
{
    MechaLife a,b;
    a.Bind(2,11,22,1);
    b.Bind(1,22,11,1);
    assert(!a.Damage() && !a.Pending());
    b.Hit(105,false);
    a.Hit(106,false);
    a.Receive(2,2,b.local);
    b.Receive(1,3,a.local);
    assert(a.Pending()==105 && b.Pending()==106 && a.Damage()==2 && b.Damage()==2);
    a.Hit(105,true);
    b.Hit(106,true);
    assert(!a.Pending() && !b.Pending() && !a.local.hits[0] && !b.local.hits[1]);
    auto stale=b.local;
    b.Hit(105,false);
    b.Hit(106,false);
    b.Hit(59,false);
    b.Hit(59,false);
    b.Hit(59,false);
    a.Receive(2,6,b.local);
    a.Receive(2,7,stale);
    assert(a.Damage()==7 && a.received==6);
    for (auto part:{105u,106u,59u,59u,59u})
    {
        assert(a.Pending()==part);
        a.Hit(part,true);
        a.Receive(2,6,b.local);
    }
    assert(!a.Pending());
    a.Bind(2,11,22,2);
    a.Receive(2,9,b.local);
    assert(!a.received && !a.Pending() && !a.Damage());
    b.Bind(1,22,11,2);
    b.Hit(59,false);
    a.Receive(2,1,b.local);
    assert(!a.Pending()); // cannot finish the body with live arms
    b.local.hits[0]=3;
    a.Receive(2,2,b.local);
    b.local.hits[0]=1;
    a.Receive(3,3,b.local);
    assert(a.received==1);
    std::puts("PASS: Mecha parts, no echo, delayed arms, duplicate, attempts and invalid counts");
}

static void TestCortexLife()
{
    CortexLife host,guest;
    assert(!host.Due(0));
    host.Begin(true,200,1,5,0);
    guest.Begin(false,100,5,1,0);
    assert(host.Due(0) && guest.Due(0));
    guest.LocalHit();
    host.LocalHit(); // two independent hits before either update arrives
    assert(host.Due(10) && guest.Due(10));
    assert(!guest.Due(11) && guest.Due(210)); // lost guest packet
    host.Receive(200,guest.serial,guest.Outgoing());
    assert(host.Damage()==2 && host.Due(211));
    host.Receive(200,guest.serial,{5,1,0,3,0}); // duplicate
    host.Receive(200,guest.serial-1,{5,1,0,3,0}); // late
    host.Receive(200,4,{5,1,0,0,0}); // regression
    host.Receive(200,4,{5,1,0,4,0}); // invalid
    host.Receive(200,4,{5,1,1,3,0}); // wrong role
    host.Receive(201,4,{5,1,0,3,0}); // wrong peer
    assert(host.Damage()==2);
    guest.Receive(100,host.serial,host.Outgoing());
    assert(guest.Damage()==2 && guest.Outgoing().hits==1);
    guest.LocalHit();
    assert(guest.Due(220));
    host.Receive(200,guest.serial,guest.Outgoing());
    assert(host.Damage()==3 && host.Due(221) && host.Due(421));
    guest.Receive(100,host.serial,host.Outgoing());
    assert(guest.Damage()==3 && guest.Outgoing().hits==2);
    host.LocalHit();
    assert(host.Damage()==3);
    host.Begin(true,200,2,6,0);
    host.Receive(200,7,{5,2,0,3,0});
    host.Receive(200,7,{6,1,0,3,0});
    assert(!host.Damage() && !host.received);
    host.Begin(true,200,2,6,1);
    host.Receive(200,8,{6,2,0,3,0});
    assert(!host.Damage() && !host.received);
    host.Receive(200,1,{6,2,0,1,1});
    assert(host.Damage()==1 && host.received==1);
    std::puts("PASS: Cortex life authority, concurrent hits, retries, no feedback, visits and validation");
}

static void TestBossGate()
{
    BossGate a,b;
    a.Arrive(12,0,5);
    assert(!a.waiting); // offline
    a.Leave();
    a.Arrive(12,2,10);
    assert(!a.waiting); // older build with no handshake
    a.Leave();
    a.Receive(2,1,{},20);
    b.Receive(1,1,{},20);
    a.Arrive(12,2,30);
    b.Arrive(13,1,30);
    a.Receive(2,2,b.Outgoing(),40);
    b.Receive(1,2,a.Outgoing(),40);
    assert(a.waiting && b.waiting && !a.Tick(2,true,50) && !b.Tick(1,true,50));
    b.Leave();
    b.Arrive(12,1,60);
    assert(b.waiting && !b.Tick(1,true,65)); // still needs its visit echoed
    a.Receive(2,3,b.Outgoing(),70);
    assert(a.Tick(2,true,71)==BossGate::Together);
    assert(a.Due(71) && !a.Due(80) && a.Due(571)); // first release dropped
    b.Receive(1,4,a.Outgoing(),572);
    b.Receive(1,3,{},573);
    assert(b.Tick(1,true,574)==BossGate::Together);
    a.Arrive(12,2,600);
    assert(!a.waiting); // next phase
    a.Leave();
    a.Arrive(12,2,610);
    assert(a.waiting && !a.Tick(2,true,611)); // old echo
    a.Receive(2,4,{12,0,a.visit},620);
    assert(!a.Tick(2,false,3000) && a.waiting);
    assert(a.Tick(2,false,8070)==BossGate::Offline && !a.waiting);
    a.Leave();
    a.Receive(2,5,{},9000);
    a.Arrive(12,2,9001);
    assert(a.waiting && a.Tick(3,true,9002)==BossGate::Offline);
    BossGate intro;
    intro.Arrive(12,2,10,true);
    assert(!intro.waiting); // no BSI1 from older versions
    intro.Leave();
    intro.Receive(2,1,{},20);
    intro.Arrive(12,2,26020,true); // the other game lost signal on the approach
    assert(intro.waiting && !intro.Tick(2,false,34019,true));
    assert(intro.Tick(2,false,34020,true)==BossGate::Offline);
    intro.Leave();
    intro.Arrive(12,2,35000,true);
    intro.Receive(2,2,{12,1,intro.visit},37000);
    assert(intro.Tick(2,true,37001,true)==BossGate::Together);
    std::puts("PASS: boss gate, distinct arenas, visit, loss, replay, disconnect and legacy");
}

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

    // A note and the hit share a placement. Recover both from a single
    // resend and never feed a switch back through the wave of explosions.
    receiver.Reset();
    receiver.Receive(sender.Pack(4000),4000,hide);
    CrateKey events[] = {{-195,112,238,CrystalCode}, {-195,112,238,NoteCode},
                         {78,49,334,CrystalCode}, {78,49,334,NoteCode+1},
                         {-147,-12,299,CrystalCode}, {-147,-12,299,NoteCode+2},
                         {142,262,73,NitroSwitchCode}};
    for (auto key : events)
    {
        assert(sender.Add(key,4000));
        assert(!sender.Add(key,4100));
    }
    unsigned count = 0;
    auto consume = [&](CrateKey key, uint64_t) {
        assert(count < 7 && events[count] == key);
        ++count;
    };
    receiver.Receive(sender.Pack(4400),4400,consume);
    receiver.Receive(sender.Pack(4450),4450,consume);
    assert(count == 7);
    assert(!sender.LinkedBlast(distant,4450));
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

    // The spring compresses and releases. Its idle vocalization stays local.
    assert(!history.Add(700,0x30c,1,1));
    assert(history.Add(700,0x308,-1,-1));
    assert(history.Add(740,0x27,-1,.72f));
    pose.sounds=history.Pack(750);
    queue.Receive(pose,750,60);
    queue.Receive(pose,755,60);
    queue.Tick(820,[&](SoundEvent e,float,float,float){
        if (heard==2) assert(e.id==0x308 && e.pitch==100);
        else assert(e.id==0x27 && e.pitch==72);
        ++heard;
    });
    assert(heard==4);
}

int main()
{
    TestEffects();
    TestChat();
    TestSceneVote();
    TestSceneHistory();
    TestSceneBarrier();
    TestFieldLanding();
    TestCaveTransport();
    TestSyncMode();
    TestBossRescue();
    TestBossGate();
    TestCortexLife();
    TestMechaLife();
    TestMechaBattle();
    TestSessionHud();
    TestCortexBattle();
    TestBossCircle();
    TestBossDeaths();
    TestBossFinish();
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
        Pose cortex=a;
        cortex.h.model=84;
        cortex.h.count=50;
        cortex.h.root.m[3][1]=-89.f;
        assert(host.Send(a,&cortex));
        cortex.h.root.m[3][1]=-87.f;
        assert(guest.Send(a,&cortex));
        Sleep(50);
        assert(host.Poll(5000) && guest.Poll(5000));
        assert(guest.companion.current.h.model==84 && guest.companion.current.h.count==50);
        assert(guest.companion.current.h.sequence==guest.rx.current.h.sequence);
        assert(guest.companion.current.h.root.m[3][1]==-89.f);
        assert(host.companion.current.h.root.m[3][1]==-87.f);
        assert(host.companion.current.joints[49].m[2][1]==49.f);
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
        assert(!guest.companion.current.h.count);
        std::puts("PASS: second character in both directions, separate poses and detach");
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
        host.SendBoss(5110);
        guest.SendBoss(5110);
        host.SendSkin(2,5110);
        guest.SendSkin(3,5110);
        host.vote.Begin(h.peer,24,2,8,2);
        guest.vote.Begin(g.peer,24,8,2,3);
        guest.vote.Accept();
        guest.SendVote(5110);
        host.SendVote(5110);
        host.SendHud({1000,1050,3,2,SessionInfo::Dead},5110);
        guest.SendHud({1020,0,4,3,SessionInfo::Ghost},5110);
        Sleep(30);
        assert(!guest.Poll(5150,&g) && g.lines.size() == 1 && g.lines.front().text == line->text);
        Sleep(30);
        assert(!host.Poll(5180,&h) && h.lines.size() == 2 && h.lines.back().text == "Tudo bem?");
        assert(h.lines.front().state == Chat::State::Delivered && guest.rx.seen == 5100);
        assert(guest.hud.Fresh(g.peer,5180) && guest.hud.remote.died==1050 && guest.hud.remote.lives==3);
        assert(host.hud.Fresh(h.peer,5180) && host.hud.remote.icon==3 && host.hud.remote.status==SessionInfo::Ghost);
        std::puts("PASS: signed session HUD in both directions alongside chat and skins");
        assert(host.vote.local.ack && !host.vote.local.yes && host.vote.otherIcon==3);
        assert(!guest.vote.local.ack && guest.vote.otherIcon==2);
        assert(host.PeerSkin()==3 && guest.PeerSkin()==2);
        assert(host.Send(a));
        host.SendSkin(0,5181);
        Sleep(30);
        assert(guest.Poll(5220,&g) && guest.PeerSkin()==0);
        assert(guest.circle.peer==g.peer && host.circle.peer==h.peer);
        guest.intro.Arrive(22,g.peer,5220,true);
        assert(guest.intro.waiting && !guest.boss.waiting);
        guest.SendBoss(5220);
        Sleep(30);
        host.Poll(5221,&h);
        assert(host.intro.remote.arena==22 && !host.boss.remote.arena);
        host.intro.Arrive(22,h.peer,5222,true);
        assert(host.intro.waiting);
        host.SendBoss(5222);
        Sleep(30);
        guest.Poll(5223,&g);
        assert(guest.intro.Tick(g.peer,true,5224,true)==BossGate::Together);
        guest.SendBoss(5224);
        Sleep(30);
        host.Poll(5225,&h);
        assert(host.intro.Tick(h.peer,true,5226,true)==BossGate::Together);
        assert(!guest.boss.arena && !host.boss.arena);
        std::puts("PASS: independent signed intro before the battle");
        guest.boss.Arrive(22,g.peer,5230);
        assert(guest.boss.waiting);
        guest.SendBoss(5230);
        Sleep(30);
        host.Poll(5260,&h);
        assert(host.boss.remote.arena==22);
        host.boss.Arrive(22,h.peer,5270);
        assert(host.boss.waiting);
        host.SendBoss(5270);
        Sleep(30);
        guest.Poll(5300,&g);
        assert(guest.boss.Tick(g.peer,true,5300)==BossGate::Together);
        guest.SendBoss(5300);
        Sleep(30);
        host.Poll(5330,&h);
        assert(host.boss.Tick(h.peer,true,5330)==BossGate::Together);
        assert(g.lines.size()==1 && h.lines.size()==2);
        std::puts("PASS: guest first, authenticated boss messages outside chat");
        host.deaths.Begin(h.peer,host.boss.visit,guest.boss.visit);
        guest.deaths.Begin(g.peer,guest.boss.visit,host.boss.visit);
        assert(guest.deaths.Died());
        guest.SendDeaths(5400);
        guest.SendDeaths(5500);
        Sleep(30);
        host.Poll(5510,&h);
        assert(host.deaths.Pending() && host.deaths.Died());
        host.SendDeaths(5520);
        Sleep(30);
        guest.Poll(5560,&g);
        guest.deaths.Respawn();
        assert(!guest.deaths.Pending() && guest.deaths.remote==1);
        assert(g.lines.size()==1 && h.lines.size()==2);
        std::puts("PASS: signed boss death and acknowledgement separate from chat");
        host.finish.Bind(h.peer,1,2,1);
        guest.finish.Bind(g.peer,2,1,1);
        host.SendFinish(5600);
        guest.SendFinish(5600);
        Sleep(30);
        host.Poll(5630,&h);
        guest.Poll(5630,&g);
        assert(guest.finish.Complete(3501,5640));
        guest.SendFinish(5640);
        Sleep(30);
        host.Poll(5670,&h);
        assert(host.finish.remote.won==3501 && !host.finish.waiting);
        assert(host.finish.Complete(3501,5680));
        host.SendFinish(5680);
        Sleep(30);
        guest.Poll(5710,&g);
        assert(guest.finish.Tick(true,5710)==BossFinish::Together);
        guest.SendFinish(5710);
        Sleep(30);
        host.Poll(5740,&h);
        assert(host.finish.Tick(true,5740)==BossFinish::Together);
        assert(g.lines.size()==1 && h.lines.size()==2);
        std::puts("PASS: authenticated boss victory in both directions");
        host.rescue.Bind(h.peer,1,2,0);
        guest.rescue.Bind(g.peer,2,1,0);
        guest.SendRescue(5800);
        Sleep(30);
        host.Poll(5830,&h);
        assert(host.rescue.Fall({},5830));
        host.SendRescue(5831);
        Sleep(30);
        guest.Poll(5861,&g);
        assert(guest.rescue.PartnerDown(5861));
        guest.rescue.Tick(true,5862);
        guest.SendRescue(5862);
        Sleep(30);
        host.Poll(5892,&h);
        assert(host.rescue.Tick(true,5892)==BossRescue::None);
        assert(host.rescue.Tick(true,15700)==BossRescue::None);
        host.SendRescue(15700);
        Sleep(30);
        guest.Poll(15730,&g);
        guest.rescue.Tick(true,15730);
        guest.SendRescue(15730);
        Sleep(30);
        host.Poll(15760,&h);
        assert(host.rescue.Tick(true,15829)==BossRescue::None);
        assert(host.rescue.Tick(true,15830)==BossRescue::Revived);
        assert(g.lines.size()==1 && h.lines.size()==2);
        std::puts("PASS: authenticated survival countdown");
        host.life.Begin(true,h.peer,host.boss.visit,guest.boss.visit,0);
        guest.life.Begin(false,g.peer,guest.boss.visit,host.boss.visit,0);
        guest.life.LocalHit();
        guest.SendLife(5400);
        guest.SendLife(5600);
        Sleep(30);
        host.Poll(5610,&h);
        assert(host.life.Damage()==1);
        host.life.LocalHit();
        host.SendLife(5620);
        Sleep(30);
        guest.Poll(5670,&g);
        assert(guest.life.Damage()==2 && guest.life.Outgoing().hits==1);
        assert(g.lines.size()==1 && h.lines.size()==2);
        std::puts("PASS: signed Cortex health separate from chat, guest hit then host");
        host.mecha.Bind(h.peer,5,7,1);
        guest.mecha.Bind(g.peer,7,5,1);
        guest.mecha.Hit(105,false);
        guest.SendLife(12000);
        Sleep(30);
        host.Poll(12030,&h);
        assert(host.mecha.Pending()==105 && host.life.Damage()==2);
        host.mecha.Hit(105,true);
        host.mecha.Hit(106,false);
        host.SendLife(12060);
        Sleep(30);
        guest.Poll(12090,&g);
        assert(guest.mecha.Pending()==106 && guest.mecha.Damage()==2 && guest.life.Damage()==2);
        assert(g.lines.size()==1 && h.lines.size()==2);
        std::puts("PASS: signed Mecha hits independent of Cortex and chat");
        host.battle.Bind(h.peer,5,7,1,true);
        guest.battle.Bind(g.peer,7,5,1,false);
        guest.battle.local.player={1,-16,-3};
        guest.SendBattle(16000);
        Sleep(30);
        host.Poll(16030,&h);
        assert(host.battle.remote.player.x==1 && host.battle.Fresh(16030));
        host.battle.local.pose[0]={594,0,{0,-11,-6},0,0,0,1};
        host.battle.local.rays[1]={1,{0,-11,-6},{1,-16,-3}};
        host.SendBattle(16040);
        Sleep(30);
        guest.Poll(16070,&g);
        assert(guest.battle.remote.pose[0].p.y==-11 && guest.battle.remote.rays[1].to.z==-3);
        assert(g.lines.size()==1 && h.lines.size()==2);
        std::puts("PASS: signed Cortex battle, target, transform and ray separate from pose and chat");
        // Delayed Cortex traffic from this very attempt must not bind a Mecha.
        host.SendBattle(16100);
        guest.battle.Bind(g.peer,7,5,1,false,true);
        Sleep(30);
        guest.Poll(16130,&g);
        assert(!guest.battle.received);
        host.battle.Bind(h.peer,5,7,1,true,true);
        host.battle.local.pose[0]={626,0,{0,-16,-3},0,0,0,1};
        host.battle.local.pose[1]={628,5,{2,-14,-3},0,0,0,1};
        host.SendBattle(16150);
        Sleep(30);
        guest.Poll(16180,&g);
        assert(guest.battle.remote.pose[1].number==5 && guest.battle.Fresh(16180));
        assert(guest.battle.Hold(CortexBattle::Rockets,16181));
        guest.SendBattle(16181);
        Sleep(30);
        host.Poll(16211,&h);
        assert(!host.battle.Hold(CortexBattle::Rockets,16212));
        assert(g.lines.size()==1 && h.lines.size()==2);
        std::puts("PASS: signed Mecha battle, separate Cortex channel, missile and wind-up");
        std::puts("PASS: independent skins on both sides, reset to original");

        host.sync.host=host.sync.offer=true;
        host.SendSync(18000,false,{});
        Sleep(30); guest.Poll(18030,&g);
        guest.SendSync(18031,false,{});
        Sleep(30); host.Poll(18061,&h);
        assert(host.sync.Active(18061) && guest.sync.Active(18061));
        host.sync.completed.insert(42);
        assert(guest.sync.Arrive(42,18070,true));
        guest.SendSync(18071,false,{});
        Sleep(30); host.Poll(18101,&h);
        host.SendSync(18300,false,{});
        Sleep(30); guest.Poll(18330,&g);
        assert(guest.sync.Tick(g.peer,true,18330)==BossGate::PartnerFinished);
        assert(!guest.sync.lockedEcho && g.lines.size()==1 && h.lines.size()==2);
        std::puts("PASS: authenticated scene history reply on loopback outside chat");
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
