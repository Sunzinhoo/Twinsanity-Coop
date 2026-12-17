#pragma once
#include "Chat.h"
#include "PartnerTag.h"

namespace Coop
{
inline void DrawChat(NativeUi::OverlayFrame& frame)
{
    using namespace NativeUi;
    if (!chat.playing || (!chat.editing && chat.lines.empty())) return;
    constexpr float left = 22, width = 540, bottom = 690;
    TextStyle text;
    text.size = 21;
    TextStyle label = text;
    label.font = OverlayFont::BodyBold;
    frame.NoClip();
    frame.NoTransform();
    float y = bottom;
    if (chat.editing)
    {
        BoxStyle box;
        box.radius = 8;
        box.fill = Hex(0x10152c,.94f);
        box.border = 1.5f;
        box.borderColour = Hex(0x65dff3,.9f);
        frame.Box(left,y-44,width,44,box);
        label.colour = Hex(0x8deeff);
        frame.Text(">",left+13,y-22,label);
        size_t start = 0, end = chat.draft.size();
        while (start < end)
        {
            size_t mid = (start+end)/2;
            if (OverlayTextWidth(chat.draft.substr(mid),text) > width-134) start = mid+1;
            else end = mid;
        }
        auto draft = chat.draft.substr(start);
        float x = left+36;
        if (draft.empty())
        {
            text.colour = Hex(0xb2bfd9);
            frame.Text("Digite uma mensagem...",x+4,y-22,text);
        }
        else frame.Text(draft,x,y-22,text);
        if (chat.now%1000 < 560)
        {
            BoxStyle cursor;
            cursor.fill = Hex(0x8deeff);
            frame.Box(x+OverlayTextWidth(draft,text)+1,y-33,2,22,cursor);
        }
        TextStyle hint = label;
        hint.size = 15;
        hint.colour = Hex(0xffc960);
        frame.Text("ENTER",left+width-14,y-22,hint,OverlayAlign::Right);
        hint.colour = Hex(0xe5ebff);
        hint.outline = 3;
        hint.outlineColour = Hex(0x0b0e1e,.85f);
        frame.Text("Esc  cancelar",left+5,y+12,hint);
        if (!chat.connected)
            frame.Text("Aguardando parceiro",left+width/2,y+12,hint,OverlayAlign::Centre);
        frame.Text(std::to_string(chat.draft.size())+" / "+std::to_string(Chat::Limit),
                   left+width-5,y+12,hint,OverlayAlign::Right);
        y -= 51;
    }
    // Wrap at words, including long unbroken strings. Keep the most recent
    // messages closest to the input and fade them only while playing.
    for (auto it = chat.lines.rbegin(); it != chat.lines.rend(); ++it)
    {
        auto age = chat.now-it->time;
        if (!chat.editing && age >= 9000) continue;
        float alpha = chat.editing || age < 8000 ? 1.f : (9000-age)/1000.f;
        bool partner = it->state == Chat::State::Incoming;
        bool failed = it->state == Chat::State::Failed;
        std::string name = partner ? partnerTag.name : "Voc\xea";
        if (failed) name += " (n\xe3o enviada)";
        else if (it->state == Chat::State::Local) name += " (s\xf3 aqui)";
        else if (it->state == Chat::State::Pending && age > 400) name += " (...)";
        name += ":";
        label.colour = Hex(partner ? 0x91f2ff : failed ? 0xff9988 : 0xffce71,alpha);
        text.colour = Hex(0xffffff,alpha);
        label.outline = text.outline = 3.f;
        label.outlineColour = text.outlineColour = Hex(0x121125,.94f*alpha);
        float prefix = OverlayTextWidth(name,label)+7;
        std::string rest = it->text;
        std::vector<std::string> lines;
        while (!rest.empty())
        {
            float start = lines.empty() ? prefix : 0;
            size_t low = 1, high = rest.size();
            while (low < high)
            {
                size_t mid = (low+high+1)/2;
                if (start+OverlayTextWidth(rest.substr(0,mid),text) <= width-26) low = mid;
                else high = mid-1;
            }
            auto space = rest.rfind(' ',low);
            if (low < rest.size() && space != rest.npos && space > 0) low = space;
            lines.push_back(rest.substr(0,low));
            rest.erase(0,rest.find_first_not_of(' ',low));
        }
        float height = 24.f*lines.size();
        if (y-height < (chat.editing ? 270.f : 466.f)) break;
        y -= height;
        frame.Text(name,left+5,y+12,label);
        for (size_t i=0; i<lines.size(); ++i)
            frame.Text(lines[i],left+5+(i ? 0 : prefix),y+12+i*24.f,text);
        y -= 4;
    }
}
}
