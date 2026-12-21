#include <SDL2/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {

constexpr int kScreenWidth = 1280;
constexpr int kScreenHeight = 720;
constexpr float kCityBlock = 600.0f;
constexpr float kWalkSpeed = 230.0f;
constexpr int kQuitButton = 9;  // Options button in the OpenOrbis SDL sample map.

struct InputState {
    float stickX = 0.0f;
    float stickY = 0.0f;
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool quit = false;
};

struct Color {
    Uint8 r;
    Uint8 g;
    Uint8 b;
};

void SetColor(SDL_Renderer* renderer, Color color) {
    SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, 255);
}

void FillRect(SDL_Renderer* renderer, float x, float y, int width, int height, Color color) {
    SDL_Rect rect{static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)), width, height};
    SetColor(renderer, color);
    SDL_RenderFillRect(renderer, &rect);
}

void DrawBuilding(SDL_Renderer* renderer, int tileX, int tileY, float cameraX, float cameraY) {
    const float originX = static_cast<float>(tileX) * kCityBlock;
    const float originY = static_cast<float>(tileY) * kCityBlock;
    const float screenX = originX - cameraX + kScreenWidth * 0.5f;
    const float screenY = originY - cameraY + kScreenHeight * 0.5f;

    // A stable integer hash gives each block a repeatable silhouette and color.
    const std::uint32_t seed = static_cast<std::uint32_t>(tileX) * 73856093u ^
                               static_cast<std::uint32_t>(tileY) * 19349663u;
    const int inset = 76 + static_cast<int>((seed >> 4) % 34);
    const int side = 600 - inset * 2;
    const int heightHint = static_cast<int>((seed >> 11) % 30);
    const Color wall{static_cast<Uint8>(32 + heightHint / 3),
                     static_cast<Uint8>(35 + heightHint / 4),
                     static_cast<Uint8>(48 + heightHint / 2)};

    FillRect(renderer, screenX + inset, screenY + inset, side, side, {18, 22, 31});
    FillRect(renderer, screenX + inset + 8, screenY + inset + 8, side - 16, side - 16, wall);

    // Sparse lit windows give the quiet blocks a little life without textures.
    const Color windowColor{static_cast<Uint8>(72 + (seed % 30)),
                            static_cast<Uint8>(94 + ((seed >> 5) % 34)),
                            static_cast<Uint8>(112 + ((seed >> 9) % 42))};
    for (int row = 0; row < 4; ++row) {
        for (int column = 0; column < 4; ++column) {
            if (((seed >> ((row + column) % 16)) + row * 3 + column) % 3 == 0) {
                FillRect(renderer, screenX + inset + 35 + column * 58,
                         screenY + inset + 32 + row * 58, 20, 28, windowColor);
            }
        }
    }
}

void DrawCity(SDL_Renderer* renderer, float cameraX, float cameraY, float playerX, float playerY) {
    SetColor(renderer, {14, 18, 27});
    SDL_RenderClear(renderer);

    // The dark bands between blocks are streets; thin lines mark their edges.
    const int firstX = static_cast<int>(std::floor((cameraX - kScreenWidth * 0.5f) / kCityBlock)) - 1;
    const int lastX = static_cast<int>(std::floor((cameraX + kScreenWidth * 0.5f) / kCityBlock)) + 1;
    const int firstY = static_cast<int>(std::floor((cameraY - kScreenHeight * 0.5f) / kCityBlock)) - 1;
    const int lastY = static_cast<int>(std::floor((cameraY + kScreenHeight * 0.5f) / kCityBlock)) + 1;

    for (int y = firstY; y <= lastY; ++y) {
        for (int x = firstX; x <= lastX; ++x) {
            DrawBuilding(renderer, x, y, cameraX, cameraY);
        }
    }

    SetColor(renderer, {44, 49, 60});
    for (int x = firstX; x <= lastX + 1; ++x) {
        const int screenX = static_cast<int>(std::lround(x * kCityBlock - cameraX + kScreenWidth * 0.5f));
        SDL_RenderDrawLine(renderer, screenX, 0, screenX, kScreenHeight);
    }
    for (int y = firstY; y <= lastY + 1; ++y) {
        const int screenY = static_cast<int>(std::lround(y * kCityBlock - cameraY + kScreenHeight * 0.5f));
        SDL_RenderDrawLine(renderer, 0, screenY, kScreenWidth, screenY);
    }

    // Player marker stays centered while the city scrolls underneath the camera.
    const int playerScreenX = static_cast<int>(std::lround(playerX - cameraX + kScreenWidth * 0.5f));
    const int playerScreenY = static_cast<int>(std::lround(playerY - cameraY + kScreenHeight * 0.5f));
    FillRect(renderer, static_cast<float>(playerScreenX - 12), static_cast<float>(playerScreenY - 12), 24, 24, {5, 8, 15});
    FillRect(renderer, static_cast<float>(playerScreenX - 8), static_cast<float>(playerScreenY - 8), 16, 16, {229, 83, 118});
    SetColor(renderer, {255, 192, 140});
    SDL_RenderDrawLine(renderer, playerScreenX, playerScreenY, playerScreenX + 12, playerScreenY - 11);
    SDL_RenderDrawLine(renderer, playerScreenX + 12, playerScreenY - 11, playerScreenX + 8, playerScreenY - 10);
    SDL_RenderDrawLine(renderer, playerScreenX + 12, playerScreenY - 11, playerScreenX + 11, playerScreenY - 7);

    // Minimal HUD: edge bars and a small moving-input meter.
    FillRect(renderer, 30.0f, 28.0f, 220, 4, {73, 80, 94});
    FillRect(renderer, 30.0f, 28.0f, 74, 4, {229, 83, 118});
    FillRect(renderer, 30.0f, 40.0f, 9, 9, {255, 192, 140});
    FillRect(renderer, 47.0f, 40.0f, 5, 9, {115, 127, 145});
    FillRect(renderer, 58.0f, 40.0f, 5, 9, {115, 127, 145});
}

