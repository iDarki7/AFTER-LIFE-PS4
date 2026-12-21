#include "engine/input_state.hpp"
#include "engine/software_renderer.hpp"
#include "world/city_world.hpp"

#include <SDL2/SDL.h>

#include <algorithm>
#include <math.h>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr int kOutputWidth = 1280;
constexpr int kOutputHeight = 720;
constexpr int kRenderWidth = 640;
constexpr int kRenderHeight = 360;
constexpr int kRunButton = 19;      // DualShock 4 R2 in OpenOrbis SDL's PS4 map.
constexpr int kInteractButton = 2; // Square: contextual interaction.
constexpr int kMenuButton = 9;      // OPTIONS in the OpenOrbis SDL-PS4 map.

struct FrameInput {
    float moveX = 0.0f;
    float moveY = 0.0f;
    float lookX = 0.0f;
    float lookY = 0.0f;
    bool run = false;
    bool interactPressed = false;
    bool pausePressed = false;
    bool confirmPressed = false;
    bool cancelPressed = false;
    bool menuUpPressed = false;
    bool menuDownPressed = false;
    bool quit = false;
};

void Rect(std::vector<uint32_t>& pixels, int width, int height,
          int x, int y, int w, int h, uint32_t color) {
    const int x0 = std::max(0, x), y0 = std::max(0, y);
    const int x1 = std::min(width, x + w), y1 = std::min(height, y + h);
    for (int py = y0; py < y1; ++py) {
        std::fill(pixels.begin() + static_cast<size_t>(py) * width + x0,
                  pixels.begin() + static_cast<size_t>(py) * width + x1, color);
    }
}

const uint8_t* Glyph(char c) {
    static const uint8_t blank[7] = {};
    static const uint8_t font[40][7] = {
        {14,17,17,31,17,17,17}, {30,17,17,30,17,17,30}, {14,17,16,16,16,17,14},
        {30,17,17,17,17,17,30}, {31,16,16,30,16,16,31}, {31,16,16,30,16,16,16},
        {14,17,16,23,17,17,15}, {17,17,17,31,17,17,17}, {14,4,4,4,4,4,14},
        {7,2,2,2,18,18,12}, {17,18,20,24,20,18,17}, {16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17}, {17,25,21,19,17,17,17}, {14,17,17,17,17,17,14},
        {30,17,17,30,16,16,16}, {14,17,17,17,21,18,13}, {30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30}, {31,4,4,4,4,4,4}, {17,17,17,17,17,17,14},
        {17,17,17,17,17,10,4}, {17,17,17,21,21,21,10}, {17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4}, {31,1,2,4,8,16,31},
        {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
        {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14},
        {14,17,17,15,1,1,14}, {0,4,4,0,4,4,0}, {0,0,0,31,0,0,0},
        {0,0,0,0,0,4,4}, {0,0,4,0,4,0,0}
    };
    if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
    if (c >= 'A' && c <= 'Z') return font[c - 'A'];
    if (c >= '0' && c <= '9') return font[26 + c - '0'];
    if (c == ':') return font[36];
    if (c == '-') return font[37];
    if (c == '.') return font[38];
    if (c == '/') return font[39];
    return blank;
}

void Text(std::vector<uint32_t>& pixels, int width, int height, int x, int y,
          const std::string& value, uint32_t color, int scale = 1) {
    int penX = x;
    for (char c : value) {
        const uint8_t* glyph = Glyph(c);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if ((glyph[row] & (1u << (4 - col))) != 0)
                    Rect(pixels, width, height, penX + col * scale, y + row * scale, scale, scale, color);
            }
        }
        penX += 6 * scale;
    }
}

float Axis(SDL_Joystick* joystick, int axis) {
    if (!joystick || axis >= SDL_JoystickNumAxes(joystick)) return 0.0f;
    float value = static_cast<float>(SDL_JoystickGetAxis(joystick, axis)) / 32767.0f;
    if (fabsf(value) < 0.17f) return 0.0f;
    const float remapped = (fabsf(value) - 0.17f) / 0.83f;
    return copysignf(remapped, value);
}

