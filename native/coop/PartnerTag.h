#pragma once
#include "ui/overlay.h"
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
        text.font = OverlayFont::BodyBold;
        text.size = std::clamp(23.f-depth*.25f, 16.f, 21.f);
        text.colour = Hex(0x91f2ff);
        float w = OverlayTextWidth(name, text) + 20.f;
        if (w+8.f > viewW || viewH < 36.f) return false;
        float limit = (viewW-w)*.5f - 4.f;
        float cx = 640.f + std::clamp(x*viewW*.5f, -limit, limit);
        float cy = std::max(360.f-viewH*.5f+18.f, 360.f-y*viewH*.5f-20.f);
        BoxStyle box;
        box.fill = Hex(0x11152b, .86f);
        box.radius = 10.f;
        box.border = 1.3f;
        box.borderColour = Hex(0x66deff, .75f);
        box.lip = 2.f;
        box.lipColour = Hex(0x080b18, .55f);
        frame.NoTransform();
        frame.NoClip();
        frame.Box(cx-w*.5f, cy-13.f, w, 26.f, box);
        frame.Text(name, cx, cy, text, OverlayAlign::Centre);
        return true;
    }
};

inline PartnerTag partnerTag;
}
