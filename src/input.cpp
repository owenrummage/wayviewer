#include "input.hpp"

#include <rfb/keysym.h>
#include <rfb/rfbclient.h>

#include <algorithm>

namespace wayviewer {

namespace {

char shiftedAscii(SDL_Keycode key)
{
    switch (key) {
    case SDLK_1: return '!';
    case SDLK_2: return '@';
    case SDLK_3: return '#';
    case SDLK_4: return '$';
    case SDLK_5: return '%';
    case SDLK_6: return '^';
    case SDLK_7: return '&';
    case SDLK_8: return '*';
    case SDLK_9: return '(';
    case SDLK_0: return ')';
    case SDLK_MINUS: return '_';
    case SDLK_EQUALS: return '+';
    case SDLK_LEFTBRACKET: return '{';
    case SDLK_RIGHTBRACKET: return '}';
    case SDLK_BACKSLASH: return '|';
    case SDLK_SEMICOLON: return ':';
    case SDLK_QUOTE: return '"';
    case SDLK_COMMA: return '<';
    case SDLK_PERIOD: return '>';
    case SDLK_SLASH: return '?';
    case SDLK_BACKQUOTE: return '~';
    default: return 0;
    }
}

std::uint32_t printableKeySym(const SDL_Keysym& keysym)
{
    const SDL_Keycode key = keysym.sym;
    const bool shift = (keysym.mod & KMOD_SHIFT) != 0;
    const bool caps = (keysym.mod & KMOD_CAPS) != 0;

    if (key >= SDLK_a && key <= SDLK_z) {
        if (shift != caps) {
            return static_cast<std::uint32_t>('A' + (key - SDLK_a));
        }
        return static_cast<std::uint32_t>('a' + (key - SDLK_a));
    }

    if (shift) {
        const char shifted = shiftedAscii(key);
        if (shifted != 0) {
            return static_cast<std::uint32_t>(shifted);
        }
    }

    if (key >= 0x20 && key <= 0x7e) {
        return static_cast<std::uint32_t>(key);
    }

    return 0;
}

}

std::uint32_t mapSdlKey(const SDL_Keysym& keysym)
{
    if (const std::uint32_t printable = printableKeySym(keysym)) {
        return printable;
    }

    const SDL_Keycode key = keysym.sym;
    switch (key) {
    case SDLK_BACKSPACE: return XK_BackSpace;
    case SDLK_TAB: return XK_Tab;
    case SDLK_RETURN: return XK_Return;
    case SDLK_ESCAPE: return XK_Escape;
    case SDLK_DELETE: return XK_Delete;
    case SDLK_HOME: return XK_Home;
    case SDLK_END: return XK_End;
    case SDLK_PAGEUP: return XK_Page_Up;
    case SDLK_PAGEDOWN: return XK_Page_Down;
    case SDLK_LEFT: return XK_Left;
    case SDLK_UP: return XK_Up;
    case SDLK_RIGHT: return XK_Right;
    case SDLK_DOWN: return XK_Down;
    case SDLK_INSERT: return XK_Insert;
    case SDLK_F1: return XK_F1;
    case SDLK_F2: return XK_F2;
    case SDLK_F3: return XK_F3;
    case SDLK_F4: return XK_F4;
    case SDLK_F5: return XK_F5;
    case SDLK_F6: return XK_F6;
    case SDLK_F7: return XK_F7;
    case SDLK_F8: return XK_F8;
    case SDLK_F9: return XK_F9;
    case SDLK_F10: return XK_F10;
    case SDLK_F11: return XK_F11;
    case SDLK_F12: return XK_F12;
    case SDLK_LSHIFT: return XK_Shift_L;
    case SDLK_RSHIFT: return XK_Shift_R;
    case SDLK_LCTRL: return XK_Control_L;
    case SDLK_RCTRL: return XK_Control_R;
    case SDLK_LALT: return XK_Alt_L;
    case SDLK_RALT: return XK_Alt_R;
    case SDLK_LGUI: return XK_Super_L;
    case SDLK_RGUI: return XK_Super_R;
    default: return 0;
    }
}

int buttonMaskFromMouseState(std::uint32_t buttons)
{
    int mask = 0;
    if (buttons & SDL_BUTTON_LMASK) {
        mask |= rfbButton1Mask;
    }
    if (buttons & SDL_BUTTON_MMASK) {
        mask |= rfbButton2Mask;
    }
    if (buttons & SDL_BUTTON_RMASK) {
        mask |= rfbButton3Mask;
    }
    return mask;
}

std::pair<int, int> localToRemote(int localX, int localY, int windowW, int windowH, int remoteW, int remoteH)
{
    if (windowW <= 0 || windowH <= 0 || remoteW <= 0 || remoteH <= 0) {
        return {0, 0};
    }

    int x = localX * remoteW / windowW;
    int y = localY * remoteH / windowH;
    x = std::max(0, std::min(remoteW - 1, x));
    y = std::max(0, std::min(remoteH - 1, y));
    return {x, y};
}

}
