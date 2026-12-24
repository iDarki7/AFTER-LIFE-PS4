#include "engine/input_state.hpp"
#include "engine/piglet_renderer.hpp"
#include "engine/software_renderer.hpp"
#include "world/city_world.hpp"
#include "world/vehicle_system.hpp"

#include <SDL2/SDL.h>

#ifdef AFTERLIFE_CONTROLLER_DIAGNOSTICS
#include <orbis/Pad.h>
#endif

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

constexpr uint32_t kUiPanel = 0xff121314u;
constexpr uint32_t kUiCard = 0xff181818u;
constexpr uint32_t kUiAccent = 0xff0070d1u;
constexpr uint32_t kUiPrimaryText = 0xffffffffu;
constexpr uint32_t kUiSecondaryText = 0xffccccccu;
constexpr uint32_t kUiWarmIdentity = 0xffe5d2b4u;

double PerformanceMilliseconds() {
    static const Uint64 frequency = SDL_GetPerformanceFrequency();
    if (frequency == 0) return static_cast<double>(SDL_GetTicks());
    return static_cast<double>(SDL_GetPerformanceCounter()) * 1000.0 / static_cast<double>(frequency);
}

struct FrameInput {
    float moveX = 0.0f;
    float moveY = 0.0f;
    float lookX = 0.0f;
    float lookY = 0.0f;
    bool run = false;
    bool brake = false;
    bool interactPressed = false;
    bool pausePressed = false;
    bool confirmPressed = false;
    bool cancelPressed = false;
    bool menuUpPressed = false;
    bool menuDownPressed = false;
    bool quit = false;
#ifdef AFTERLIFE_CONTROLLER_DIAGNOSTICS
    int padHandle = -1;
    OrbisPadData padData{};
    int padReadResult = -1;
#endif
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
    static afterlife::KeyboardState keys;
    static afterlife::ButtonEdge pauseEdge, confirmEdge, cancelEdge, menuUpEdge, menuDownEdge;
    while (SDL_PollEvent(&event) != 0) {
        if (event.type == SDL_QUIT) input.quit = true;
        if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_FOCUS_LOST)
            keys.Clear();
        if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
            const bool pressed = event.type == SDL_KEYDOWN;
            switch (event.key.keysym.sym) {
                case SDLK_ESCAPE: input.quit = pressed; break;
                case SDLK_w: case SDLK_UP: keys.up = pressed; break;
                case SDLK_s: case SDLK_DOWN: keys.down = pressed; break;
                case SDLK_a: case SDLK_LEFT: keys.left = pressed; break;
                case SDLK_d: case SDLK_RIGHT: keys.right = pressed; break;
                case SDLK_LSHIFT: case SDLK_RSHIFT: keys.run = pressed; break;
                case SDLK_SPACE: keys.brake = pressed; break;
                case SDLK_e: keys.interact = pressed; break;
                case SDLK_p: keys.pause = pressed; break;
                case SDLK_RETURN: keys.confirm = pressed; break;
                case SDLK_BACKSPACE: keys.cancel = pressed; break;
                default: break;
            }
        }
    }
    SDL_JoystickUpdate();
#ifdef AFTERLIFE_CONTROLLER_DIAGNOSTICS
    if (joystick) {
        // SDL-PS4 v1.0's PS4 joystick backend sets instance_id to the handle
        // returned by scePadGetHandle(). It is therefore the correct ScePad
        // handle for this pinned backend, not a generic SDL ID on other ports.
        input.padHandle = static_cast<int>(SDL_JoystickInstanceID(joystick));
        if (input.padHandle > 0)
            input.padReadResult = scePadReadState(input.padHandle, &input.padData);
    }
