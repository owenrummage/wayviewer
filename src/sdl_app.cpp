#include "sdl_app.hpp"

#include "input.hpp"
#include "options.hpp"
#include "viewer_state.hpp"
#include "vnc_client.hpp"

#include <SDL.h>
#include <rfb/rfbclient.h>

#include <cstddef>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <unordered_map>

namespace wayviewer {
namespace {

struct SdlSession {
    SdlSession()
    {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) {
            throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
        }
    }

    ~SdlSession()
    {
        SDL_Quit();
    }
};

using WindowPtr = std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)>;
using RendererPtr = std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)>;
using TexturePtr = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;

WindowPtr createWindow(const Options& options)
{
    WindowPtr window(
        SDL_CreateWindow(options.title.c_str(),
                         SDL_WINDOWPOS_CENTERED,
                         SDL_WINDOWPOS_CENTERED,
                         1024,
                         768,
                         SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI),
        SDL_DestroyWindow);
    if (!window) {
        throw std::runtime_error(std::string("SDL_CreateWindow failed: ") + SDL_GetError());
    }
    return window;
}

RendererPtr createRenderer(SDL_Window* window)
{
    RendererPtr renderer(SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED), SDL_DestroyRenderer);
    if (!renderer) {
        renderer.reset(SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE));
    }
    if (!renderer) {
        throw std::runtime_error(std::string("SDL_CreateRenderer failed: ") + SDL_GetError());
    }
    return renderer;
}

void connectClient(rfbClient* client, const Options& options)
{
    int initArgc = 1;
    char programName[] = "wayviewer";
    char* initArgv[] = {programName, nullptr};
    if (!rfbInitClient(client, &initArgc, initArgv)) {
        throw std::runtime_error("failed to connect or authenticate to VNC server");
    }
    if (options.serverScale > 1 && !SendScaleSetting(client, options.serverScale)) {
        std::cerr << "wayviewer: server did not accept framebuffer scale request\n";
    }
    SendIncrementalFramebufferUpdateRequest(client);
}

void sendPendingMotion(rfbClient* client, bool pendingMotion, int x, int y, int mask)
{
    if (pendingMotion) {
        SendPointerEvent(client, x, y, mask);
    }
}

int handleServerMessages(rfbClient* client, ViewerState& state)
{
    int handledMessages = 0;
    while (handledMessages < 256) {
        const int ready = WaitForMessage(client, 0);
        if (ready < 0) {
            state.connected = false;
            break;
        }
        if (ready == 0) {
            break;
        }
        if (!HandleRFBServerMessage(client)) {
            state.connected = false;
            break;
        }
        ++handledMessages;
    }
    return handledMessages;
}

void updateTexture(TexturePtr& texture,
                   SDL_Renderer* renderer,
                   ViewerState& state,
                   int& textureW,
                   int& textureH,
                   int& textureBytesPerPixel,
                   bool& needsRender)
{
    const int remoteW = state.width;
    const int remoteH = state.height;
    const int bytesPerPixel = state.bytesPerPixel;
    if (remoteW <= 0 || remoteH <= 0) {
        return;
    }

    if (!texture || textureW != remoteW || textureH != remoteH || textureBytesPerPixel != bytesPerPixel) {
        const Uint32 textureFormat = bytesPerPixel == 2 ? SDL_PIXELFORMAT_RGB565 : SDL_PIXELFORMAT_XRGB8888;
        texture.reset(SDL_CreateTexture(renderer, textureFormat, SDL_TEXTUREACCESS_STREAMING, remoteW, remoteH));
        textureW = remoteW;
        textureH = remoteH;
        textureBytesPerPixel = bytesPerPixel;
        state.dirtyRects.clear();
        markDirty(state, 0, 0, remoteW, remoteH);
        state.resized = false;
    }

    if (!texture || !state.dirty) {
        return;
    }

    const int pitch = remoteW * bytesPerPixel;
    if (state.dirtyRects.empty()) {
        SDL_UpdateTexture(texture.get(), nullptr, state.framebuffer.data(), pitch);
    } else {
        for (const SDL_Rect& rect : state.dirtyRects) {
            const auto offset = (static_cast<std::size_t>(rect.y) * remoteW + rect.x) * bytesPerPixel;
            SDL_UpdateTexture(texture.get(), &rect, state.framebuffer.data() + offset, pitch);
        }
    }
    state.dirtyRects.clear();
    state.dirty = false;
    needsRender = true;
}

void renderFrame(SDL_Renderer* renderer, SDL_Texture* texture, bool& needsRender)
{
    if (!needsRender) {
        return;
    }

    SDL_SetRenderDrawColor(renderer, 16, 16, 16, 255);
    SDL_RenderClear(renderer);
    if (texture) {
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
    }
    SDL_RenderPresent(renderer);
    needsRender = false;
}

}

