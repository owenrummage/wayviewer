#include "ui_prompt.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdlib>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

namespace wayviewer {
namespace {

struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

enum class Focus {
    Host,
    Username,
    Password,
    Quality,
};

struct FormState {
    std::string host;
    std::string username;
    std::string password;
    Quality quality = Quality::Medium;
    Focus focus = Focus::Host;
    std::string error;
    bool submitted = false;
    bool cancelled = false;
};

constexpr int scale = 3;
constexpr int glyphW = 5;
constexpr int glyphH = 7;
constexpr int advance = 6 * scale;

const std::array<const char*, 7>& glyph(char c)
{
    static const std::array<const char*, 7> blank = {"00000", "00000", "00000", "00000", "00000", "00000", "00000"};
    static const std::array<const char*, 7> unknown = {"11111", "10001", "00001", "00010", "00100", "00000", "00100"};
    static const std::array<std::array<const char*, 7>, 96> table = {{
        {{"00000", "00000", "00000", "00000", "00000", "00000", "00000"}},
        {{"00100", "00100", "00100", "00100", "00100", "00000", "00100"}},
        {{"01010", "01010", "01010", "00000", "00000", "00000", "00000"}},
        {{"01010", "01010", "11111", "01010", "11111", "01010", "01010"}},
        {{"00100", "01111", "10100", "01110", "00101", "11110", "00100"}},
        {{"11000", "11001", "00010", "00100", "01000", "10011", "00011"}},
        {{"01100", "10010", "10100", "01000", "10101", "10010", "01101"}},
        {{"00100", "00100", "01000", "00000", "00000", "00000", "00000"}},
        {{"00010", "00100", "01000", "01000", "01000", "00100", "00010"}},
        {{"01000", "00100", "00010", "00010", "00010", "00100", "01000"}},
        {{"00000", "00100", "10101", "01110", "10101", "00100", "00000"}},
        {{"00000", "00100", "00100", "11111", "00100", "00100", "00000"}},
        {{"00000", "00000", "00000", "00000", "00100", "00100", "01000"}},
        {{"00000", "00000", "00000", "11111", "00000", "00000", "00000"}},
        {{"00000", "00000", "00000", "00000", "00000", "01100", "01100"}},
        {{"00001", "00010", "00100", "01000", "10000", "00000", "00000"}},
        {{"01110", "10001", "10011", "10101", "11001", "10001", "01110"}},
        {{"00100", "01100", "00100", "00100", "00100", "00100", "01110"}},
        {{"01110", "10001", "00001", "00010", "00100", "01000", "11111"}},
        {{"11110", "00001", "00001", "01110", "00001", "00001", "11110"}},
        {{"00010", "00110", "01010", "10010", "11111", "00010", "00010"}},
        {{"11111", "10000", "10000", "11110", "00001", "00001", "11110"}},
        {{"01110", "10000", "10000", "11110", "10001", "10001", "01110"}},
        {{"11111", "00001", "00010", "00100", "01000", "01000", "01000"}},
        {{"01110", "10001", "10001", "01110", "10001", "10001", "01110"}},
        {{"01110", "10001", "10001", "01111", "00001", "00001", "01110"}},
        {{"00000", "01100", "01100", "00000", "01100", "01100", "00000"}},
        {{"00000", "01100", "01100", "00000", "01100", "00100", "01000"}},
        {{"00010", "00100", "01000", "10000", "01000", "00100", "00010"}},
        {{"00000", "00000", "11111", "00000", "11111", "00000", "00000"}},
        {{"01000", "00100", "00010", "00001", "00010", "00100", "01000"}},
        {{"01110", "10001", "00001", "00010", "00100", "00000", "00100"}},
        {{"01110", "10001", "10111", "10101", "10111", "10000", "01110"}},
        {{"01110", "10001", "10001", "11111", "10001", "10001", "10001"}},
        {{"11110", "10001", "10001", "11110", "10001", "10001", "11110"}},
        {{"01110", "10001", "10000", "10000", "10000", "10001", "01110"}},
        {{"11110", "10001", "10001", "10001", "10001", "10001", "11110"}},
        {{"11111", "10000", "10000", "11110", "10000", "10000", "11111"}},
        {{"11111", "10000", "10000", "11110", "10000", "10000", "10000"}},
        {{"01110", "10001", "10000", "10111", "10001", "10001", "01110"}},
        {{"10001", "10001", "10001", "11111", "10001", "10001", "10001"}},
        {{"01110", "00100", "00100", "00100", "00100", "00100", "01110"}},
        {{"00001", "00001", "00001", "00001", "10001", "10001", "01110"}},
        {{"10001", "10010", "10100", "11000", "10100", "10010", "10001"}},
        {{"10000", "10000", "10000", "10000", "10000", "10000", "11111"}},
        {{"10001", "11011", "10101", "10101", "10001", "10001", "10001"}},
        {{"10001", "11001", "10101", "10011", "10001", "10001", "10001"}},
        {{"01110", "10001", "10001", "10001", "10001", "10001", "01110"}},
        {{"11110", "10001", "10001", "11110", "10000", "10000", "10000"}},
        {{"01110", "10001", "10001", "10001", "10101", "10010", "01101"}},
        {{"11110", "10001", "10001", "11110", "10100", "10010", "10001"}},
        {{"01111", "10000", "10000", "01110", "00001", "00001", "11110"}},
        {{"11111", "00100", "00100", "00100", "00100", "00100", "00100"}},
        {{"10001", "10001", "10001", "10001", "10001", "10001", "01110"}},
        {{"10001", "10001", "10001", "10001", "10001", "01010", "00100"}},
        {{"10001", "10001", "10001", "10101", "10101", "10101", "01010"}},
        {{"10001", "10001", "01010", "00100", "01010", "10001", "10001"}},
        {{"10001", "10001", "01010", "00100", "00100", "00100", "00100"}},
        {{"11111", "00001", "00010", "00100", "01000", "10000", "11111"}},
        {{"01110", "01000", "01000", "01000", "01000", "01000", "01110"}},
        {{"10000", "01000", "00100", "00010", "00001", "00000", "00000"}},
        {{"01110", "00010", "00010", "00010", "00010", "00010", "01110"}},
        {{"00100", "01010", "10001", "00000", "00000", "00000", "00000"}},
        {{"00000", "00000", "00000", "00000", "00000", "00000", "11111"}},
        {{"01000", "00100", "00010", "00000", "00000", "00000", "00000"}},
        {{"00000", "00000", "01110", "00001", "01111", "10001", "01111"}},
        {{"10000", "10000", "11110", "10001", "10001", "10001", "11110"}},
        {{"00000", "00000", "01110", "10000", "10000", "10000", "01110"}},
        {{"00001", "00001", "01111", "10001", "10001", "10001", "01111"}},
        {{"00000", "00000", "01110", "10001", "11111", "10000", "01110"}},
        {{"00110", "01001", "01000", "11100", "01000", "01000", "01000"}},
        {{"00000", "00000", "01111", "10001", "10001", "01111", "00001"}},
        {{"10000", "10000", "11110", "10001", "10001", "10001", "10001"}},
        {{"00100", "00000", "01100", "00100", "00100", "00100", "01110"}},
        {{"00010", "00000", "00110", "00010", "00010", "10010", "01100"}},
        {{"10000", "10000", "10010", "10100", "11000", "10100", "10010"}},
        {{"01100", "00100", "00100", "00100", "00100", "00100", "01110"}},
        {{"00000", "00000", "11010", "10101", "10101", "10101", "10101"}},
        {{"00000", "00000", "11110", "10001", "10001", "10001", "10001"}},
        {{"00000", "00000", "01110", "10001", "10001", "10001", "01110"}},
        {{"00000", "00000", "11110", "10001", "10001", "11110", "10000"}},
        {{"00000", "00000", "01111", "10001", "10001", "01111", "00001"}},
        {{"00000", "00000", "10110", "11001", "10000", "10000", "10000"}},
        {{"00000", "00000", "01111", "10000", "01110", "00001", "11110"}},
        {{"01000", "01000", "11100", "01000", "01000", "01001", "00110"}},
        {{"00000", "00000", "10001", "10001", "10001", "10011", "01101"}},
        {{"00000", "00000", "10001", "10001", "10001", "01010", "00100"}},
        {{"00000", "00000", "10001", "10001", "10101", "10101", "01010"}},
        {{"00000", "00000", "10001", "01010", "00100", "01010", "10001"}},
        {{"00000", "00000", "10001", "10001", "10001", "01111", "00001"}},
        {{"00000", "00000", "11111", "00010", "00100", "01000", "11111"}},
        {{"00010", "00100", "00100", "01000", "00100", "00100", "00010"}},
        {{"00100", "00100", "00100", "00000", "00100", "00100", "00100"}},
        {{"01000", "00100", "00100", "00010", "00100", "00100", "01000"}},
        {{"01000", "10101", "00010", "00000", "00000", "00000", "00000"}}
    }};

    if (c < 32 || c > 126) {
        return unknown;
    }
    if (c == ' ') {
        return blank;
    }
    return table[static_cast<std::size_t>(c - 32)];
}

void color(SDL_Renderer* renderer, int r, int g, int b)
{
    SDL_SetRenderDrawColor(renderer, static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b), 255);
}

void fill(SDL_Renderer* renderer, Rect rect)
{
    SDL_Rect sdlRect{rect.x, rect.y, rect.w, rect.h};
    SDL_RenderFillRect(renderer, &sdlRect);
}

void stroke(SDL_Renderer* renderer, Rect rect)
{
    SDL_Rect sdlRect{rect.x, rect.y, rect.w, rect.h};
    SDL_RenderDrawRect(renderer, &sdlRect);
}

int textWidth(const std::string& text)
{
    return static_cast<int>(text.size()) * advance;
}

void drawText(SDL_Renderer* renderer, int x, int y, const std::string& text, int r, int g, int b)
{
    color(renderer, r, g, b);
    int cursor = x;
    for (char c : text) {
        const auto& rows = glyph(c);
        for (int row = 0; row < glyphH; ++row) {
            for (int col = 0; col < glyphW; ++col) {
                if (rows[static_cast<std::size_t>(row)][col] == '1') {
                    fill(renderer, Rect{cursor + col * scale, y + row * scale, scale, scale});
                }
            }
        }
        cursor += advance;
    }
}

bool contains(Rect rect, int x, int y)
{
    return x >= rect.x && y >= rect.y && x < rect.x + rect.w && y < rect.y + rect.h;
}

std::string qualityName(Quality quality)
{
    switch (quality) {
    case Quality::Low: return "Low";
    case Quality::Medium: return "Medium";
    case Quality::High: return "High";
    }
    return "Medium";
}

Quality nextQuality(Quality quality)
{
    switch (quality) {
    case Quality::Low: return Quality::Medium;
    case Quality::Medium: return Quality::High;
    case Quality::High: return Quality::Low;
    }
    return Quality::Medium;
}

std::string visibleFieldText(const std::string& value, bool password)
{
    if (!password) {
        return value;
    }
    return std::string(value.size(), '*');
}

std::string fitText(const std::string& value, int maxWidth)
{
    if (textWidth(value) <= maxWidth) {
        return value;
    }

    std::string fitted = value;
    while (!fitted.empty() && textWidth("..." + fitted) > maxWidth) {
        fitted.erase(fitted.begin());
    }
    return "..." + fitted;
}

void drawField(SDL_Renderer* renderer, Rect rect, const std::string& label, const std::string& value, bool focused, bool password)
{
    drawText(renderer, rect.x, rect.y - 28, label, 218, 222, 226);
    color(renderer, focused ? 66 : 38, focused ? 122 : 42, focused ? 176 : 50);
    fill(renderer, rect);
    color(renderer, focused ? 124 : 82, focused ? 177 : 92, focused ? 255 : 108);
    stroke(renderer, rect);
    const std::string display = fitText(visibleFieldText(value, password), rect.w - 24);
    drawText(renderer, rect.x + 12, rect.y + 13, display, 245, 247, 250);
}

void drawButton(SDL_Renderer* renderer, Rect rect, const std::string& label, bool primary)
{
    color(renderer, primary ? 52 : 45, primary ? 119 : 48, primary ? 235 : 54);
    fill(renderer, rect);
    color(renderer, primary ? 117 : 83, primary ? 169 : 91, primary ? 255 : 105);
    stroke(renderer, rect);
    drawText(renderer, rect.x + (rect.w - textWidth(label)) / 2, rect.y + 14, label, 250, 250, 252);
}

void render(SDL_Renderer* renderer, const FormState& form)
{
    color(renderer, 18, 20, 24);
    SDL_RenderClear(renderer);

    drawText(renderer, 32, 26, "wayviewer", 245, 247, 250);
    drawText(renderer, 32, 58, "Connect to VNC", 156, 163, 175);

    const Rect host{32, 120, 456, 48};
    const Rect username{32, 206, 456, 48};
    const Rect password{32, 292, 456, 48};
    const Rect quality{32, 378, 456, 48};
    const Rect connect{32, 460, 216, 52};
    const Rect quit{272, 460, 216, 52};

    drawField(renderer, host, "Host", form.host, form.focus == Focus::Host, false);
    drawField(renderer, username, "Username", form.username, form.focus == Focus::Username, false);
    drawField(renderer, password, "Password", form.password, form.focus == Focus::Password, true);
    drawField(renderer, quality, "Quality", qualityName(form.quality), form.focus == Focus::Quality, false);
    drawButton(renderer, connect, "Connect", true);
    drawButton(renderer, quit, "Quit", false);

    if (!form.error.empty()) {
        drawText(renderer, 32, 530, form.error, 248, 113, 113);
    }

    SDL_RenderPresent(renderer);
}

void focusNext(FormState& form)
{
    switch (form.focus) {
    case Focus::Host: form.focus = Focus::Username; break;
    case Focus::Username: form.focus = Focus::Password; break;
    case Focus::Password: form.focus = Focus::Quality; break;
    case Focus::Quality: form.focus = Focus::Host; break;
    }
}

void focusPrevious(FormState& form)
{
    switch (form.focus) {
    case Focus::Host: form.focus = Focus::Quality; break;
    case Focus::Username: form.focus = Focus::Host; break;
    case Focus::Password: form.focus = Focus::Username; break;
    case Focus::Quality: form.focus = Focus::Password; break;
    }
}

std::string& focusedText(FormState& form)
{
    if (form.focus == Focus::Host) {
        return form.host;
    }
    if (form.focus == Focus::Username) {
        return form.username;
    }
    return form.password;
}

void submit(FormState& form)
{
    if (form.host.empty()) {
        form.error = "Host is required";
        form.focus = Focus::Host;
        return;
    }
    form.submitted = true;
}

void applyMouse(FormState& form, int x, int y)
{
    const Rect host{32, 120, 456, 48};
    const Rect username{32, 206, 456, 48};
    const Rect password{32, 292, 456, 48};
    const Rect quality{32, 378, 456, 48};
    const Rect connect{32, 460, 216, 52};
    const Rect quit{272, 460, 216, 52};

    if (contains(host, x, y)) {
        form.focus = Focus::Host;
    } else if (contains(username, x, y)) {
        form.focus = Focus::Username;
    } else if (contains(password, x, y)) {
        form.focus = Focus::Password;
    } else if (contains(quality, x, y)) {
        form.focus = Focus::Quality;
        form.quality = nextQuality(form.quality);
    } else if (contains(connect, x, y)) {
        submit(form);
    } else if (contains(quit, x, y)) {
        form.cancelled = true;
    }
}

void applyTextInput(FormState& form, const char* text)
{
    if (form.focus == Focus::Quality) {
        return;
    }

    std::string& value = focusedText(form);
    for (const char* current = text; *current != '\0'; ++current) {
        const unsigned char c = static_cast<unsigned char>(*current);
        if (c >= 32 && c <= 126 && value.size() < 256) {
            value.push_back(static_cast<char>(c));
        }
    }
}

void applyKey(FormState& form, const SDL_KeyboardEvent& key)
{
    const bool ctrl = (key.keysym.mod & KMOD_CTRL) != 0;
    switch (key.keysym.sym) {
    case SDLK_ESCAPE:
        form.cancelled = true;
        break;
    case SDLK_q:
        if (ctrl) {
            form.cancelled = true;
        }
        break;
    case SDLK_TAB:
        if (key.keysym.mod & KMOD_SHIFT) {
            focusPrevious(form);
        } else {
            focusNext(form);
        }
        break;
    case SDLK_RETURN:
    case SDLK_KP_ENTER:
        if (form.focus == Focus::Quality) {
            form.quality = nextQuality(form.quality);
        } else {
            submit(form);
        }
        break;
    case SDLK_SPACE:
        if (form.focus == Focus::Quality) {
            form.quality = nextQuality(form.quality);
        }
        break;
    case SDLK_BACKSPACE:
        if (form.focus != Focus::Quality) {
            std::string& value = focusedText(form);
            if (!value.empty()) {
                value.pop_back();
            }
        }
        break;
    case SDLK_UP:
        focusPrevious(form);
        break;
    case SDLK_DOWN:
        focusNext(form);
        break;
    case SDLK_LEFT:
    case SDLK_RIGHT:
        if (form.focus == Focus::Quality) {
            form.quality = nextQuality(form.quality);
        }
        break;
    default:
        break;
    }
}

bool graphicalSession()
{
    return std::getenv("WAYLAND_DISPLAY") || std::getenv("DISPLAY");
}

}