#endif
    input.moveX = Axis(joystick, 0) + (keys.right ? 1.0f : 0.0f) - (keys.left ? 1.0f : 0.0f);
    input.moveY = -Axis(joystick, 1) + (keys.up ? 1.0f : 0.0f) - (keys.down ? 1.0f : 0.0f);
    input.lookX = Axis(joystick, 4);
    input.lookY = Axis(joystick, 5);

    const bool interactNow = Button(joystick, kInteractButton) || keys.interact;
    input.interactPressed = interactNow && !previousInteract;
    previousInteract = interactNow;
    input.run = Button(joystick, kRunButton) || Button(joystick, 12) || keys.run;
    input.brake = Button(joystick, 18) || keys.brake;

    // OpenOrbis SDL-PS4 maps OPTIONS to joystick button 9. It used to be treated
    // as an immediate quit, sending a held button straight into teardown. Use a
    // rising edge for pause/menu instead; only the development keyboard Escape
    // path requests shutdown.
    const bool pauseNow = Button(joystick, kMenuButton) || keys.pause;
    const bool confirmNow = Button(joystick, 0) || keys.confirm;
    const bool cancelNow = Button(joystick, 1) || keys.cancel;
    const bool menuUpNow = Button(joystick, 13) || keys.up;
    const bool menuDownNow = Button(joystick, 14) || keys.down;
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
             const std::string& message, float fps, const char* rendererStatus,
             const char* performanceText) {
    std::vector<uint32_t>& pixels = renderer.MutablePixels();
    const int width = renderer.Width();
    const int height = renderer.Height();

    // Compact pixel-art panels keep the world legible; blue marks focus/status.
    Rect(pixels, width, height, 10, 10, 332, 56, kUiPanel);
    Rect(pixels, width, height, 10, 10, 3, 56, kUiAccent);
    Text(pixels, width, height, 20, 17, "AFTER LIFE  CITY OF SHADOWS", kUiWarmIdentity, 1);
    Text(pixels, width, height, 20, 32, "LS MOVE  RS LOOK  R2 RUN", kUiPrimaryText, 1);
    Text(pixels, width, height, 20, 44, "OPTIONS MENU", kUiSecondaryText, 1);

    char fpsText[32];
    std::snprintf(fpsText, sizeof(fpsText), "FPS %02d", static_cast<int>(fps + 0.5f));
    Rect(pixels, width, height, width - 142, 10, 132, 42, kUiPanel);
    Rect(pixels, width, height, width - 142, 10, 3, 42, kUiAccent);
    Text(pixels, width, height, width - 134, 16, fpsText, kUiPrimaryText, 1);
    Text(pixels, width, height, width - 134, 32, performanceText, kUiSecondaryText, 1);

    const std::string& prompt = nearby ? nearby->label : message;
    if (!prompt.empty()) {
        Rect(pixels, width, height, 10, height - 42, 310, 30, kUiPanel);
        Rect(pixels, width, height, 10, height - 42, 3, 30, kUiAccent);
        Text(pixels, width, height, 20, height - 32, prompt, kUiPrimaryText, 1);
    }
    Text(pixels, width, height, 10, height - 10, world.SceneName(), kUiSecondaryText, 1);
    Text(pixels, width, height, width - 96, height - 10, rendererStatus, kUiSecondaryText, 1);
    (void)player;
}

