#include "ChatInput.h"
#include <cassert>
#include <cstdio>

using namespace Coop;

int main()
{
    assert(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS));
    auto* window = SDL_CreateWindow("Coop chat check",320,240,SDL_WINDOW_HIDDEN);
    assert(window);
    auto key = [&](SDL_Scancode scancode, bool repeat = false) {
        SDL_Event e{};
        e.type = SDL_EVENT_KEY_DOWN;
        e.key.scancode = scancode;
        e.key.repeat = repeat;
        e.key.windowID = SDL_GetWindowID(window);
        bool taken = chatInput.Event(e);
        chatInput.Pumped(SDL_GetKeyboardFocus());
        return taken;
    };
    auto type = [&](const char* text) {
        SDL_Event e{};
        e.type = SDL_EVENT_TEXT_INPUT;
        e.text.windowID = SDL_GetWindowID(window);
        e.text.text = text;
        return chatInput.Event(e);
    };
    assert(!key(SDL_SCANCODE_T));
    // Host with the launcher room open and no player in the other slot.
    chat.Update(100,0,false,true);
    assert(key(SDL_SCANCODE_T) && chat.editing && SDL_TextInputActive(window));
    assert(type("local") && key(SDL_SCANCODE_RETURN));
    assert(chat.lines.size() == 1 && chat.lines.front().state == Chat::State::Local && !chat.Due());
    assert(key(SDL_SCANCODE_T) && type("test"));
    chat.Update(200,15,true,true);
    assert(chat.editing && chat.draft == "test" && !chat.Due());
    assert(key(SDL_SCANCODE_ESCAPE));
    chat.lines.clear();
    assert(key(SDL_SCANCODE_T) && chat.editing && SDL_TextInputActive(window));
    assert(!chatInput.Key(SDL_SCANCODE_W,true,true));
    assert(type("a\xc3\xa7\xc3\xa3o!\n") && chat.draft == "a\xe7\xe3o!");
    assert(key(SDL_SCANCODE_BACKSPACE) && chat.draft == "a\xe7\xe3o");
    assert(key(SDL_SCANCODE_RETURN) && !chat.editing && !SDL_TextInputActive(window));
    assert(!chatInput.Key(SDL_SCANCODE_RETURN,true,true));
    assert(!chatInput.Key(SDL_SCANCODE_W,true,false));
    assert(!chatInput.Key(SDL_SCANCODE_W,false,false));
    assert(chatInput.Key(SDL_SCANCODE_W,true,false));
    assert(chat.lines.size() == 1 && chat.lines.front().text == "a\xe7\xe3o");
    assert(key(SDL_SCANCODE_T) && type(std::string(180,'W').c_str()) && chat.draft.size() == 160);
    assert(key(SDL_SCANCODE_ESCAPE) && chat.draft.empty() && chat.lines.size() == 1);
    assert(!chatInput.Key(SDL_SCANCODE_ESCAPE,true,true));
    assert(key(SDL_SCANCODE_T) && type("    ") && key(SDL_SCANCODE_KP_ENTER));
    assert(chat.lines.size() == 1);
    assert(key(SDL_SCANCODE_T) && type("cancelar"));
    SDL_Event focus{};
    focus.type = SDL_EVENT_WINDOW_FOCUS_LOST;
    focus.window.windowID = SDL_GetWindowID(window);
    chatInput.Event(focus);
    chatInput.Pumped(nullptr);
    assert(!chat.editing && !SDL_TextInputActive(window) && chat.draft.empty());
    assert(!key(SDL_SCANCODE_F2) && !admin.Open()); // offline
    admin.allowed = true;
    assert(key(SDL_SCANCODE_F2) && admin.page==AdminMenu::Page::Skins);
    admin.Point(92,144,false);
    assert(admin.skinRow==2);
    admin.Point(92,144,true);
    assert(admin.action==AdminMenu::Action::Skin);
    admin.Close();
    assert(key(SDL_SCANCODE_F2) && key(SDL_SCANCODE_ESCAPE) && !admin.Open());
    admin.host = true;
    assert(key(SDL_SCANCODE_F2) && admin.Open() && admin.row == 1);
    assert(key(SDL_SCANCODE_F2,true) && admin.Open());
    assert(key(SDL_SCANCODE_T) && !chat.editing);
    assert(key(SDL_SCANCODE_RETURN) && admin.page == AdminMenu::Page::Levels);
    assert(key(SDL_SCANCODE_UP) && admin.level == 15);
    assert(key(SDL_SCANCODE_RIGHT) && admin.level == 4);
    assert(key(SDL_SCANCODE_RETURN) && admin.page == AdminMenu::Page::Confirm);
    assert(key(SDL_SCANCODE_RETURN,true) && admin.action == AdminMenu::Action::None);
    assert(key(SDL_SCANCODE_ESCAPE) && admin.page == AdminMenu::Page::Levels);
    assert(key(SDL_SCANCODE_RETURN) && key(SDL_SCANCODE_RETURN));
    assert(admin.action == AdminMenu::Action::Level);
    admin.Close();
    assert(!chatInput.Key(SDL_SCANCODE_RETURN,true,true));
    admin.available = true;
    assert(key(SDL_SCANCODE_F2) && admin.row == 0);
    assert(key(SDL_SCANCODE_RETURN) && admin.action == AdminMenu::Action::Player);
    admin.Close();
    admin.peerLevel = 4;
    assert(key(SDL_SCANCODE_F2) && key(SDL_SCANCODE_RETURN));
    assert(admin.page == AdminMenu::Page::Confirm && admin.action == AdminMenu::Action::None);
    assert(key(SDL_SCANCODE_ESCAPE) && key(SDL_SCANCODE_F2) && !admin.Open());
    assert(key(SDL_SCANCODE_F2));
    admin.Point(102,142,true);
    assert(admin.page==AdminMenu::Page::Skins);
    admin.Point(50,218,true);
    assert(admin.page==AdminMenu::Page::Home);
    admin.Point(92,108,true);
    assert(admin.page==AdminMenu::Page::Levels);
    admin.Scroll(5);
    int start=admin.first;
    admin.Point(120,142,false);
    assert(admin.level==start+2 && admin.first==start);
    admin.Point(120,142,true);
    assert(admin.page==AdminMenu::Page::Confirm && admin.action==AdminMenu::Action::None);
    admin.Point(120,142,true);
    assert(admin.action==AdminMenu::Action::None);
    admin.Point(210,172,true);
    assert(admin.action==AdminMenu::Action::Level);
    admin.Close();
    std::puts("PASS: mouse, skin page, guest restrictions, level scrolling and confirm");
    std::puts("PASS: F2 host, guest, level list, confirmation, player, chat exclusion");
    SDL_DestroyWindow(window);
    SDL_Quit();
    std::puts("PASS: T, UTF-8, Backspace, Enter, Esc, focus, key release, empty and long lines");
}