bool Button(SDL_Joystick* joystick, int button) {
    return joystick && button >= 0 && button < SDL_JoystickNumButtons(joystick) &&
           SDL_JoystickGetButton(joystick, button) != 0;
}

FrameInput ReadInput(SDL_Joystick* joystick, bool& previousInteract) {
    FrameInput input;
    SDL_Event event;
    static bool up = false, down = false, left = false, right = false;
    static bool keyRun = false, keyInteract = false, keyPause = false;
    static bool keyConfirm = false, keyCancel = false;
    static afterlife::ButtonEdge pauseEdge, confirmEdge, cancelEdge, menuUpEdge, menuDownEdge;
    while (SDL_PollEvent(&event) != 0) {
        if (event.type == SDL_QUIT) input.quit = true;
        if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
            const bool pressed = event.type == SDL_KEYDOWN;
            switch (event.key.keysym.sym) {
                case SDLK_ESCAPE: input.quit = pressed; break;
                case SDLK_w: case SDLK_UP: up = pressed; break;
                case SDLK_s: case SDLK_DOWN: down = pressed; break;
                case SDLK_a: case SDLK_LEFT: left = pressed; break;
                case SDLK_d: case SDLK_RIGHT: right = pressed; break;
                case SDLK_LSHIFT: case SDLK_RSHIFT: keyRun = pressed; break;
                case SDLK_e: keyInteract = pressed; break;
                case SDLK_p: keyPause = pressed; break;
                case SDLK_RETURN: case SDLK_SPACE: keyConfirm = pressed; break;
                case SDLK_BACKSPACE: keyCancel = pressed; break;
                default: break;
            }
        }
    }
    SDL_JoystickUpdate();
    input.moveX = Axis(joystick, 0) + (right ? 1.0f : 0.0f) - (left ? 1.0f : 0.0f);
    input.moveY = -Axis(joystick, 1) + (up ? 1.0f : 0.0f) - (down ? 1.0f : 0.0f);
    input.lookX = Axis(joystick, 4);
    input.lookY = Axis(joystick, 5);

    const bool interactNow = Button(joystick, kInteractButton) || keyInteract;
    input.interactPressed = interactNow && !previousInteract;
    previousInteract = interactNow;
    input.run = Button(joystick, kRunButton) || Button(joystick, 12) || keyRun;

    // OpenOrbis SDL-PS4 maps OPTIONS to joystick button 9. It used to be treated
    // as an immediate quit, sending a held button straight into teardown. Use a
    // rising edge for pause/menu instead; only the development keyboard Escape
    // path requests shutdown.
    const bool pauseNow = Button(joystick, kMenuButton) || keyPause;
    const bool confirmNow = Button(joystick, 0) || keyConfirm;
    const bool cancelNow = Button(joystick, 1) || keyCancel;
    const bool menuUpNow = Button(joystick, 13) || up;
    const bool menuDownNow = Button(joystick, 14) || down;
    input.pausePressed = pauseEdge.Pressed(pauseNow);
    input.confirmPressed = confirmEdge.Pressed(confirmNow);
    input.cancelPressed = cancelEdge.Pressed(cancelNow);
    input.menuUpPressed = menuUpEdge.Pressed(menuUpNow);
    input.menuDownPressed = menuDownEdge.Pressed(menuDownNow);

    const float magnitude = sqrtf(input.moveX * input.moveX + input.moveY * input.moveY);
    if (magnitude > 1.0f) { input.moveX /= magnitude; input.moveY /= magnitude; }
    return input;
}

