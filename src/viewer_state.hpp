#pragma once

#include <SDL.h>

#include <cstdint>
#include <vector>

namespace wayviewer {

struct ViewerState {
    std::vector<std::uint8_t> framebuffer;
    std::vector<SDL_Rect> dirtyRects;
    int width = 0;
    int height = 0;
    int bytesPerPixel = 4;
    bool dirty = false;
    bool resized = false;
    bool connected = false;
};

void markDirty(ViewerState& state, int x, int y, int w, int h);

}