bool shouldUseOptionsWindow()
{
    if (const char* ui = std::getenv("WAYVIEWER_UI")) {
        return std::string(ui) == "window";
    }
    return graphicalSession() && !isatty(STDIN_FILENO);
}

void showOptionsWindow(Options& options)
{
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
    }

    SDL_SetHint(SDL_HINT_VIDEO_X11_NET_WM_BYPASS_COMPOSITOR, "0");
    SDL_SetHint(SDL_HINT_MOUSE_FOCUS_CLICKTHROUGH, "1");

    SDL_Window* rawWindow = SDL_CreateWindow("wayviewer",
                                             SDL_WINDOWPOS_CENTERED,
                                             SDL_WINDOWPOS_CENTERED,
                                             520,
                                             580,
                                             SDL_WINDOW_ALLOW_HIGHDPI | SDL_WINDOW_UTILITY);
    if (!rawWindow) {
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }

    SDL_Renderer* rawRenderer = SDL_CreateRenderer(rawWindow, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!rawRenderer) {
        rawRenderer = SDL_CreateRenderer(rawWindow, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!rawRenderer) {
        SDL_DestroyWindow(rawWindow);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
    }

    SDL_SetWindowAlwaysOnTop(rawWindow, SDL_TRUE);
    SDL_RaiseWindow(rawWindow);

    FormState form;
    form.host = options.host;
    form.username = options.username;
    form.password = options.password;
    form.quality = options.quality;

    SDL_StartTextInput();

    while (!form.submitted && !form.cancelled) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_QUIT:
                form.cancelled = true;
                break;
            case SDL_MOUSEBUTTONDOWN:
                applyMouse(form, event.button.x, event.button.y);
                break;
            case SDL_TEXTINPUT:
                applyTextInput(form, event.text.text);
                break;
            case SDL_KEYDOWN:
                applyKey(form, event.key);
                break;
            default:
                break;
            }
        }

        render(rawRenderer, form);
        SDL_Delay(16);
    }

    SDL_StopTextInput();
    SDL_DestroyRenderer(rawRenderer);
    SDL_DestroyWindow(rawWindow);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);

    if (form.cancelled) {
        throw std::runtime_error("cancelled");
    }

    options.host.clear();
    options.port = 5900;
    parseTarget(options, form.host);
    options.username = form.username;
    options.password = form.password;
    options.quality = form.quality;
}

}