void DrawHud(afterlife::SoftwareRenderer& renderer, const afterlife::Player& player,
             const afterlife::CityWorld& world, const afterlife::Interactable* nearby,
             const std::string& message, float fps) {
    std::vector<uint32_t>& pixels = renderer.MutablePixels();
    Rect(pixels, renderer.Width(), renderer.Height(), 10, 10, 332, 56, 0xd9151b22u);
    Text(pixels, renderer.Width(), renderer.Height(), 18, 17, "AFTER LIFE  CITY OF SHADOWS", 0xffe5d2b4u, 1);
    Text(pixels, renderer.Width(), renderer.Height(), 18, 32, "LS MOVE  RS LOOK  R2 RUN", 0xffd5dde1u, 1);
    Text(pixels, renderer.Width(), renderer.Height(), 18, 44, "OPTIONS MENU", 0xffd5dde1u, 1);

    char fpsText[32];
    std::snprintf(fpsText, sizeof(fpsText), "FPS %02d", static_cast<int>(fps + 0.5f));
    Rect(pixels, renderer.Width(), renderer.Height(), renderer.Width() - 86, 12, 76, 22, 0xc9151b22u);
    Text(pixels, renderer.Width(), renderer.Height(), renderer.Width() - 78, 19, fpsText, 0xffe5d2b4u, 1);

    if (nearby) {
        Rect(pixels, renderer.Width(), renderer.Height(), 10, renderer.Height() - 42, 310, 30, 0xe0151b22u);
        Text(pixels, renderer.Width(), renderer.Height(), 18, renderer.Height() - 32, nearby->label, 0xffffd38eu, 1);
    } else if (!message.empty()) {
        Rect(pixels, renderer.Width(), renderer.Height(), 10, renderer.Height() - 42, 310, 30, 0xe0151b22u);
        Text(pixels, renderer.Width(), renderer.Height(), 18, renderer.Height() - 32, message, 0xffffd38eu, 1);
    }
    Text(pixels, renderer.Width(), renderer.Height(), 10, renderer.Height() - 10, world.SceneName(), 0xffe0e5e6u, 1);
    (void)player;
}

void DrawPauseMenu(afterlife::SoftwareRenderer& renderer, int selection) {
    std::vector<uint32_t>& pixels = renderer.MutablePixels();
    const int width = renderer.Width();
    const int height = renderer.Height();
    const int panelX = (width - 250) / 2;
    const int panelY = (height - 116) / 2;
    Rect(pixels, width, height, panelX, panelY, 250, 116, 0xff172029u);
    Rect(pixels, width, height, panelX, panelY, 250, 3, 0xffc49a68u);
    Text(pixels, width, height, panelX + 18, panelY + 17, "PAUSED", 0xfff2dec2u, 2);
    Text(pixels, width, height, panelX + 18, panelY + 48, "OPTIONS MENU", 0xffc9d3d9u, 1);
    const int firstY = panelY + 70;
    const int secondY = panelY + 90;
    if (selection == 0) Rect(pixels, width, height, panelX + 12, firstY - 3, 3, 12, 0xffffd38eu);
    else Rect(pixels, width, height, panelX + 12, secondY - 3, 3, 12, 0xffffd38eu);
    Text(pixels, width, height, panelX + 22, firstY, "RESUME", 0xfff2dec2u, 1);
    Text(pixels, width, height, panelX + 22, secondY, "RESTART DISTRICT", 0xfff2dec2u, 1);
}

}  // namespace

