#pragma once
#include <cmath>
#include <cstdint>

namespace Coop
{
// The director waits, not the player. A ticket identifies one uninterrupted
// stay inside the ring. Leaving, dying or pausing revokes it immediately.
struct BossCircle
{
    using Id=uint32_t;
    static constexpr Id Kind=0x31524342; // BCR1
    static constexpr float Radius=2.25f;
    struct Point { float x,y,z; };
    struct State { Id arena,ticket,echo; Point center; };
    static_assert(sizeof(State)==24);
    State local{}, remote{};
    Id serial=0,peer=0,received=0,counter=0;
    uint64_t seen=0,next=0,entered=0,began=0;
    bool done=false;
    static float Distance(Point a,Point b)
    {
        float x=a.x-b.x,z=a.z-b.z;
        return x*x+z*z;
    }
    static bool Inside(Point a,Point b)
    {
        return Distance(a,b)<=Radius*Radius && std::abs(a.y-b.y)<2.5f;
    }
    bool Active() const { return local.arena && !done; }
    void Clear()
    {
        local={};
        done=false;
        next=0;
    }
    void Receive(Id sender,Id seq,State msg,uint64_t now)
    {
        auto p=msg.center;
        if (!sender || !seq || (peer==sender && int32_t(seq-received)<=0) ||
            (!msg.arena && msg.ticket) || (!msg.ticket && msg.echo) ||
            !(std::abs(p.x)<10000 && std::abs(p.y)<10000 && std::abs(p.z)<10000)) return;
        if (peer!=sender) Clear();
        if (remote.arena!=msg.arena || remote.ticket!=msg.ticket) next=0;
        peer=sender;
        received=seq;
        remote=msg;
        seen=now;
    }
    bool Due(uint64_t now)
    {
        if (now<next) return false;
        if (!++serial) ++serial;
        next=now+(Active()?60:400);
        return true;
    }
    void Arm(Id area,Point at,uint64_t now)
    {
        if (local.arena==area) return;
        Clear();
        // Prefer the first arrival's location. In a simultaneous arrival,
        // the guest adopts the host's position in Update.
        if (remote.arena==area && now-seen<800 && Distance(at,remote.center)<64 &&
            std::abs(at.y-remote.center.y)<3.f) at=remote.center;
        local={area,0,0,at};
        began=now;
    }
    enum Result { None,Together,Offline };
    Result Update(Id session,bool live,bool host,Point at,uint64_t now)
    {
        if (!Active()) return None;
        if (session!=peer || (now-seen>=8000 && now-began>=8000))
        {
            done=true;
            local.ticket=local.echo=0;
            next=0;
            return Offline;
        }
        bool fresh=remote.arena==local.arena && now-seen<400;
        if (!host && fresh && (Distance(local.center,remote.center)>.0001f ||
                               std::abs(local.center.y-remote.center.y)>.01f))
        {
            local.center=remote.center;
            local.ticket=local.echo=0;
            next=0;
        }
        if (!live || !Inside(at,local.center))
        {
            if (local.ticket) next=0;
            local.ticket=local.echo=0;
            return None;
        }
        if (!local.ticket)
        {
            if (!++counter) ++counter;
            local.ticket=counter;
            entered=now;
            next=0;
        }
        // Allow both players to run through the edge without firing a scene.
        bool same=fresh && Distance(local.center,remote.center)<.0001f &&
                  std::abs(local.center.y-remote.center.y)<.01f;
        Id echo=same && now-entered>=240 ? remote.ticket : 0;
        if (local.echo!=echo) next=0;
        local.echo=echo;
        if (!echo || remote.echo!=local.ticket) return None;
        done=true;
        next=0;
        return Together;
    }
};
}