#ifdef AFTERLIFE_CONTROLLER_DIAGNOSTICS
void DrawControllerDiagnostics(afterlife::SoftwareRenderer& renderer, SDL_Joystick* joystick,
                               const FrameInput& input, float cameraYaw,
                               float worldDirectionX, float worldDirectionZ) {
    std::vector<uint32_t>& pixels = renderer.MutablePixels();
    const int width = renderer.Width();
    const int height = renderer.Height();
    const int panelX = 10;
    const int panelY = 72;
    const int panelWidth = width - 20;
    const int contentWidth = panelWidth - 20;
    const int axisCount = joystick ? SDL_JoystickNumAxes(joystick) : 0;
    const int buttonCount = joystick ? SDL_JoystickNumButtons(joystick) : 0;
    const int axisCellWidth = 96;
    const int buttonCellWidth = 56;
    const int axisColumns = std::max(1, contentWidth / axisCellWidth);
    const int buttonColumns = std::max(1, contentWidth / buttonCellWidth);
    const int axisRows = axisCount > 0 ? (axisCount + axisColumns - 1) / axisColumns : 1;
    const int buttonRows = buttonCount > 0 ? (buttonCount + buttonColumns - 1) / buttonColumns : 1;
    const int axisTop = panelY + 58;
    const int buttonsLabelY = axisTop + axisRows * 10 + 2;
    const int buttonsTop = buttonsLabelY + 10;
    const int mappedTop = buttonsTop + buttonRows * 10 + 2;
    const int panelHeight = mappedTop - panelY + 22;

    Rect(pixels, width, height, panelX, panelY, panelWidth, panelHeight, kUiPanel);
    Rect(pixels, width, height, panelX, panelY, 3, panelHeight, kUiAccent);

    char line[112];
    Text(pixels, width, height, panelX + 10, panelY + 6,
         "RAW SDL INPUT - INDEXED, NOT MAPPED", kUiPrimaryText, 1);
    std::snprintf(line, sizeof(line), "HANDLE %d  AXES %d  BUTTONS %d  HATS %d",
                  input.padHandle, axisCount, buttonCount,
                  joystick ? SDL_JoystickNumHats(joystick) : 0);
    Text(pixels, width, height, panelX + 10, panelY + 16, line, kUiSecondaryText, 1);
    std::snprintf(line, sizeof(line), "SCEPAD RESULT %d  CONNECTED %d",
                  input.padReadResult, input.padReadResult == 0 && input.padData.connected ? 1 : 0);
    Text(pixels, width, height, panelX + 10, panelY + 26, line, kUiSecondaryText, 1);
    if (input.padReadResult == 0 && input.padData.connected) {
        std::snprintf(line, sizeof(line), "PAD LS %03u %03u RS %03u %03u TRIG %03u %03u",
                      static_cast<unsigned>(input.padData.leftStick.x),
                      static_cast<unsigned>(input.padData.leftStick.y),
                      static_cast<unsigned>(input.padData.rightStick.x),
                      static_cast<unsigned>(input.padData.rightStick.y),
                      static_cast<unsigned>(input.padData.analogButtons.l2),
                      static_cast<unsigned>(input.padData.analogButtons.r2));
        Text(pixels, width, height, panelX + 10, panelY + 36, line, kUiPrimaryText, 1);
    } else {
        Text(pixels, width, height, panelX + 10, panelY + 36,
             "SCEPAD UNAVAILABLE - SDL VALUES BELOW ARE RAW", kUiSecondaryText, 1);
    }

    Text(pixels, width, height, panelX + 10, panelY + 48, "SDL AXES RAW SIGNED", kUiPrimaryText, 1);
    for (int axis = 0; axis < axisCount; ++axis) {
        const int column = axis % axisColumns;
        const int row = axis / axisColumns;
        std::snprintf(line, sizeof(line), "A%d %d", axis, SDL_JoystickGetAxis(joystick, axis));
        Text(pixels, width, height, panelX + 10 + column * axisCellWidth,
             axisTop + row * 10, line, kUiSecondaryText, 1);
    }

    Text(pixels, width, height, panelX + 10, buttonsLabelY, "SDL BUTTONS 0 RELEASED 1 PRESSED", kUiPrimaryText, 1);
    for (int button = 0; button < buttonCount; ++button) {
        const int column = button % buttonColumns;
        const int row = button / buttonColumns;
        std::snprintf(line, sizeof(line), "B%d %d", button,
                      SDL_JoystickGetButton(joystick, button) ? 1 : 0);
        Text(pixels, width, height, panelX + 10 + column * buttonCellWidth,
             buttonsTop + row * 10, line, kUiSecondaryText, 1);
    }

    std::snprintf(line, sizeof(line), "GAME MOVE %0.2f %0.2f LOOK %0.2f %0.2f",
                  input.moveX, input.moveY, input.lookX, input.lookY);
    Text(pixels, width, height, panelX + 10, mappedTop, line, kUiPrimaryText, 1);
    std::snprintf(line, sizeof(line), "WORLD DIR X %0.2f Z %0.2f CAMERA YAW %0.2f",
                  worldDirectionX, worldDirectionZ, cameraYaw);
    Text(pixels, width, height, panelX + 10, mappedTop + 10, line, kUiSecondaryText, 1);
}
#endif