int main(int, char**) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_JoystickEventState(SDL_ENABLE);
    SDL_Joystick* controller = SDL_NumJoysticks() > 0 ? SDL_JoystickOpen(0) : nullptr;

    SDL_Window* window = SDL_CreateWindow("AFTER LIFE: CITY OF SHADOWS",
        SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, kOutputWidth, kOutputHeight, 0);
    if (!window) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        if (controller) SDL_JoystickClose(controller);
        SDL_Quit();
        return 2;
    }
    SDL_Surface* display = SDL_GetWindowSurface(window);
    SDL_Surface* frame = SDL_CreateRGBSurfaceWithFormat(0, kRenderWidth, kRenderHeight, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!display || !frame) {
        std::fprintf(stderr, "SDL surface creation failed: %s\n", SDL_GetError());
        if (frame) SDL_FreeSurface(frame);
        SDL_DestroyWindow(window);
        if (controller) SDL_JoystickClose(controller);
        SDL_Quit();
        return 3;
    }

    afterlife::SoftwareRenderer renderer(kRenderWidth, kRenderHeight);
    const bool loaded = renderer.LoadTextures("/app0/assets/textures") || renderer.LoadTextures("assets/textures");
    if (!loaded) {
        std::fprintf(stderr, "Could not load city materials from /app0/assets/textures.\n");
        SDL_FreeSurface(frame);
        SDL_DestroyWindow(window);
        if (controller) SDL_JoystickClose(controller);
        SDL_Quit();
        return 4;
    }

    afterlife::CityWorld world;
    afterlife::Player player;
    float cameraYaw = 0.0f;
    float cameraPitch = 0.12f;
    float smoothX = player.position.x;
    float smoothZ = player.position.z;
    bool previousInteract = false;
    Uint32 previousTicks = SDL_GetTicks();
    Uint32 fpsStart = previousTicks;
    unsigned fpsFrames = 0;
    float shownFps = 0.0f;
    std::string message;
    Uint32 messageUntil = 0;

    bool paused = false;
    int pauseSelection = 0;
    Uint32 diagnosticsStart = previousTicks;
    uint64_t updateMilliseconds = 0;
    uint64_t renderMilliseconds = 0;
    uint64_t presentMilliseconds = 0;
    uint64_t diagnosticsFrames = 0;
    uint64_t lastSubmitted = 0;
    uint64_t lastRasterized = 0;

    while (true) {
        const Uint32 frameStarted = SDL_GetTicks();
        FrameInput input = ReadInput(controller, previousInteract);
        if (input.quit) break;
        const Uint32 now = SDL_GetTicks();
        float dt = static_cast<float>(now - previousTicks) / 1000.0f;
        previousTicks = now;
        dt = std::min(dt, 0.08f);

        if (input.pausePressed) paused = !paused;
        if (paused) {
            if (input.menuUpPressed || input.menuDownPressed)
                pauseSelection = 1 - pauseSelection;
            if (input.cancelPressed || (input.confirmPressed && pauseSelection == 0)) {
                paused = false;
            } else if (input.confirmPressed && pauseSelection == 1) {
                world.Build();
                player = afterlife::Player{};
                cameraYaw = 0.0f;
                cameraPitch = 0.12f;
                smoothX = player.position.x;
                smoothZ = player.position.z;
                message = "DISTRICT RESTARTED";
                messageUntil = now + 1800;
                paused = false;
            }
        }

        const Uint32 updateStarted = SDL_GetTicks();
        if (!paused) {
            cameraYaw += input.lookX * dt * 1.9f;
            cameraPitch = afterlife::Clamp(cameraPitch - input.lookY * dt * 0.9f, -0.08f, 0.42f);
            const float forwardX = sinf(cameraYaw), forwardZ = -cosf(cameraYaw);
            const float rightX = cosf(cameraYaw), rightZ = sinf(cameraYaw);
            float moveX = rightX * input.moveX + forwardX * input.moveY;
            float moveZ = rightZ * input.moveX + forwardZ * input.moveY;
            const float moveAmount = sqrtf(moveX * moveX + moveZ * moveZ);
            if (moveAmount > 1.0f) { moveX /= moveAmount; moveZ /= moveAmount; }
            const float speed = input.run ? 4.25f : 2.35f;
            player.speed = moveAmount * speed;
            world.MovePlayer(player, {moveX * player.speed * dt, 0.0f, moveZ * player.speed * dt});
            if (moveAmount > 0.08f) player.yaw = atan2f(moveX, -moveZ);
            if (player.speed > 0.05f) player.gait += dt * (input.run ? 10.5f : 7.0f);

            const float follow = 1.0f - expf(-7.5f * dt);
            smoothX = afterlife::Lerp(smoothX, player.position.x, follow);
            smoothZ = afterlife::Lerp(smoothZ, player.position.z, follow);
        } else {
            player.speed = 0.0f;
        }

        afterlife::Camera camera = afterlife::FollowCamera(player, cameraYaw, cameraPitch, smoothX, smoothZ);
        std::vector<const afterlife::Mesh*> meshes = world.VisibleMeshes(camera.position, camera.forward);
        afterlife::Mesh playerMesh = world.BuildPlayerMesh(player);
        meshes.push_back(&playerMesh);

        const afterlife::Interactable* nearby = world.NearestInteractable(player.position);
        if (!paused && input.interactPressed && nearby) {
            if (world.Activate(nearby, player)) {
                cameraYaw = player.yaw;
                smoothX = player.position.x;
                smoothZ = player.position.z;
                message = world.IsInside() ? "APARTMENT INTERIOR" : "BACK ON THE STREET";
                messageUntil = now + 1800;
            } else {
                message = "BUS ROUTE 04 - RIVERSIDE / OLD SOUQ";
                messageUntil = now + 2400;
            }
        }
        updateMilliseconds += SDL_GetTicks() - updateStarted;

        const Uint32 renderStarted = SDL_GetTicks();
        renderer.Render(meshes, camera);
        renderMilliseconds += SDL_GetTicks() - renderStarted;
        lastSubmitted = renderer.TrianglesSubmitted();
        lastRasterized = renderer.TrianglesRasterized();

        if (now < messageUntil) DrawHud(renderer, player, world, nullptr, message, shownFps);
        else DrawHud(renderer, player, world, nearby, "", shownFps);
        if (paused) DrawPauseMenu(renderer, pauseSelection);

        const Uint32 presentStarted = SDL_GetTicks();
        if (SDL_MUSTLOCK(frame)) SDL_LockSurface(frame);
        std::memcpy(frame->pixels, renderer.Pixels().data(), renderer.Pixels().size() * sizeof(uint32_t));
        if (SDL_MUSTLOCK(frame)) SDL_UnlockSurface(frame);
        display = SDL_GetWindowSurface(window);
        if (display) {
            SDL_BlitScaled(frame, nullptr, display, nullptr);
            SDL_UpdateWindowSurface(window);
        }
        presentMilliseconds += SDL_GetTicks() - presentStarted;

        ++fpsFrames;
        ++diagnosticsFrames;
        const Uint32 completed = SDL_GetTicks();
        if (completed - fpsStart >= 1000) {
            shownFps = static_cast<float>(fpsFrames) * 1000.0f / static_cast<float>(completed - fpsStart);
            fpsFrames = 0;
            fpsStart = completed;
        }
        if (completed - diagnosticsStart >= 3000) {
            const float frames = static_cast<float>(diagnosticsFrames);
            std::fprintf(stderr,
                "[AFTER-LIFE PERF] fps=%.1f update_ms=%.2f cpu_render_ms=%.2f present_ms=%.2f triangles=%llu/%llu paused=%d\n",
                shownFps, static_cast<float>(updateMilliseconds) / frames,
                static_cast<float>(renderMilliseconds) / frames,
                static_cast<float>(presentMilliseconds) / frames,
                static_cast<unsigned long long>(lastSubmitted),
                static_cast<unsigned long long>(lastRasterized), paused ? 1 : 0);
            diagnosticsStart = completed;
            updateMilliseconds = 0;
            renderMilliseconds = 0;
            presentMilliseconds = 0;
            diagnosticsFrames = 0;
        }

        const Uint32 frameElapsed = SDL_GetTicks() - frameStarted;
        if (frameElapsed < 33) SDL_Delay(33 - frameElapsed);
    }

    SDL_FreeSurface(frame);
    SDL_DestroyWindow(window);
    if (controller) SDL_JoystickClose(controller);
    SDL_Quit();
    return 0;
}
