#include "vnc_client.hpp"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <stdexcept>

namespace wayviewer {
namespace {

int clientContextTag = 0;

void applyQuality(rfbClient* client, Quality quality)
{
    client->appData.forceTrueColour = TRUE;
    client->appData.encodingsString = "copyrect tight zrle hextile raw";

    switch (quality) {
    case Quality::Low:
        client->appData.requestedDepth = 16;
        client->appData.compressLevel = 1;
        client->appData.qualityLevel = 3;
        client->appData.enableJPEG = TRUE;
        break;
    case Quality::Medium:
        client->appData.requestedDepth = 24;
        client->appData.compressLevel = 5;
        client->appData.qualityLevel = 7;
        client->appData.enableJPEG = TRUE;
        break;
    case Quality::High:
        client->appData.requestedDepth = 24;
        client->appData.compressLevel = 9;
        client->appData.qualityLevel = 9;
        client->appData.enableJPEG = TRUE;
        break;
    }
}

void configurePixelFormat(rfbClient* client, Quality quality)
{
    if (quality == Quality::Low) {
        client->format.bitsPerPixel = 16;
        client->format.depth = 16;
        client->format.bigEndian = 0;
        client->format.trueColour = TRUE;
        client->format.redMax = 31;
        client->format.greenMax = 63;
        client->format.blueMax = 31;
        client->format.redShift = 11;
        client->format.greenShift = 5;
        client->format.blueShift = 0;
        return;
    }

    client->format.bitsPerPixel = 32;
    client->format.depth = 24;
    client->format.bigEndian = 0;
    client->format.trueColour = TRUE;
    client->format.redMax = 255;
    client->format.greenMax = 255;
    client->format.blueMax = 255;
    client->format.redShift = 16;
    client->format.greenShift = 8;
    client->format.blueShift = 0;
}

char* getPassword(rfbClient* client)
{
    const auto* context = static_cast<ClientContext*>(rfbClientGetClientData(client, &clientContextTag));
    const std::string& password = context->options->password;
    auto* copy = static_cast<char*>(std::malloc(password.size() + 1));
    if (!copy) {
        return nullptr;
    }
    std::memcpy(copy, password.c_str(), password.size() + 1);
    return copy;
}

rfbCredential* getCredential(rfbClient* client, int credentialType)
{
    if (credentialType != rfbCredentialTypeUser) {
        return nullptr;
    }

    const auto* context = static_cast<ClientContext*>(rfbClientGetClientData(client, &clientContextTag));
    auto* credential = static_cast<rfbCredential*>(std::calloc(1, sizeof(rfbCredential)));
    if (!credential) {
        return nullptr;
    }

    credential->userCredential.username = strdup(context->options->username.c_str());
    credential->userCredential.password = strdup(context->options->password.c_str());
    if (!credential->userCredential.username || !credential->userCredential.password) {
        std::free(credential->userCredential.username);
        std::free(credential->userCredential.password);
        std::free(credential);
        return nullptr;
    }

    return credential;
}

rfbBool allocateFramebuffer(rfbClient* client)
{
    auto* context = static_cast<ClientContext*>(rfbClientGetClientData(client, &clientContextTag));
    auto& state = *context->state;
    const int width = client->width;
    const int height = client->height;

    if (width <= 0 || height <= 0) {
        return FALSE;
    }

    state.width = width;
    state.height = height;
    state.bytesPerPixel = std::max(1, client->format.bitsPerPixel / 8);
    state.framebuffer.assign(static_cast<std::size_t>(width) * height * state.bytesPerPixel, 0);
    client->frameBuffer = state.framebuffer.data();
    state.dirtyRects.clear();
    markDirty(state, 0, 0, width, height);
    state.resized = true;
    return TRUE;
}

void framebufferUpdate(rfbClient* client, int x, int y, int w, int h)
{
    const auto* context = static_cast<ClientContext*>(rfbClientGetClientData(client, &clientContextTag));
    markDirty(*context->state, x, y, w, h);
}

void finishedFramebufferUpdate(rfbClient* client)
{
    SendIncrementalFramebufferUpdateRequest(client);
}

}

const char* sdlScaleFilter(Quality quality)
{
    switch (quality) {
    case Quality::Low: return "nearest";
    case Quality::Medium: return "linear";
    case Quality::High: return "linear";
    }
    return "linear";
}

RfbClientPtr createClient(Options& options, ViewerState& state, ClientContext& context)
{
    const int clientBytesPerPixel = options.quality == Quality::Low ? 2 : 4;
    const int bitsPerSample = options.quality == Quality::Low ? 5 : 8;
    RfbClientPtr client(rfbGetClient(bitsPerSample, 3, clientBytesPerPixel), rfbClientCleanup);
    if (!client) {
        throw std::runtime_error("failed to allocate VNC client");
    }

    context.options = &options;
    context.state = &state;

    rfbClientSetClientData(client.get(), &clientContextTag, &context);
    client->serverHost = strdup(options.host.c_str());
    client->serverPort = options.port;
    client->appData.shareDesktop = options.shared ? TRUE : FALSE;
    client->appData.viewOnly = options.viewOnly ? TRUE : FALSE;
    client->appData.scaleSetting = options.serverScale;
    applyQuality(client.get(), options.quality);
    client->MallocFrameBuffer = allocateFramebuffer;
    client->GotFrameBufferUpdate = framebufferUpdate;
    client->FinishedFrameBufferUpdate = finishedFramebufferUpdate;
    client->GetPassword = getPassword;
    client->GetCredential = getCredential;
    configurePixelFormat(client.get(), options.quality);

    return client;
}

}
