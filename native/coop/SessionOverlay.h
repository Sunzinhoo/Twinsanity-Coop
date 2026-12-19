#pragma once
#include "SessionHud.h"
#include "Chat.h"
#include <cmath>
#include "ui/overlay.h"
#include <algorithm>
#include <cstdio>

namespace Coop
{
// NTranced closes both openings of S at HUD size. Use the port's display
// face just for S, and the bold face for missing accents and underscores.
inline float SessionName(NativeUi::OverlayFrame& f,const std::string& name,float x,float y,
                        NativeUi::TextStyle style,float limit)
{
    using namespace NativeUi;
    auto draw=[&](bool paint) {
        float width=0;
        for (size_t i=0;i<name.size();)
        {
            auto fontFor=[](unsigned char c) {
                if (c=='S' || c=='s') return OverlayFont::Display;
                return c>=128 || c=='_' ? OverlayFont::BodyBold : OverlayFont::Session;
            };
            auto face=style;
            face.font=fontFor(name[i]);
            size_t j=i+1;
            while (j<name.size() && fontFor(name[j])==face.font) ++j;
            auto text=name.substr(i,j-i);
            float dy=0;
            if (face.font==OverlayFont::Display)
            {
                // Match the cap height and baseline of the surrounding letters.
                dy=.24f*style.size;
                face.size*=1.32f;
                std::replace(text.begin(),text.end(),'s','S');
            }
            else if (face.font==OverlayFont::BodyBold) face.size*=1.06f;
            if (paint) f.Text(text,x+width,y+dy,face);
            width+=OverlayTextWidth(text,face);
            i=j;
        }
        return width;
    };
    float w=draw(false);
    if (w>limit) style.size*=limit/w;
    return draw(true);
}

// Animate just the portrait. Keep text and counters on fixed baselines.
struct PortraitMotion
{
    uint32_t icon=0, status=0, joined=0;
    uint64_t since=0;

    void Draw(NativeUi::OverlayFrame& f,const SessionInfo::State& s,float y,bool host,uint64_t now)
    {
        using namespace NativeUi;
        if (icon!=s.icon || status!=s.status || joined!=s.joined)
        {
            icon=s.icon;
            status=s.status;
            joined=s.joined;
            since=now;
        }
        bool dead=status==SessionInfo::Dead, ghost=status==SessionInfo::Ghost;
        float phase=float(now%2400)*(6.2831853f/2400.f)+(host ? 0.f : 2.1f);
        float wave=std::sin(phase);
        float t=std::min(1.f,float(now-since)/440.f);
        float lift=4.f*t*(1.f-t);
        float x=24.f, size=1.f, alpha=1.f;
        if (dead)
        {
            x+=std::sin(t*18.85f)*3.f*(1.f-t);
            y+=3.f*t;
            size-=.10f*t;
            alpha-=.26f*t;
        }
        else if (ghost)
        {
            y-=2.f+3.f*wave;
            alpha=.62f+.18f*wave;
        }
        else
        {
            y-=1.6f*wave+4.f*lift;
            size+=.023f*wave+.08f*lift;
        }
        auto face=icon==2 ? OverlayImage::CortexFace : icon==3 ? OverlayImage::NinaFace : OverlayImage::CrashFace;
        float w=(icon==2 ? 67.f : icon==3 ? 51.f : 56.f)*size;
        float h=w*(icon==2 ? 182.f/257 : icon==3 ? 180.f/192 : 155.f/175);
        f.Image(face,x-w/2,y-h/2,w,h,alpha);
    }
};

inline void DrawSession(NativeUi::OverlayFrame& f,int width,int height)
{
    using namespace NativeUi;
    auto& hud=sessionHud;
    if (!hud.visible) return;
    f.NoClip();
    float scale=width>0 && height>0 ? std::min(width/1280.f,height/720.f) : 1.f;
    float edge=width>0 ? 640.f-width/(2*scale) : 0.f;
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
        bool down=timing || s.status==SessionInfo::Ghost || s.status==SessionInfo::Dead;
        u32 gold=host ? 0xffcd32 : 0x75efff;
        u32 accent=down ? 0xff4542 : gold;
        portraits[host ? 0 : 1].Draw(f,s,y,host,chat.now);
        TextStyle title;
        title.font=OverlayFont::Session;
        title.size=22;
        title.colour=Hex(accent);
        title.outline=4.f;
        title.outlineColour=Hex(0x270d15);
        title.dropY=1.7f;
        title.dropColour=Hex(0x12091b,.8f);
        float nameWidth=SessionName(f,person.name,53,y-1,title,119+extra);
        if (down)
        {
            // Strike through the measured glyph runs, including accents.
            BoxStyle strike;
            strike.radius=2.f;
            strike.fill=Hex(0x350c19);
            f.Box(50,y-3,nameWidth+6,4,strike);
            strike.fill=Hex(0xff6556);
            f.Box(51,y-2,nameWidth+4,2,strike);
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
}
}
