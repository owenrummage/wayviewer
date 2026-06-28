#include "viewer_state.hpp"

#include <algorithm>

namespace wayviewer {

void markDirty(ViewerState& state, int x, int y, int w, int h)
{
    if (state.width <= 0 || state.height <= 0) {
        return;
    }

    const int left = std::max(0, x);
    const int top = std::max(0, y);
    const int right = std::min(state.width, x + w);
    const int bottom = std::min(state.height, y + h);
    if (left >= right || top >= bottom) {
        return;
    }

    state.dirty = true;
    if (state.dirtyRects.empty()) {
        state.dirtyRects.push_back(SDL_Rect{left, top, right - left, bottom - top});
        return;
    }

    SDL_Rect& merged = state.dirtyRects.front();
    const int mergedLeft = std::min(merged.x, left);
    const int mergedTop = std::min(merged.y, top);
    const int mergedRight = std::max(merged.x + merged.w, right);
    const int mergedBottom = std::max(merged.y + merged.h, bottom);
    merged = SDL_Rect{mergedLeft, mergedTop, mergedRight - mergedLeft, mergedBottom - mergedTop};
}

}
