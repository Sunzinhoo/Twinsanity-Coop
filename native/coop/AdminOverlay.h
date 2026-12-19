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
    constexpr float x = AdminMenu::X, y = AdminMenu::Y, width = AdminMenu::Width;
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
    bool skins = admin.page == AdminMenu::Page::Skins;
    float height = admin.Footer()+41;
    box(x,y,width,height,navy,14,true);
    text(home ? "Menu da sala" : levels ? "Fases" : skins ? "Escolher skin" : "Trocar de fase?",x+15,y+23,22,white,182);
    box(x+205,y+11,57,23,0x233e52,7);
    text(admin.host ? "HOST" : "P2",x+(admin.host ? 214 : 223),y+22,15,cyan,41);
    auto row = [&](int i,bool active,const std::string& title,bool muted=false) {
        float top = y+AdminMenu::RowsY+i*AdminMenu::Pitch;
        box(x+10,top,width-20,AdminMenu::RowH,active ? gold : 0x202741,7);
        text(title,x+21,top+15,18,active ? navy : muted ? dim : white,skins ? 164 : 226);
        if (skins && i==admin.skin) text("Em uso",x+200,top+15,14,active ? navy : cyan,56);
    };
    if (home)
    {
        row(0,!admin.row,admin.available ? "Ir at\xe9 "+admin.peerName : "Parceiro indispon\xedvel",!admin.available);
        row(1,admin.row==1,"Escolher fase");
        row(2,admin.row==2,"Escolher skin");
        if (admin.host) row(3,admin.row==3,admin.flying ? "Noclip: ligado" : "Noclip: desligado");
    }
    else if (skins)
    {
        for (int i=0;i<admin.Rows();++i) row(i,i==admin.skinRow,SkinNames[i]);
    }
    else if (levels)
    {
        for (int i=0; i<admin.Rows(); ++i)
        {
            int index = admin.first+i;
            row(i,index==admin.level,std::to_string(index+1)+"   "+LevelNames[index]);
        }
    }
    else
    {
        row(0,true,admin.row ? std::string(LevelNames[admin.level]) : "Ir at\xe9 "+admin.peerName);
        text("Progresso n\xe3o salvo ser\xe1 perdido.",x+15,y+96,16,white);
        text("A fase usa um save separado.",x+15,y+117,16,dim);
    }
    float footer=y+admin.Footer();
    auto button=[&](int id,float start,float w,const char* label) {
        box(x+start,footer,w,30,admin.hover==id ? 0x36576b : 0x23334b,7);
        text(label,x+start+(w<40 ? 12 : 14),footer+15,16,cyan,w-18);
    };
    button(10,10,87,home || !admin.host ? "Fechar" : "Voltar");
    if (levels)
    {
        text(std::to_string(admin.level+1)+" / "+std::to_string(AdminMenu::Count),x+118,footer+15,15,dim,68);
        button(12,194,34,"<");
        button(13,232,34,">");
    }
    else if (!home && !skins) button(11,131,135,"Confirmar");
    else text("Clique ou Enter",x+135,footer+15,15,dim,125);
}
}
