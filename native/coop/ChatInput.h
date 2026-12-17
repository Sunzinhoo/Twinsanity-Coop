#pragma once
#include "Chat.h"
#include "AdminMenu.h"
#include <SDL3/SDL.h>

namespace Coop
{
struct ChatInput
{
    bool blocked[SDL_SCANCODE_COUNT]{};
    SDL_WindowID inputWindow = 0, openingWindow = 0;

    // Called from the same event pump that latches the game's pad buttons.
    bool Event(const SDL_Event& event)
    {
        if (event.type == SDL_EVENT_WINDOW_FOCUS_LOST)
        {
            admin.Close();
            if (event.window.windowID == inputWindow || event.window.windowID == openingWindow) chat.Cancel();
            return false;
        }
        if (event.type == SDL_EVENT_TEXT_INPUT && chat.editing && event.text.windowID == inputWindow)
        {
            const char* p = event.text.text;
            while (p && *p && chat.draft.size() < Chat::Limit)
            {
                unsigned c = SDL_StepUTF8(&p,nullptr);
                if (Chat::Printable(c)) chat.draft += char(c);
            }
            return true;
        }
        if (event.type != SDL_EVENT_KEY_DOWN) return false;
        auto key = event.key.scancode;
        if (key <= SDL_SCANCODE_UNKNOWN || key >= SDL_SCANCODE_COUNT) return false;
        if (!chat.editing)
        {
            if (admin.Key(key,event.key.repeat))
            {
                blocked[key] = true;
                return true;
            }
            if (key != SDL_SCANCODE_T || !chat.playing || event.key.repeat ||
                (event.key.mod & (SDL_KMOD_CTRL | SDL_KMOD_ALT | SDL_KMOD_GUI))) return blocked[key];
            openingWindow = event.key.windowID;
            chat.editing = true;
        }
        else if (key == SDL_SCANCODE_BACKSPACE)
        {
            if (!chat.draft.empty()) chat.draft.pop_back();
        }
        else if (!event.key.repeat)
        {
            if (key == SDL_SCANCODE_ESCAPE) chat.Cancel();
            if ((key == SDL_SCANCODE_RETURN || key == SDL_SCANCODE_KP_ENTER) && !(event.key.mod & SDL_KMOD_ALT))
                chat.Submit();
        }
        blocked[key] = true;
        return true;
    }

    void Pumped(SDL_Window* focus)
    {
        // Start after processing the opening key, so its 't' is not typed.
        if (chat.editing && !inputWindow)
        {
            if (!focus && openingWindow) focus = SDL_GetWindowFromID(openingWindow);
            if (focus && SDL_StartTextInput(focus)) inputWindow = SDL_GetWindowID(focus);
            else chat.Cancel();
        }
        openingWindow = 0;
        if (!chat.editing && inputWindow)
        {
            if (auto* window = SDL_GetWindowFromID(inputWindow)) SDL_StopTextInput(window);
            inputWindow = 0;
        }
    }

    bool Key(int key, bool down, bool latched)
    {
        // Enter/Escape are also pause bindings. Keep consumed keys masked
        // until physically released, even after the input box closes.
        if (chat.editing || admin.Open() || blocked[key])
        {
            blocked[key] = down;
            return false;
        }
        return down || latched;
    }
};
inline ChatInput chatInput;
}
