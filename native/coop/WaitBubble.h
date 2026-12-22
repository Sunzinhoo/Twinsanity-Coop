#pragma once
#include "ui/overlay.h"
#include <cmath>
#include <cstdint>

namespace Coop
{
// Pixel steps, including the tail. Both sizes share the same animation clock.
// (cx,tip) is the anchor below the balloon, in the current overlay transform.
inline void WaitBubble(NativeUi::OverlayFrame& frame,float cx,float tip,uint64_t now,bool mini)
{
    using namespace NativeUi;
    const float p=mini ? 1.6f : 2.f;
    const int w=mini ? 19 : 90;
    const int h=mini ? 12 : 15;
    const int tail=mini ? 3 : 4;
    const int step=int((now/150)%8);
    const float x=std::round(cx-w*p/2);
    const float y=std::round(tip-(h+tail)*p)-(mini ? 0.f : p*(2-std::abs(4-step)));
    constexpr unsigned ink=0x290f22, paper=0xfff9de, shade=0xffc052;
    auto rect=[&](int left,int top,int width,int height,unsigned colour) {
        BoxStyle box;
        box.fill=Hex(colour);
        frame.Box(x+left*p,y+top*p,width*p,height*p,box);
    };
    auto body=[&](int inset,int bottom,unsigned colour) {
        rect(inset+3,inset,w-2*inset-6,bottom-inset,colour);
        rect(inset+1,inset+1,w-2*inset-2,bottom-inset-2,colour);
        rect(inset,inset+3,w-2*inset,bottom-inset-6,colour);
    };
    body(0,h,ink);
    body(1,h-1,shade);
    body(1,h-2,paper);
    for (int i=0;i<tail;++i)
    {
        rect(w/2-tail+i,h+i,2*(tail-i),1,ink);
        rect(w/2-tail+i+1,h-1+i,2*(tail-i)-1,1,shade);
    }
    rect(w/2-tail+1,h-2,2*tail-2,1,paper);
    if (!mini)
    {
        TextStyle text;
        text.font=OverlayFont::Session;
        text.size=15.f;
        text.colour=Hex(ink);
        frame.Text("AGUARDANDO",x+38*p,y+6.5f*p,text,OverlayAlign::Centre);
    }
    const int beat=int(now/210%5);
    for (int i=0;i<3;++i)
    {
        const bool bright=i<=beat && beat<4;
        rect(w-15+i*4,h-6-(beat==i ? 1 : 0),3,3,bright ? ink : 0xc49873);
    }
}
}
