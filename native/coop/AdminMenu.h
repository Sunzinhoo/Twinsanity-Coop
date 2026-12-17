#pragma once
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdint>
#include <string>

namespace NativeUi
{
bool StartHostLevel(unsigned level);
}

namespace Coop
{
inline constexpr const char* LevelNames[] = {
    "N. Sanity Island", "Jungle Bungle", "Cavern Catastrophe", "Totem Hokum",
    "Iceberg Lab", "Ice Climb", "Slip Slide Icecapades", "High Seas Hi-Jinks",
    "Academy of Evil", "Boiler Room Doom", "Classroom Chaos", "Rooftop Rampage",
    "Twinsanity Island", "Rockslide Rumble", "Bandicoot Pursuit", "Ant Agony"
};
struct AdminMenu
{
    static constexpr int Count = sizeof(LevelNames)/sizeof(*LevelNames);
    enum class Page { Closed, Home, Levels, Confirm };
    enum class Action { None, Player, Level };
    bool allowed = false, available = false;
    int row = 0, level = 0, peerLevel = -1;
    Page page = Page::Closed;
    Action action = Action::None;
    uint32_t peerSession = 0, peerArea = 0;
    std::string peerName, notice;
    uint64_t until = 0;

    bool Open() const { return page != Page::Closed; }
    void Close() { page = Page::Closed; action = Action::None; }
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
                else { row = available ? 0 : 1; page = Page::Home; notice.clear(); }
            }
            return true;
        }
        if (!Open()) return false;
        int step = (key == SDL_SCANCODE_UP || key == SDL_SCANCODE_W) ? -1 :
                   (key == SDL_SCANCODE_DOWN || key == SDL_SCANCODE_S) ? 1 : 0;
        if (page == Page::Levels)
        {
            if (key == SDL_SCANCODE_LEFT) step = -5;
            if (key == SDL_SCANCODE_RIGHT) step = 5;
            level = (level+Count+step)%Count;
        }
        else if (page == Page::Home && step && !repeat) row = 1-row;
        if (repeat) return true;
        if (key == SDL_SCANCODE_ESCAPE || key == SDL_SCANCODE_BACKSPACE)
        {
            if (page == Page::Confirm) page = row ? Page::Levels : Page::Home;
            else if (page == Page::Levels) page = Page::Home;
            else Close();
        }
        if (key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER)
        {
            if (page == Page::Home && row) page = Page::Levels;
            else if (page == Page::Levels) page = Page::Confirm;
            else if (page == Page::Home && available && peerLevel >= 0) page = Page::Confirm;
            else if (row || available) action = row ? Action::Level : Action::Player;
        }
        return true;
    }
};
inline AdminMenu admin;
}
