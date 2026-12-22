#pragma once
#include "NicknameText.h"
#include "WaitBubble.h"
#include "SessionHud.h"
#include "Chat.h"
#include <algorithm>
#include <cmath>
#include <utility>

namespace Coop
{
// Game thread only. A projection is consumed once, before SubmitFrame hands
// the overlay to the presenter. There is deliberately no local player label.
struct PartnerTag
{
    std::string name;
    float x = 0, y = 0, depth = 0, aspect = 1;
    bool visible = false;

    bool Draw(NativeUi::OverlayFrame& frame, int width, int height, const PartnerTag* other=nullptr)
    {
        using namespace NativeUi;
        const bool self=other!=nullptr;
        if (!std::exchange(visible, false) || (!self && name.empty())) return false;
        if (width <= 0 || height <= 0) { width = 1280; height = 720; }
        // Match the presenter's centred picture even with black bars.
        float scale = std::min(width/ReferenceWidth, height/ReferenceHeight);
        float viewH = std::min(float(height), width/aspect) / scale;
        float viewW = viewH * aspect;
        TextStyle text;
        text.font = OverlayFont::Session;
        text.size = std::clamp(23.f-depth*.25f, 16.f, 21.f);
        text.colour = Hex(0xffcd32);
        text.outline = 4.f;
        text.outlineColour = Hex(0x270d15);
        text.dropY = 1.7f;
        text.dropColour = Hex(0x12091b, .8f);
        float w = SessionName(nullptr, name, 0, 0, text, viewW);
        if (w+28.f > viewW || viewH < 36.f) return false;
        float limit = (viewW-w)*.5f - 14.f;
        float cx = 640.f + std::clamp(x*viewW*.5f, -limit, limit);
        float cy = std::max(360.f-viewH*.5f+18.f, 360.f-y*viewH*.5f-20.f);
        frame.NoTransform();
        frame.NoClip();
        if (!self) SessionName(&frame, name, cx-w*.5f, cy, text, viewW);
        const auto& row=self ? sessionHud.mine : sessionHud.other;
        constexpr float margin=WaitBubbleWidth+6.f;
        if (row.waiting && !sessionHud.Down(row) && viewW>=2*margin)
        {
            const float room=viewW*.5f-margin;
            float tip=cy+(self ? 12.f : -17.f);
            // Both players can be standing on exactly the same spawn point.
            if (other && other->visible && std::abs(x-other->x)*viewW<440.f)
            {
                float peerY=360.f-other->y*viewH*.5f-20.f;
                if (peerY>tip-61.f && peerY<tip+16.f) tip=peerY-17.f;
            }
            float bx=cx;
            // When the name touches the top border, put the bubble beside it.
            if (tip<360.f-viewH*.5f+46.f)
            {
                tip=360.f-viewH*.5f+46.f;
                if (!self) bx+=(cx<640.f ? 1.f : -1.f)*(w*.5f+margin+6.f);
            }
            WaitBubble(frame,std::clamp(bx,640.f-room,640.f+room),tip,chat.now,false);
        }
        return true;
    }
};

inline PartnerTag partnerTag, localWaitTag;
}
