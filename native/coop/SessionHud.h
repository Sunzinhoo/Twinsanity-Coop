#pragma once
#include <cstdint>
#include <algorithm>
#include <cmath>
#include <string>

namespace Coop
{
// Only the sender's own display data travels over the network. Names
// already arrive from the launcher during the room handshake.
struct SessionInfo
{
    using Id=uint32_t;
    static constexpr Id Kind=0x31445548; // HUD1
    enum : Id { Playing, Dead, Ghost, Unknown=100 };
    struct State
    {
        Id joined=0, died=0, lives=Unknown, icon=1, status=Playing;
        bool operator==(const State&) const = default;
    };
    static_assert(sizeof(State)==20);
    State remote{},sent{};
    Id peer=0,received=0,target=0,serial=0;
    uint64_t seen=0,next=0;
    bool Due(Id session,const State& value,uint64_t now)
    {
        if (!session || !value.joined || (session==target && value==sent && now<next)) return false;
        sent=value;
        target=session;
        next=now+600;
        if (!++serial) ++serial;
        return true;
    }
    bool Receive(Id session,Id seq,State data,uint64_t now)
    {
        if (!session || !seq || (session==peer && int32_t(seq-received)<=0) ||
            !data.joined || data.lives>Unknown || data.icon<1 || data.icon>3 || data.status>Ghost) return false;
        remote=data;
        peer=session;
        received=seq;
        seen=now;
        return true;
    }
    bool Fresh(Id session,uint64_t now) const
    {
        return session && peer==session && received && now-seen<2400;
    }
};

struct SessionHud
{
    struct Row
    {
        std::string name;
        SessionInfo::State data;
        bool waiting=false; // derived locally from SNC2, never part of HUD1
    } mine,other;
    bool visible=false,paired=false,guest=false;
    // From the existing RSV2 countdown. Only the standing partner sees it.
    uint32_t reviveMs=0;
    uint32_t announced=0;
    uint64_t entrance=0;

    bool partnerKnown=false,partnerDown=false;
    bool Down(const Row& row) const
    {
        return (&row==&other && reviveMs) || row.data.status==SessionInfo::Dead ||
               row.data.status==SessionInfo::Ghost;
    }
    // Observe only the remote nickname when the list is drawn. Seed the
    // initial state silently, and don't rearm on missing HUD packets.
    bool PartnerFell()
    {
        if (!visible || !paired || !announced || (!other.data.joined && !reviveMs)) return false;
        bool down=Down(other);
        bool notify=partnerKnown && down && !partnerDown;
        partnerDown=down;
        partnerKnown=true;
        return notify;
    }

    // Only a new authenticated pose session can trigger another chime.
    // Keep the ID through loading screens, lost packets and respawns.
    bool Welcome(uint32_t session,uint64_t now)
    {
        if (!visible || !paired || !session || session==announced) return false;
        announced=session;
        partnerKnown=partnerDown=false;
        entrance=now;
        return true;
    }
    float Slide(uint64_t now) const
    {
        if (!announced || now<entrance || now-entrance>=540) return 0.f;
        float tail=1.f-float(now-entrance)/540.f;
        return 292.f*tail*tail*(1.3f-2.3f*tail);
    }
};
inline SessionHud sessionHud;

// One local timeline per row. A death followed by rescue is a single
// knockdown, even when the rescue countdown arrives before the HUD packet.
struct RowMotion
{
    uint32_t icon=0,joined=0;
    uint64_t portraitAt=0,changeAt=0;
    bool down=false,returned=false;
    float nameX=0,nameY=0,strike=0,hop=0,impact=0;
    void Update(const SessionInfo::State& s,bool fallen,uint64_t now)
    {
        bool changed=!icon || joined!=s.joined;
        if (changed || down!=fallen)
        {
            returned=!changed && down && !fallen;
            down=fallen;
            changeAt=now;
        }
        if (changed || icon!=s.icon || (returned && changeAt==now)) portraitAt=now;
        icon=s.icon;
        joined=s.joined;
        float age=float(now-changeAt);
        float t=std::min(1.f,float(now-portraitAt)/540.f);
        hop=4.f*t*(1.f-t);
        nameX=nameY=strike=impact=0;
        if (down)
        {
            float tail=std::max(0.f,1.f-age/480.f);
            impact=std::sin(age*.051f)*tail*tail;
            nameX=5.f*impact;
            nameY=3.f*std::sin(age*.032f)*tail;
            float sweep=std::clamp((age-75.f)/340.f,0.f,1.f);
            strike=sweep*sweep*(3.f-2.f*sweep);
        }
        else if (returned && age<360.f)
            nameY=-4.f*std::sin(age*(3.14159265f/360.f));
    }
};
}