int runViewer(int argc, char** argv)
{
    Options options = parseArgs(argc, argv);
    promptForMissingOptions(options);

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, sdlScaleFilter(options.quality));
    SdlSession sdl;

    WindowPtr window = createWindow(options);
    RendererPtr renderer = createRenderer(window.get());

    ViewerState state;
    ClientContext context;
    RfbClientPtr client = createClient(options, state, context);
    connectClient(client.get(), options);

    state.connected = true;
    TexturePtr texture(nullptr, SDL_DestroyTexture);
    int textureW = 0;
    int textureH = 0;
    int textureBytesPerPixel = 0;
    int buttonMask = 0;
    bool running = true;
    bool needsRender = true;
    std::unordered_map<SDL_Scancode, std::uint32_t> pressedKeys;

    while (running && state.connected) {
        const int inputRemoteW = state.width;
        const int inputRemoteH = state.height;

        SDL_Event event;
        bool handledEvent = false;
        bool pendingMotion = false;
        int pendingMotionX = 0;
        int pendingMotionY = 0;
        int pendingMotionMask = 0;
        while (SDL_PollEvent(&event)) {
            handledEvent = true;
            switch (event.type) {
            case SDL_QUIT:
                running = false;
                break;
            case SDL_WINDOWEVENT:
                if (event.window.event == SDL_WINDOWEVENT_RESIZED ||
                    event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED ||
                    event.window.event == SDL_WINDOWEVENT_EXPOSED) {
                    needsRender = true;
                }
                break;
            case SDL_KEYDOWN:
            case SDL_KEYUP:
                if (!options.viewOnly) {
                    std::uint32_t key = 0;
                    if (event.type == SDL_KEYDOWN) {
                        key = mapSdlKey(event.key.keysym);
                        if (!event.key.repeat && key != 0) {
                            pressedKeys[event.key.keysym.scancode] = key;
                        }
                    } else {
                        const auto found = pressedKeys.find(event.key.keysym.scancode);
                        if (found != pressedKeys.end()) {
                            key = found->second;
                            pressedKeys.erase(found);
                        } else {
                            key = mapSdlKey(event.key.keysym);
                        }
                    }
                    if (key != 0) {
                        SendKeyEvent(client.get(), key, event.type == SDL_KEYDOWN);
                    }
                }
                break;
            case SDL_MOUSEMOTION:
                if (!options.viewOnly) {
                    int windowW = 0;
                    int windowH = 0;
                    SDL_GetWindowSize(window.get(), &windowW, &windowH);
                    const auto [remoteX, remoteY] = localToRemote(event.motion.x,
                                                                   event.motion.y,
                                                                   windowW,
                                                                   windowH,
                                                                   inputRemoteW,
                                                                   inputRemoteH);
                    buttonMask = buttonMaskFromMouseState(event.motion.state);
                    pendingMotion = true;
                    pendingMotionX = remoteX;
                    pendingMotionY = remoteY;
                    pendingMotionMask = buttonMask;
                }
                break;
            case SDL_MOUSEBUTTONDOWN:
            case SDL_MOUSEBUTTONUP:
                if (!options.viewOnly) {
                    int windowW = 0;
                    int windowH = 0;
                    SDL_GetWindowSize(window.get(), &windowW, &windowH);
                    const auto [remoteX, remoteY] = localToRemote(event.button.x,
                                                                   event.button.y,
                                                                   windowW,
                                                                   windowH,
                                                                   inputRemoteW,
                                                                   inputRemoteH);
                    const int bit = 1 << (event.button.button - 1);
                    if (event.type == SDL_MOUSEBUTTONDOWN) {
                        buttonMask |= bit;
                    } else {
                        buttonMask &= ~bit;
                    }
                    SendPointerEvent(client.get(), remoteX, remoteY, buttonMask);
                }
                break;
            case SDL_MOUSEWHEEL:
                if (!options.viewOnly) {
                    int localX = 0;
                    int localY = 0;
                    SDL_GetMouseState(&localX, &localY);
                    int windowW = 0;
                    int windowH = 0;
                    SDL_GetWindowSize(window.get(), &windowW, &windowH);
                    const auto [remoteX, remoteY] = localToRemote(localX, localY, windowW, windowH, inputRemoteW, inputRemoteH);
                    const int wheelMask = event.wheel.y > 0 ? rfbButton4Mask : rfbButton5Mask;
                    SendPointerEvent(client.get(), remoteX, remoteY, wheelMask);
                    SendPointerEvent(client.get(), remoteX, remoteY, 0);
                }
                break;
            default:
                break;
            }
        }

        sendPendingMotion(client.get(), pendingMotion, pendingMotionX, pendingMotionY, pendingMotionMask);
        const int handledMessages = handleServerMessages(client.get(), state);
        updateTexture(texture, renderer.get(), state, textureW, textureH, textureBytesPerPixel, needsRender);
        renderFrame(renderer.get(), texture.get(), needsRender);

        if (!handledEvent && handledMessages == 0 && !needsRender) {
            SDL_Delay(1);
        }
    }

    return 0;
}

}