void DrawPauseMenu(afterlife::SoftwareRenderer& renderer, int selection) {
    std::vector<uint32_t>& pixels = renderer.MutablePixels();
    const int width = renderer.Width();
    const int height = renderer.Height();
    const int panelWidth = 270;
    const int panelHeight = 150;
    const int panelX = (width - panelWidth) / 2;
    const int panelY = (height - panelHeight) / 2;

    Rect(pixels, width, height, panelX, panelY, panelWidth, panelHeight, kUiPanel);
    Rect(pixels, width, height, panelX, panelY, panelWidth, 3, kUiAccent);
    Text(pixels, width, height, panelX + 18, panelY + 14, "PAUSED", kUiPrimaryText, 2);
    Text(pixels, width, height, panelX + 18, panelY + 34, "OPTIONS MENU", kUiSecondaryText, 1);

    const int rowX = panelX + 12;
    const int rowWidth = panelWidth - 24;
    const int firstY = panelY + 59;
    const int secondY = panelY + 83;
    const int rowHeight = 19;
    const bool resumeSelected = selection == 0;
    Rect(pixels, width, height, rowX, firstY, rowWidth, rowHeight,
         resumeSelected ? kUiAccent : kUiCard);
    Rect(pixels, width, height, rowX, secondY, rowWidth, rowHeight,
         resumeSelected ? kUiCard : kUiAccent);
    Text(pixels, width, height, rowX + 10, firstY + 6, "RESUME",
         resumeSelected ? kUiPrimaryText : kUiSecondaryText, 1);
    Text(pixels, width, height, rowX + 10, secondY + 6, "RESTART DISTRICT",
         resumeSelected ? kUiSecondaryText : kUiPrimaryText, 1);
    Text(pixels, width, height, panelX + 18, panelY + 122,
         "UP DOWN SELECT  X OK  O BACK", kUiSecondaryText, 1);
}
}  // namespace