void UpdateInput(InputState& input) {
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
        if (event.type == SDL_QUIT) {
            input.quit = true;
        } else if (event.type == SDL_KEYDOWN || event.type == SDL_KEYUP) {
            const bool pressed = event.type == SDL_KEYDOWN;
            switch (event.key.keysym.sym) {
                case SDLK_ESCAPE: input.quit = pressed; break;
                case SDLK_UP: case SDLK_w: input.up = pressed; break;
                case SDLK_DOWN: case SDLK_s: input.down = pressed; break;
                case SDLK_LEFT: case SDLK_a: input.left = pressed; break;
                case SDLK_RIGHT: case SDLK_d: input.right = pressed; break;
                default: break;
            }
        } else if (event.type == SDL_JOYAXISMOTION && event.jaxis.axis < 2) {
            float value = static_cast<float>(event.jaxis.value) / 32767.0f;
            if (std::fabs(value) < 0.16f) value = 0.0f;
            if (event.jaxis.axis == 0) input.stickX = value;
            if (event.jaxis.axis == 1) input.stickY = value;
        } else if (event.type == SDL_JOYBUTTONDOWN || event.type == SDL_JOYBUTTONUP) {
            const bool pressed = event.type == SDL_JOYBUTTONDOWN;
            switch (event.jbutton.button) {
                case 9: input.quit = pressed; break;  // Options.
                case 13: input.up = pressed; break;
                case 14: input.down = pressed; break;
                case 15: input.left = pressed; break;
                case 16: input.right = pressed; break;
                default: break;
            }
        }
    }
}

}  // namespace

int main(int, char**) {
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) {
        return 1;
    }

    SDL_JoystickEventState(SDL_ENABLE);
    SDL_Joystick* controller = nullptr;
    if (SDL_NumJoysticks() > 0) {
        controller = SDL_JoystickOpen(0);
    }

    SDL_Window* window = SDL_CreateWindow("AFTER LIFE: CITY OF SHADOWS",
                                          SDL_WINDOWPOS_UNDEFINED,
                                          SDL_WINDOWPOS_UNDEFINED,
                                          kScreenWidth, kScreenHeight, 0);
    if (window == nullptr) {
        if (controller != nullptr) SDL_JoystickClose(controller);
        SDL_Quit();
        return 2;
    }

    SDL_Surface* surface = SDL_GetWindowSurface(window);
    SDL_Renderer* renderer = surface == nullptr ? nullptr : SDL_CreateSoftwareRenderer(surface);
    if (renderer == nullptr) {
        SDL_DestroyWindow(window);
        if (controller != nullptr) SDL_JoystickClose(controller);
        SDL_Quit();
        return 3;
    }

    InputState input;
    float playerX = 0.0f;
    float playerY = 0.0f;
    float cameraX = 0.0f;
    float cameraY = 0.0f;
    Uint32 previousTicks = SDL_GetTicks();

    while (!input.quit) {
        UpdateInput(input);
        const Uint32 now = SDL_GetTicks();
        float deltaSeconds = static_cast<float>(now - previousTicks) / 1000.0f;
        previousTicks = now;
        deltaSeconds = std::min(deltaSeconds, 0.05f);

        float moveX = input.stickX + (input.right ? 1.0f : 0.0f) - (input.left ? 1.0f : 0.0f);
        float moveY = input.stickY + (input.down ? 1.0f : 0.0f) - (input.up ? 1.0f : 0.0f);
        const float magnitude = std::sqrt(moveX * moveX + moveY * moveY);
        if (magnitude > 1.0f) {
            moveX /= magnitude;
            moveY /= magnitude;
        }

        playerX += moveX * kWalkSpeed * deltaSeconds;
        playerY += moveY * kWalkSpeed * deltaSeconds;
        cameraX += (playerX - cameraX) * std::min(1.0f, deltaSeconds * 7.0f);
        cameraY += (playerY - cameraY) * std::min(1.0f, deltaSeconds * 7.0f);

        DrawCity(renderer, cameraX, cameraY, playerX, playerY);
        SDL_RenderPresent(renderer);
        SDL_UpdateWindowSurface(window);
        SDL_Delay(16);
    }

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    if (controller != nullptr) SDL_JoystickClose(controller);
    SDL_Quit();
    return 0;
}
