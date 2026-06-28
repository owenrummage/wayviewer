#pragma once

#include <SDL.h>

#include <cstdint>
#include <utility>

namespace wayviewer {

std::uint32_t mapSdlKey(const SDL_Keysym& keysym);
int buttonMaskFromMouseState(std::uint32_t buttons);
std::pair<int, int> localToRemote(int localX, int localY, int windowW, int windowH, int remoteW, int remoteH);

}