int main(int, char**) {
    if (SDL_Init(SDL_INIT_JOYSTICK) != 0) {
        std::fprintf(stderr, "SDL joystick init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_JoystickEventState(SDL_ENABLE);
    SDL_Joystick* controller = SDL_NumJoysticks() > 0 ? SDL_JoystickOpen(0) : nullptr;

    afterlife::SoftwareRenderer renderer(kRenderWidth, kRenderHeight);
    const bool loaded = renderer.LoadTextures("/app0/assets/textures") || renderer.LoadTextures("assets/textures");
    if (!loaded) {
        std::fprintf(stderr, "Could not load city materials from /app0/assets/textures.\n");
        if (controller) SDL_JoystickClose(controller);
        SDL_Quit();
        return 4;
    }

    afterlife::CityWorld world;
    afterlife::Player player;
    afterlife::VehicleSystem vehicles;
    afterlife::PigletRenderer gpuRenderer;
    bool useGpuRenderer = gpuRenderer.Initialize(kOutputWidth, kOutputHeight, renderer);
    if (useGpuRenderer && !gpuRenderer.CacheStaticMeshes(world.StaticMeshes())) {
        std::fprintf(stderr, "Static GPU cache failed; using software fallback: %s\n",
                     gpuRenderer.FailureReason());
        gpuRenderer.Shutdown();
        useGpuRenderer = false;
    }
    SDL_Window* window = nullptr;
    SDL_Surface* display = nullptr;
    SDL_Surface* frame = nullptr;
    auto createSoftwareDisplay = [&]() -> bool {
        if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0 && SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
            std::fprintf(stderr, "SDL video init failed: %s\n", SDL_GetError());
            return false;
        }
        window = SDL_CreateWindow("AFTER LIFE: CITY OF SHADOWS",
            SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, kOutputWidth, kOutputHeight, 0);
        if (!window) {
            std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
            return false;
        }
        display = SDL_GetWindowSurface(window);
        frame = SDL_CreateRGBSurfaceWithFormat(0, kRenderWidth, kRenderHeight, 32, SDL_PIXELFORMAT_ARGB8888);
        if (!display || !frame) {
            std::fprintf(stderr, "SDL software surface creation failed: %s\n", SDL_GetError());
            return false;
        }
        return true;
    };
    if (!useGpuRenderer) {
        std::fprintf(stderr, "Using software renderer fallback: %s\n", gpuRenderer.FailureReason());
        if (!createSoftwareDisplay()) {
            if (frame) SDL_FreeSurface(frame);
            if (window) SDL_DestroyWindow(window);
            if (controller) SDL_JoystickClose(controller);
            SDL_Quit();
            return 3;
        }
    } else {
        std::fprintf(stderr, "Piglet GPU renderer initialized for AFTER LIFE.\n");
    }

    const size_t softwareFramebufferBytes = static_cast<size_t>(renderer.Width()) * renderer.Height() *
                                            (sizeof(uint32_t) + sizeof(float));
    std::fprintf(stderr,
        "[AFTER-LIFE MEMORY EST] world_triangles=%zu world_geometry_bytes=%zu vehicle_geometry_bytes=%zu "
        "cpu_textures_bytes=%zu software_color_depth_bytes=%zu gpu_material_textures_est=%zu "
        "gpu_static_cache_bytes=%llu gpu_static_upload_ms=%.2f gpu_timer_ext=%d\n",
        world.StaticTriangleCount(), world.GeometryStorageBytes(), vehicles.GeometryStorageBytes(),
        renderer.TextureBytes(), softwareFramebufferBytes, renderer.TextureBytes(),
        static_cast<unsigned long long>(gpuRenderer.StaticCacheBytes()), gpuRenderer.StaticUploadMs(),
        useGpuRenderer && gpuRenderer.GpuTimerAvailable() ? 1 : 0);
    float vehicleCameraOrbit = 0.0f;
    float cameraYaw = 0.0f;
    float cameraPitch = 0.12f;
    float smoothX = player.position.x;
    float smoothZ = player.position.z;
    bool previousInteract = false;
    Uint32 previousTicks = SDL_GetTicks();
    Uint32 fpsStart = previousTicks;
    unsigned fpsFrames = 0;
    float shownFps = 0.0f;
    float hudCpuMs = 0.0f;
    float hudGpuMs = -1.0f;
    Uint32 hudPerfStart = previousTicks;
    std::string message;
    Uint32 messageUntil = 0;

    bool paused = false;
    int pauseSelection = 0;
    Uint32 diagnosticsStart = previousTicks;
    double updateMilliseconds = 0.0;
    double sceneBuildMilliseconds = 0.0;
    double renderSubmitMilliseconds = 0.0;
    double uiMilliseconds = 0.0;
    double presentMilliseconds = 0.0;
    double totalFrameMilliseconds = 0.0;
    double gpuBatchCpuMilliseconds = 0.0;
    double gpuSubmitCpuMilliseconds = 0.0;
    double overlayUploadMilliseconds = 0.0;
    uint64_t dynamicUploadBytes = 0;
    uint64_t overlayUploadBytes = 0;
    uint64_t gpuDrawCalls = 0;
    double lastGpuExecutionMs = -1.0;
    uint64_t diagnosticsFrames = 0;
    uint64_t lastSubmitted = 0;
    uint64_t lastRasterized = 0;
    // Persistent storage keeps the player mesh alive until both renderer paths finish
    // the frame and reuses its triangle-vector capacity across animation updates.
    afterlife::Mesh playerMesh;
#ifdef AFTERLIFE_CONTROLLER_DIAGNOSTICS
    float diagnosticWorldDirectionX = 0.0f;
    float diagnosticWorldDirectionZ = 0.0f;
#endif

    while (true) {
        const double frameProfileStart = PerformanceMilliseconds();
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
                if (useGpuRenderer && !gpuRenderer.CacheStaticMeshes(world.StaticMeshes())) {
                    std::fprintf(stderr, "Static city cache refresh failed; switching to software fallback: %s\n",
                                 gpuRenderer.FailureReason());
                    gpuRenderer.Shutdown();
                    useGpuRenderer = false;
                    if (!createSoftwareDisplay()) break;
                }
                player = afterlife::Player{};
                vehicles.Reset();
                vehicleCameraOrbit = 0.0f;
                cameraYaw = 0.0f;
                cameraPitch = 0.12f;
                smoothX = player.position.x;
                smoothZ = player.position.z;
                message = "DISTRICT RESTARTED";
                messageUntil = now + 1800;
                paused = false;
            }
        }

        const double updateStarted = PerformanceMilliseconds();
#ifdef AFTERLIFE_CONTROLLER_DIAGNOSTICS
        diagnosticWorldDirectionX = 0.0f;
        diagnosticWorldDirectionZ = 0.0f;
#endif
        if (!paused) {
            cameraPitch = afterlife::Clamp(cameraPitch - input.lookY * dt * 0.9f, -0.08f, 0.42f);
            if (vehicles.ActiveVehicleIndex() >= 0) {
                vehicleCameraOrbit += input.lookX * dt * 1.9f;
                const float throttle = input.run ? 1.0f : input.moveY;
                vehicles.Update(world, player, throttle, input.moveX, input.brake, dt);
                const float targetYaw = vehicles.GetVehicle(static_cast<size_t>(vehicles.ActiveVehicleIndex())).yaw + vehicleCameraOrbit;
                const float yawDelta = atan2f(sinf(targetYaw - cameraYaw), cosf(targetYaw - cameraYaw));
                cameraYaw += yawDelta * (1.0f - expf(-5.0f * dt));
            } else {
                cameraYaw += input.lookX * dt * 1.9f;
                const afterlife::Vec3 movement = afterlife::CameraRelativeMove(
                    cameraYaw, input.moveX, input.moveY);
                const float moveX = movement.x;
                const float moveZ = movement.z;
                const float moveAmount = sqrtf(moveX * moveX + moveZ * moveZ);
#ifdef AFTERLIFE_CONTROLLER_DIAGNOSTICS
                diagnosticWorldDirectionX = moveX;
                diagnosticWorldDirectionZ = moveZ;
#endif
                const float speed = input.run ? 4.25f : 2.35f;
                player.speed = moveAmount * speed;
                world.MovePlayer(player, {moveX * player.speed * dt, 0.0f, moveZ * player.speed * dt});
                if (moveAmount > 0.08f) player.yaw = afterlife::YawFromDirection(moveX, moveZ);
                if (player.speed > 0.05f) player.gait += dt * (input.run ? 10.5f : 7.0f);
            }
            const float follow = 1.0f - expf(-7.5f * dt);
            smoothX = afterlife::Lerp(smoothX, player.position.x, follow);
            smoothZ = afterlife::Lerp(smoothZ, player.position.z, follow);
        } else {
            player.speed = 0.0f;
        }

        const int nearbyVehicleBeforeInteraction = vehicles.NearbyVehicle(player.position);
        const afterlife::Interactable* nearby = world.NearestInteractable(player.position);
        if (!paused && input.interactPressed) {
            if (vehicles.ActiveVehicleIndex() >= 0) {
                if (vehicles.TryExit(player, world)) {
                    vehicleCameraOrbit = 0.0f;
                    cameraYaw = player.yaw;
                    smoothX = player.position.x;
                    smoothZ = player.position.z;
                    message = "EXITED VEHICLE";
                    messageUntil = now + 1600;
                } else {
                    message = "BLOCKED - CANNOT EXIT HERE";
                    messageUntil = now + 1600;
                }
            } else if (nearbyVehicleBeforeInteraction >= 0 && vehicles.TryEnterNearest(player, world)) {
                const afterlife::Vehicle& vehicle = vehicles.GetVehicle(
                    static_cast<size_t>(vehicles.ActiveVehicleIndex()));
                vehicleCameraOrbit = 0.0f;
                cameraYaw = vehicle.yaw;
                smoothX = player.position.x;
                smoothZ = player.position.z;
                message = vehicle.kind == afterlife::VehicleKind::Car ? "DRIVING CAR - R2 ACCELERATE" : "RIDING BIKE - R2 ACCELERATE";
                messageUntil = now + 2000;
            } else if (nearby) {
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
        }

        updateMilliseconds += PerformanceMilliseconds() - updateStarted;
        const double sceneBuildStarted = PerformanceMilliseconds();
        afterlife::Camera camera = afterlife::FollowCamera(player, cameraYaw, cameraPitch, smoothX, smoothZ);
        std::vector<const afterlife::Mesh*> meshes;
        if (useGpuRenderer && !world.IsInside()) meshes = world.StaticMeshes();
        else meshes = world.VisibleMeshes(camera.position, camera.forward);
        afterlife::Player renderPlayer = player;
        afterlife::PlayerPose playerPose = afterlife::PlayerPose::Standing;
        if (vehicles.ActiveVehicleIndex() >= 0) {
            const afterlife::Vehicle& vehicle = vehicles.GetVehicle(
                static_cast<size_t>(vehicles.ActiveVehicleIndex()));
            renderPlayer.yaw = vehicle.yaw;
            if (vehicle.kind == afterlife::VehicleKind::Car) {
                playerPose = afterlife::PlayerPose::CarDriver;
                renderPlayer.position = vehicle.position + afterlife::RotateByGameYaw(
                    {-0.30f, 0.0f, -0.02f}, vehicle.yaw);
            } else {
                playerPose = afterlife::PlayerPose::MotorcycleRider;
                renderPlayer.position = vehicle.position + afterlife::RotateByGameYaw(
                    {0.0f, 0.12f, 0.04f}, vehicle.yaw);
            }
        }
        world.BuildPlayerMesh(renderPlayer, playerMesh, playerPose);
        meshes.push_back(&playerMesh);
        if (!world.IsInside()) {
            for (size_t i = 0; i < 2; ++i) {
                if (afterlife::DistanceSquared(vehicles.GetVehicle(i).position, camera.position) < 125.0f * 125.0f)
                    meshes.push_back(&vehicles.GetMesh(i));
            }
        }
        const int nearbyVehicle = vehicles.NearbyVehicle(player.position);
        sceneBuildMilliseconds += PerformanceMilliseconds() - sceneBuildStarted;

        if (useGpuRenderer)
            std::fill(renderer.MutablePixels().begin(), renderer.MutablePixels().end(), 0x00000000u);

        const double renderStarted = PerformanceMilliseconds();
        double frameRenderCpuMs = 0.0;
        if (useGpuRenderer && !gpuRenderer.RenderScene(meshes, camera, !world.IsInside())) {
            std::fprintf(stderr, "Piglet scene rendering failed; switching to software fallback.\n");
            gpuRenderer.Shutdown();
            useGpuRenderer = false;
            if (!createSoftwareDisplay()) break;
        }
        if (!useGpuRenderer) renderer.Render(meshes, camera);
        frameRenderCpuMs = PerformanceMilliseconds() - renderStarted;
        renderSubmitMilliseconds += frameRenderCpuMs;
        lastSubmitted = useGpuRenderer ? gpuRenderer.TrianglesSubmitted() : renderer.TrianglesSubmitted();
        lastRasterized = useGpuRenderer ? gpuRenderer.TrianglesDrawn() : renderer.TrianglesRasterized();
        if (useGpuRenderer) {
            gpuBatchCpuMilliseconds += gpuRenderer.DynamicBatchMs();
            gpuSubmitCpuMilliseconds += gpuRenderer.GlSubmitMs();
            dynamicUploadBytes += gpuRenderer.DynamicUploadBytes();
            gpuDrawCalls += gpuRenderer.DrawCalls();
            if (gpuRenderer.GpuTimeValid()) lastGpuExecutionMs = gpuRenderer.LastGpuMs();
        }

        char performanceText[40];
        if (hudGpuMs >= 0.0f)
            std::snprintf(performanceText, sizeof(performanceText), "CPU %.1f GPU %.1f", hudCpuMs, hudGpuMs);
        else
            std::snprintf(performanceText, sizeof(performanceText), "CPU %.1f GPU --", hudCpuMs);
        const double uiStarted = PerformanceMilliseconds();
        auto drawUi = [&]() {
            if (now < messageUntil) {
                DrawHud(renderer, player, world, nullptr, message, shownFps,
                        useGpuRenderer ? "GPU" : "CPU", performanceText);
            } else if (vehicles.ActiveVehicleIndex() >= 0) {
                DrawHud(renderer, player, world, nullptr, "SQUARE EXIT  R2 DRIVE  L2 BRAKE", shownFps,
                        useGpuRenderer ? "GPU" : "CPU", performanceText);
            } else if (nearbyVehicle >= 0) {
                const char* name = vehicles.VehicleName(static_cast<size_t>(nearbyVehicle));
                const std::string prompt = std::string("SQUARE DRIVE ") + name;
                DrawHud(renderer, player, world, nullptr, prompt, shownFps,
                        useGpuRenderer ? "GPU" : "CPU", performanceText);
            } else {
                DrawHud(renderer, player, world, nearby, "", shownFps,
                        useGpuRenderer ? "GPU" : "CPU", performanceText);
            }
#ifdef AFTERLIFE_CONTROLLER_DIAGNOSTICS
            DrawControllerDiagnostics(renderer, controller, input, cameraYaw,
                                      diagnosticWorldDirectionX, diagnosticWorldDirectionZ);
#endif
            if (paused) DrawPauseMenu(renderer, pauseSelection);
        };
        drawUi();
        uiMilliseconds += PerformanceMilliseconds() - uiStarted;

        const double presentStarted = PerformanceMilliseconds();
        if (useGpuRenderer) {
            if (!gpuRenderer.PresentOverlay(renderer.Pixels(), kRenderWidth, kRenderHeight)) {
                std::fprintf(stderr, "Piglet presentation failed; switching to software fallback.\n");
                gpuRenderer.Shutdown();
                useGpuRenderer = false;
                if (!createSoftwareDisplay()) break;
                renderer.Render(meshes, camera);
                lastSubmitted = renderer.TrianglesSubmitted();
                lastRasterized = renderer.TrianglesRasterized();
                drawUi();
            } else {
                overlayUploadMilliseconds += gpuRenderer.OverlayUploadMs();
                overlayUploadBytes += gpuRenderer.OverlayUploadBytes();
            }
        }
        if (!useGpuRenderer) {
            if (SDL_MUSTLOCK(frame)) SDL_LockSurface(frame);
            std::memcpy(frame->pixels, renderer.Pixels().data(), renderer.Pixels().size() * sizeof(uint32_t));
            if (SDL_MUSTLOCK(frame)) SDL_UnlockSurface(frame);
            display = SDL_GetWindowSurface(window);
            if (display) {
                SDL_BlitScaled(frame, nullptr, display, nullptr);
                SDL_UpdateWindowSurface(window);
            }
        }
        presentMilliseconds += PerformanceMilliseconds() - presentStarted;
        totalFrameMilliseconds += PerformanceMilliseconds() - frameProfileStart;

        ++fpsFrames;
        ++diagnosticsFrames;
        const Uint32 completed = SDL_GetTicks();
        if (completed - fpsStart >= 1000) {
            shownFps = static_cast<float>(fpsFrames) * 1000.0f / static_cast<float>(completed - fpsStart);
            fpsFrames = 0;
            fpsStart = completed;
        }
        if (completed - hudPerfStart >= 1000) {
            hudCpuMs = useGpuRenderer
                ? static_cast<float>(gpuRenderer.DynamicBatchMs() + gpuRenderer.GlSubmitMs())
                : static_cast<float>(frameRenderCpuMs);
            hudGpuMs = useGpuRenderer && gpuRenderer.GpuTimeValid()
                ? static_cast<float>(gpuRenderer.LastGpuMs()) : -1.0f;
            hudPerfStart = completed;
        }
        if (completed - diagnosticsStart >= 3000) {
            const float frames = static_cast<float>(diagnosticsFrames);
            std::fprintf(stderr,
                "[AFTER-LIFE PERF] backend=%s fps=%.1f frame_ms=%.2f update_cpu_ms=%.3f "
                "scene_cpu_ms=%.3f render_cpu_ms=%.3f gpu_batch_cpu_ms=%.3f gpu_submit_cpu_ms=%.3f "
                "gpu_last_ms=%.3f gpu_timer=%d gpu_draw_calls_avg=%.2f gpu_dynamic_kb_frame=%.2f "
                "gpu_overlay_kb_frame=%.2f gpu_overlay_cpu_ms=%.3f ui_cpu_ms=%.3f present_swap_ms=%.3f "
                "triangles=%llu/%llu paused=%d vehicle=%d\n",
                useGpuRenderer ? "GPU" : "CPU", shownFps,
                totalFrameMilliseconds / frames, updateMilliseconds / frames,
                sceneBuildMilliseconds / frames, renderSubmitMilliseconds / frames,
                gpuBatchCpuMilliseconds / frames, gpuSubmitCpuMilliseconds / frames,
                lastGpuExecutionMs, useGpuRenderer && gpuRenderer.GpuTimerAvailable() ? 1 : 0,
                static_cast<double>(gpuDrawCalls) / frames,
                static_cast<double>(dynamicUploadBytes) / frames / 1024.0,
                static_cast<double>(overlayUploadBytes) / frames / 1024.0,
                overlayUploadMilliseconds / frames, uiMilliseconds / frames,
                presentMilliseconds / frames,
                static_cast<unsigned long long>(lastSubmitted),
                static_cast<unsigned long long>(lastRasterized), paused ? 1 : 0,
                vehicles.ActiveVehicleIndex());
            diagnosticsStart = completed;
            updateMilliseconds = 0.0;
            sceneBuildMilliseconds = 0.0;
            renderSubmitMilliseconds = 0.0;
            uiMilliseconds = 0.0;
            presentMilliseconds = 0.0;
            totalFrameMilliseconds = 0.0;
            gpuBatchCpuMilliseconds = 0.0;
            gpuSubmitCpuMilliseconds = 0.0;
            overlayUploadMilliseconds = 0.0;
            dynamicUploadBytes = 0;
            overlayUploadBytes = 0;
            gpuDrawCalls = 0;
            diagnosticsFrames = 0;
        }

        const Uint32 frameElapsed = SDL_GetTicks() - frameStarted;
        if (frameElapsed < 33) SDL_Delay(33 - frameElapsed);
    }

    gpuRenderer.Shutdown();
    if (frame) SDL_FreeSurface(frame);
    if (window) SDL_DestroyWindow(window);
    if (controller) SDL_JoystickClose(controller);
    SDL_Quit();
    return 0;
}
