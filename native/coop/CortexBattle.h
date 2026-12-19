#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

struct InstanceContext;
class SpawnResidentAgentCommand;
namespace Coop
{
// All native objects and command references stay on the local game thread.
bool CortexBattleActive();
bool TestRobotImpact(InstanceContext*,unsigned);
bool HoldCortexLaser(InstanceContext*, SpawnResidentAgentCommand*);
void CortexSpawn(InstanceContext*,InstanceContext*,unsigned);
void MechaFocus(InstanceContext*,InstanceContext*,float&,float&);
void CortexAim(InstanceContext*,InstanceContext*,float&,float&);
void CortexSpread(InstanceContext*,float&,float&,float&);

struct CortexBattle
{
    using Id=uint32_t;
    static constexpr Id Kind=0x31414243; // CBA1
    static constexpr Id MechaKind=0x3141424d; // MBA1, separate sequence in the same arena
    static constexpr Id Robot=626, Missile=628;
    static constexpr Id Jump=3809, Rockets=3781, Saw=3783, Charge=3925;
    static constexpr Id Boss=594, Board=595, Bomb=598, Mover=599, Shot=600, Laser=622, Sight=623;
    static constexpr Id Actors=14, History=6;
    struct Point
    {
        float x,y,z;
        bool Valid() const { return std::abs(x)<128 && std::abs(y)<128 && std::abs(z)<128; }
    };
    struct Pose
    {
        Id kind,number;
        Point p;
        float x,y,z,w;
        bool Valid(bool machine=false) const
        {
            if (!kind) return true;
            float n=x*x+y*y+z*z+w*w;
            return (machine ? (kind==Robot || kind==Missile || kind==Shot) :
                              (kind==Boss || kind==Board || kind==Mover || kind==Sight || kind==Bomb || kind==Shot)) &&
                   p.Valid() && n>.90f && n<1.10f;
        }
    };
    struct Ray { Id number; Point from,to; };
    struct State
    {
        Id visit,target,attempt,host,phase,aim,active,wave;
        Point player;
        Pose pose[Actors];
        Ray rays[History];
    };
    struct Datagram
    {
        unsigned char mac[32];
        struct { Id kind,sender,recipient,seq; } h;
        State state;
    };
    static_assert(sizeof(Datagram)==764);
    Id peer=0,serial=0,received=0;
    uint64_t seen=0,next=0;
    State local{},remote{};
    bool machine=false,waiting=false;
    uint64_t deadline=0;
    Id Protocol() const { return machine ? MechaKind : Kind; }
    static bool Action(Id id) { return id==Jump || id==Rockets || id==Saw || id==Charge; }
    // The local script chooses the next move from the parts still intact.
    // Align the first frame of the two native moves, even on consecutive
    // volleys. A peer can delay one wind-up briefly but cannot start a script.
    bool Hold(Id action,uint64_t now)
    {
        if (!machine || !Action(action)) return false;
        if (!waiting || (local.wave&0xffff)!=action)
        {
            local.wave=((local.wave+0x10000u)&0xffff0000u)|action;
            next=0;
            // The two native death animations can finish seconds apart.
            // Only the first jump waits that long, and only with fresh traffic.
            deadline=now+((action==Jump && (local.wave>>16)==1) ? 6000 : 350);
        }
        waiting=Fresh(now) && now<deadline && remote.phase==local.phase && remote.wave!=local.wave;
        return waiting;
    }
    bool Bind(Id session,Id here,Id there,Id losses,bool owner,bool mecha=false)
    {
        if (peer==session && local.visit==here && local.target==there && local.attempt==losses &&
            local.host==Id(owner) && machine==mecha) return false;
        *this={};
        if (session && here && there)
        {
            peer=session;
            machine=mecha;
            local.visit=here;
            local.target=there;
            local.attempt=losses;
            local.host=owner;
        }
        return true;
    }
    bool Fresh(uint64_t now) const { return peer && received && now-seen<600; }
    bool Receive(Id sender,Id seq,const State& s,uint64_t now)
    {
        if (!peer || peer!=sender || !seq || (received && int32_t(seq-received)<=0) ||
            s.host!=1-local.host || s.visit!=local.target || s.target!=local.visit || s.attempt!=local.attempt ||
            (machine ? (s.phase>35 || (s.wave && !Action(s.wave&0xffff))) : s.phase>3) || s.aim>1 || s.active>1 || !s.player.Valid()) return false;
        for (const auto& p:s.pose) if (!p.Valid(machine)) return false;
        for (const auto& r:s.rays) if (r.number && (machine || !r.from.Valid() || !r.to.Valid())) return false;
        remote=s;
        seen=now;
        received=seq;
        return true;
    }
    bool Due(uint64_t now)
    {
        if (!peer || now<next) return false;
        next=now+25;
        if (!++serial) ++serial;
        return true;
    }
    // One target at a time. A ghost cannot be selected, even mid-volley.
    void Choose(bool localUp,bool remoteUp,uint64_t now,uint64_t& change)
    {
        if (!localUp || !remoteUp || now>=change)
        {
            Id choice=!localUp && remoteUp ? 1 : !remoteUp ? 0 : 1-local.aim;
            if (choice!=local.aim || !change) change=now+4700;
            local.aim=choice;
        }
    }
};
}
