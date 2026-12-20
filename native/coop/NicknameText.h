#pragma once
#include "ui/overlay.h"
#include <algorithm>
#include <string>

namespace Coop
{
// The supplied N-Tranced S shares the session face's cap height and baseline.
inline float SessionName(NativeUi::OverlayFrame* f,const std::string& name,float x,float y,
                        NativeUi::TextStyle style,float limit)
{
    using namespace NativeUi;
    auto draw=[&](bool paint) {
        float width=0;
        for (size_t i=0;i<name.size();)
        {
            auto fontFor=[](unsigned char c) {
                if (c=='S' || c=='s') return OverlayFont::SessionS;
                return c>=128 || c=='_' ? OverlayFont::BodyBold : OverlayFont::Session;
            };
            auto face=style;
            face.font=fontFor(name[i]);
            size_t j=i+1;
            while (j<name.size() && fontFor(name[j])==face.font) ++j;
            auto text=name.substr(i,j-i);
            if (face.font==OverlayFont::SessionS) std::replace(text.begin(),text.end(),'s','S');
            else if (face.font==OverlayFont::BodyBold) face.size*=1.06f;
            if (paint) f->Text(text,x+width,y,face);
            width+=OverlayTextWidth(text,face);
            i=j;
        }
        return width;
    };
    float w=draw(false);
    if (!f) return w; // Measure only, before centring the partner tag.
    if (w>limit) style.size*=limit/w;
    return draw(true);
}
}
