#pragma once
#include "AdminMenu.h"
#include "ui/overlay.h"

namespace Coop
{
inline void DrawAdmin(NativeUi::OverlayFrame& frame, uint64_t now)
{
    using namespace NativeUi;
    if (!admin.allowed || (!admin.Open() && (admin.notice.empty() || now >= admin.until))) return;
    frame.NoClip();
    frame.NoTransform();
    constexpr float x = 16, y = 16, width = 276;
    auto box = [&](float l,float top,float w,float h,u32 color,float radius,bool outer=false) {
        BoxStyle b;
        b.fill = Hex(color,outer ? .95f : 1.f);
        b.radius = radius;
        if (outer) { b.border = 1.3f; b.borderColour = Hex(0x61799f,.85f); }
        frame.Box(l,top,w,h,b);
    };
    auto text = [&](const std::string& s,float l,float cy,float size,u32 color,float limit=246) {
        TextStyle t;
        t.font = OverlayFont::Body;
        t.size = size;
        t.colour = Hex(color);
        float w = OverlayTextWidth(s,t);
        if (w > limit) t.size *= limit/w;
        frame.Text(s,l,cy,t);
    };
    constexpr u32 gold=0xffbd54, cyan=0x87efff, white=0xf5f7ff, dim=0xb8c3dd, navy=0x11162d;
    if (!admin.Open())
    {
        box(x,y,width,39,navy,10,true);
        text(admin.notice,x+14,y+19,17,cyan);
        return;
    }
    bool home = admin.page == AdminMenu::Page::Home;
    bool levels = admin.page == AdminMenu::Page::Levels;
    float height = levels ? 256 : home ? 163 : 176;
    box(x,y,width,height,navy,14,true);
    text(home ? "Teleporte" : levels ? "Fases" : "Trocar de fase?",x+15,y+23,23,white,192);
    box(x+205,y+11,57,23,0x233e52,7);
    text("HOST",x+214,y+22,15,cyan,41);
    auto row = [&](int i,bool active,const std::string& title,bool muted=false) {
        float top = y+47+i*35;
        box(x+10,top,width-20,31,active ? gold : 0x202741,7);
        text(title,x+21,top+15,18,active ? navy : muted ? dim : white,226);
    };
    if (home)
    {
        row(0,!admin.row,admin.available ? "Ir at\xe9 "+admin.peerName : "Parceiro indispon\xedvel",!admin.available);
        row(1,admin.row,"Escolher fase");
        text("Setas   /   Enter selecionar   /   F2 fechar",x+15,y+137,15,dim);
    }
    else if (levels)
    {
        int first = std::clamp(admin.level-2,0,AdminMenu::Count-5);
        for (int i=0; i<5; ++i)
        {
            int index = first+i;
            row(i,index==admin.level,std::to_string(index+1)+"   "+LevelNames[index]);
        }
        text("Enter abrir   /   Esc voltar",x+15,y+234,16,dim,177);
        text(std::to_string(admin.level+1)+"/"+std::to_string(AdminMenu::Count),x+217,y+234,16,cyan,47);
    }
    else
    {
        row(0,true,admin.row ? std::string(LevelNames[admin.level]) : "Ir at\xe9 "+admin.peerName);
        text("Progresso n\xe3o salvo ser\xe1 perdido.",x+15,y+96,16,white);
        text("A fase usa um save separado.",x+15,y+117,16,dim);
        text("Enter confirmar    /    Esc voltar",x+15,y+151,16,cyan);
    }
}
}
