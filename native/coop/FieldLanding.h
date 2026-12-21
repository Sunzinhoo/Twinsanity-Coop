#pragma once
#include "BossRescue.h"

namespace Coop
{
// Local to one player, partner session and visit. Samples are hints only.
// The caller must test the current terrain again before placing either actor.
struct FieldLanding
{
    using Point=BossRescue::Point;
    struct Sample { Point spot; uint64_t at; };
    static constexpr unsigned Count=24;
    Sample trail[Count]{};
    unsigned next=0;
    uint32_t peer=0;
    uint64_t groundedSince=0,fall=0;
    Sample partner{};
    uint64_t stableSince=0;
    uint64_t placed=0,landed=0;
    float height=0;

    void Observe(bool supported,Point p,uint64_t now)
    {
        if (!supported || !BossRescue::Valid(p)) { groundedSince=0; return; }
        if (!groundedSince) groundedSince=now;
        auto& last=trail[(next+Count-1)%Count];
        if (now-groundedSince<150 || (last.at && now-last.at<200)) return;
        if (last.at && std::abs(p.x-last.spot.x)<.15f && std::abs(p.z-last.spot.z)<.15f &&
            std::abs(p.y-last.spot.y)<.15f) last.at=now;
        else { trail[next]={p,now}; next=(next+1)%Count; }
    }

    // Two or more distinct grounded packets, no teleport or fast vertical motion.
    bool Stable(bool ok,Point p,uint64_t at)
    {
        if (!ok || !BossRescue::Valid(p)) { partner={}; stableSince=0; return false; }
        if (!partner.at || at-partner.at>400 || std::abs(p.y-partner.spot.y)>.4f ||
            std::abs(p.x-partner.spot.x)>1.5f || std::abs(p.z-partner.spot.z)>1.5f) stableSince=at;
        partner={p,at};
        return at-stableSince>=150;
    }

    template<class Try> bool RestorePrevious(Try trySpot) const
    {
        for (unsigned i=0;i<Count;++i)
        {
            auto& s=trail[(next+Count-1-i)%Count];
            if (s.at && fall>=s.at && fall-s.at<=15000 && trySpot(s.spot)) return true;
        }
        return false;
    }
};
}
