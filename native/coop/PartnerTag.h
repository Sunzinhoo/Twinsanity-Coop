#pragma once
#include "NicknameText.h"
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

    bool Draw(NativeUi::OverlayFrame& frame, int width, int height)
    {
        using namespace NativeUi;
        if (!std::exchange(visible, false) || name.empty()) return false;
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
        SessionName(&frame, name, cx-w*.5f, cy, text, viewW);
        return true;
    }
};

inline PartnerTag partnerTag;
}
