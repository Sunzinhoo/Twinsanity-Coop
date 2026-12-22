#pragma once
#include "SessionHud.h"
#include "PartnerTag.h"
#include "coop.h"
#include "game/renderer.h"
#include "fixes.h"
#include "NicknameText.h"
#include "SessionSounds.h"
#include "Chat.h"
#include <cmath>
#include "ui/overlay.h"
#include <algorithm>
#include <cstdio>

namespace Coop
{
struct SessionPortrait
{
    NativeUi::OverlayImage face;
    float width,ratio;
    static SessionPortrait For(unsigned icon)
    {
        using NativeUi::OverlayImage;
        switch (icon)
        {
        case 2: return {OverlayImage::CortexFace,61.f,182.f/257};
        case 3: return {OverlayImage::NinaFace,51.f,180.f/192};
        default: return {OverlayImage::CrashFace,56.f,155.f/175};
        }
    }
};

// Keep the lives and rescue clock steady while the name reacts to a hit.
struct PortraitMotion : RowMotion
{
    void Draw(NativeUi::OverlayFrame& f,const SessionInfo::State& s,float y,bool host,uint64_t now,bool paired)
    {
        using namespace NativeUi;
        float phase=float(now%1650)*(6.2831853f/1650.f);
        float wave=std::sin(phase);
        float sway=std::cos(phase+(host ? 0.f : 1.3f));
        float x=22.f, size=1.f, alpha=1.f;
        if (down)
        {
            x+=6.f*impact;
            size=.89f+.09f*impact;
            if (s.status==SessionInfo::Ghost)
            {
                y-=4.5f*wave;
                x+=2.2f*sway;
                alpha=.65f+.16f*wave;
            }
            else
            {
                y+=3.f+2.f*impact;
                alpha=.76f;
            }
        }
        else
        {
            x+=3.1f*sway;
            y-=5.f*wave+8.f*hop;
            size+=.052f*wave+.105f*hop;
        }
        auto portrait=SessionPortrait::For(icon);
        float w=std::min(65.f,portrait.width*size);
        float h=w*portrait.ratio;
        // Leave space for both portraits during a jump, even with Cortex.
        if (paired && h>46.f) { w*=46.f/h; h=46.f; }
        x=std::clamp(x,w*.5f-13.f,53.f-w*.5f);
        if (paired) y=host ? std::min(y,359.f-h*.5f) : std::max(y,361.f+h*.5f);
        f.Image(portrait.face,x-w/2,y-h/2,w,h,alpha);
    }
};

// The native overlay is centred in the window. The disc text is relative
// to the game picture, which can have either letterbox or pillarbox bars.
inline void DrawSkipPortraits(NativeUi::OverlayFrame& f,const SkipPrompt& votes,int width,int height)
{
    using namespace NativeUi;
    if (width<=0 || height<=0) { width=1280; height=720; }
    float aspect=g_WidescreenTv ? NativeFixes::WideTvAspect() : 4.f/3.f;
    int pw=width,ph=int(width/aspect);
    if (ph>height) { ph=height; pw=int(height*aspect); }
    float scale=std::min(width/1280.f,height/720.f);
    float unit=ph/scale;
    float right=640.f+((width-pw)/2+pw*votes.Right-width*.5f)/scale;
    float y=360.f+((height-ph)/2+ph*votes.Y-height*.5f)/scale;
    f.NoTransform();
    f.NoClip();
    for (unsigned i=0;i<votes.count;++i)
    {
        auto portrait=SessionPortrait::For(votes.icon[i]);
        bool lit=votes.accepted[i];
        float x=right-(votes.count-i-.5f)*votes.SlotHeight*unit;
        float w=portrait.width*unit*(lit ? .00106f : .00095f);
        float h=w*portrait.ratio;
        f.Image(portrait.face,x-w/2,y-h/2,w,h,lit ? 1.f : .62f);
        if (lit)
        {
            BoxStyle mark;
            mark.fill=Hex(0x58ed82);
            mark.radius=.0025f*unit;
            f.Box(x-.023f*unit,y+.030f*unit,.046f*unit,.005f*unit,mark);
        }
    }
}

inline void DrawSession(NativeUi::OverlayFrame& f,int width,int height)
{
    using namespace NativeUi;
    auto& hud=sessionHud;
    auto votes=ScenePrompt();
    if (votes.count) DrawSkipPortraits(f,votes,width,height);
    if (!hud.visible) return;
    if (hud.mine.waiting) localWaitTag.Draw(f,width,height,&partnerTag);
    if (hud.PartnerFell()) sessionSounds.death.Play();
    // Match display.cpp ViewRect in window pixels, then map to overlay units.
    f.NoTransform();
    if (width<=0 || height<=0) { width=1280; height=720; }
    float aspect=g_WidescreenTv ? NativeFixes::WideTvAspect() : 4.f/3.f;
    int picture=int(width/aspect)>height ? int(height*aspect) : width;
    float scale=std::min(width/1280.f,height/720.f);
    float edge=640.f+((width-picture)/2-width*.5f)/scale;
    // Keep the entrance slide inside the picture, including its shadow.
    f.Clip(edge+.5f/scale,0,(picture-1)/scale,720);
    constexpr float factor=.82f;
    static PortraitMotion portraits[2];
    if (!hud.paired) portraits[1]={};
    size_t longest=std::max(hud.mine.name.size(),hud.paired ? hud.other.name.size() : size_t(0));
    float extra=std::clamp((float(longest)-10.f)*10.f,0.f,60.f);
    auto row=[&](const SessionHud::Row& person,float y,bool host) {
        // Move the joining row as one piece, leaving the host anchored.
        float offset=(&person==&hud.other || hud.guest) ? hud.Slide(chat.now) : 0.f;
        f.Transform(factor,edge+13.f+offset*factor,360.f*(1.f-factor));
        const auto& s=person.data;
        bool timing=&person==&hud.other && hud.reviveMs;
        bool down=hud.Down(person);
        u32 gold=host ? 0xffcd32 : 0x75efff;
        u32 accent=down ? 0xff4542 : gold;
        auto& motion=portraits[host ? 0 : 1];
        motion.Update(s,down,chat.now);
        motion.Draw(f,s,y,host,chat.now,hud.paired);
        TextStyle title;
        title.font=OverlayFont::Session;
        title.size=22;
        title.colour=Hex(accent);
        title.outline=4.f;
        title.outlineColour=Hex(0x270d15);
        title.dropY=1.7f;
        title.dropColour=Hex(0x12091b,.8f);
        float nx=53.f+motion.nameX, ny=y-1.f+motion.nameY;
        float nameWidth=SessionName(&f,person.name,nx,ny,title,119+extra);
        if (motion.strike>0.f)
        {
            // Strike through the measured glyph runs, including accents.
            BoxStyle strike;
            strike.radius=2.f;
            strike.fill=Hex(0x350c19);
            f.Box(nx-3,ny-2,(nameWidth+6)*motion.strike,4,strike);
            strike.fill=Hex(0xff6556);
            f.Box(nx-2,ny-1,(nameWidth+4)*motion.strike,2,strike);
        }
        title.colour=Hex(0xfff6ce);
        title.size=21;
        std::string lives=s.lives==SessionInfo::Unknown ? "--" : std::to_string(s.lives);
        f.Text(lives,216+extra,y-1,title,OverlayAlign::Right);
        TextStyle info;
        info.font=OverlayFont::BodyBold;
        info.size=15;
        info.outline=3.f;
        info.outlineColour=Hex(0x170d23);
        info.colour=Hex(0xffb339);
        f.Text("x",212+extra-OverlayTextWidth(lives,title),y+1,info,OverlayAlign::Right);
        if (person.waiting && !down)
            WaitBubble(f,241.f+extra,y+10.f,chat.now,true);
        if (timing)
        {
            unsigned seconds=(hud.reviveMs+999)/1000;
            char clock[8]{};
            std::snprintf(clock,sizeof clock,"%02u:%02u",seconds/60,seconds%60);
            TextStyle timer=title;
            timer.size=21.f;
            timer.colour=Hex(0xff4542);
            // Centre on the rendered nickname and keep short names clear of the portrait.
            float center=53.f+.5f*std::max(nameWidth,OverlayTextWidth(clock,timer));
            f.Text(clock,center,y-23,timer,OverlayAlign::Centre);
        }
    };
    if (!hud.paired) row(hud.mine,360,true);
    else
    {
        row(hud.guest ? hud.other : hud.mine,333,true);
        row(hud.guest ? hud.mine : hud.other,387,false);
    }
    f.NoTransform();
    f.NoClip();
}
}
