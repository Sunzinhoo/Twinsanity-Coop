#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdint>
#include <cmath>
#include <string>

namespace NativeUi
{
bool StartHostLevel(unsigned level);
}

namespace Coop
{
inline constexpr const char* SkinNames[] = {"Original da fase","Crash","Dr. Cortex","Nina"};
inline constexpr const char* LevelNames[] = {
    "N. Sanity Island", "Jungle Bungle", "Cavern Catastrophe", "Totem Hokum",
    "Iceberg Lab", "Ice Climb", "Slip Slide Icecapades", "High Seas Hi-Jinks",
    "Academy of Evil", "Boiler Room Doom", "Classroom Chaos", "Rooftop Rampage",
    "Twinsanity Island", "Rockslide Rumble", "Bandicoot Pursuit", "Ant Agony"
};
struct AdminMenu
{
    static constexpr int Count = sizeof(LevelNames)/sizeof(*LevelNames);
    enum class Page { Closed, Home, Levels, Confirm, Skins };
    enum class Action { None, Player, Level, Skin, Flight };
    bool host = false;
    bool flying = false;
    float right = 0, forward = 0, rise = 0;
    float yaw=0, pitch=0, turn=0, tilt=0;
    void Aim(float horizontal,float vertical)
    {
        if (!host || !flying || !allowed || Open()) return;
        yaw = std::remainder(yaw+horizontal,6.28318531f);
        pitch = std::clamp(pitch+vertical,-1.53589f,1.53589f);
    }
    void SetFlight(bool on)
    {
        flying = host && on;
        right = forward = rise = turn = tilt = yaw = pitch = 0;
    }
    int skin=0, skinRow=0, first=0;
    bool allowed = false, available = false;
    int row = 0, level = 0, peerLevel = -1;
    Page page = Page::Closed;
    Action action = Action::None;
    uint32_t peerSession = 0, peerArea = 0;
    std::string peerName, notice;
    uint64_t until = 0;
    static constexpr float X=16, Y=16, Width=276, RowsY=47, Pitch=35, RowH=31;
    static constexpr int Visible=5;
    int hover=-1;
    unsigned held=0;
    int Rows() const { return page==Page::Levels ? Visible : page==Page::Skins ? 4 : page==Page::Home ? 4 : 1; }
    float Footer() const { return page==Page::Confirm ? 139.f : RowsY+Pitch*Rows()+3; }
    void Back()
    {
        hover=-1;
        if (page==Page::Confirm) page=row ? Page::Levels : Page::Home;
        else if (page!=Page::Home && host) page=Page::Home;
        else Close();
    }
    void Choose()
    {
        hover=-1;
        if (page==Page::Skins) { action=Action::Skin; return; }
        if (!host) return;
        if (page==Page::Home && row==3) action=Action::Flight;
        else if (page==Page::Home && row==2) { skinRow=skin; page=Page::Skins; }
        else if (page==Page::Home && row==1) page=Page::Levels;
        else if (page==Page::Levels || (page==Page::Home && available && peerLevel>=0)) page=Page::Confirm;
        else if (row==1 || available) action=row ? Action::Level : Action::Player;
    }
    // Input and drawing share reference coordinates, including the scroll offset.
    void Point(float x,float y,bool click)
    {
        if (!Open() || action!=Action::None) return;
        x-=X; y-=Y;
        hover=-1;
        if (x<10 || x>=Width-10) return;
        if (y>=Footer() && y<Footer()+30)
        {
            if (x<97) { hover=10; if (click) Back(); }
            else if (page==Page::Confirm && x>=131) { hover=11; if (click) Choose(); }
            else if (page==Page::Levels && x>=194)
            {
                hover=x<230 ? 12 : 13;
                if (click) Scroll(hover==12 ? -Visible : Visible);
            }
            return;
        }
        if (page==Page::Confirm) return;
        for (int i=0;i<Rows();++i)
        {
            float top=RowsY+i*Pitch;
            if (y<top || y>=top+RowH) continue;
            if (page==Page::Home && !i && !available) return;
            if (page==Page::Levels) level=first+i;
            else if (page==Page::Skins) skinRow=i;
            else row=i;
            hover=i;
            if (click) Choose();
            return;
        }
    }
    void Scroll(int delta)
    {
        if (page==Page::Levels)
        {
            first=std::clamp(first+delta,0,Count-Visible);
            level=std::clamp(level,first,first+Visible-1);
        }
        else if (page==Page::Skins) skinRow=(skinRow+4+delta)%4;
        else if (page==Page::Home) row=(row+Rows()+delta)%Rows();
    }

    bool Open() const { return page != Page::Closed; }
    void Close() { page = Page::Closed; action = Action::None; hover=-1; }
    void Notify(std::string message, uint64_t now)
    {
        Close();
        notice = std::move(message);
        until = now+3000;
    }
    bool Key(SDL_Scancode key, bool repeat)
    {
        if (!allowed) return false;
        if (key == SDL_SCANCODE_F2)
        {
            if (!repeat)
            {
                if (Open()) Close();
                else { row = available ? 0 : 1; skinRow=skin; page = host ? Page::Home : Page::Skins; notice.clear(); }
            }
            return true;
        }
        if (!Open()) return false;
        if (action!=Action::None) return true;
        hover=-1;
        int step = (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_W) ? -1 :
                   (key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_S) ? 1 : 0;
        if (page == Page::Levels)
        {
            if (key == SDL_SCANCODE_LEFT) step = -5;
            if (key == SDL_SCANCODE_RIGHT) step = 5;
            level = (level+Count+step)%Count;
            if (step) first=std::clamp(level-2,0,Count-Visible);
        }
        else if (step && !repeat) Scroll(step);
        if (repeat) return true;
        if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_BACKSPACE)
        {
            Back();
        }
        if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER)
        {
            Choose();
        }
        return true;
    }
};
inline AdminMenu admin;
}
