#include "platform.hpp"
#include <SDL.h>
#include <algorithm>
#include <stdexcept>

namespace retro {
namespace {
class Desktop final : public Platform {
public:
    Desktop()
    {
        if (SDL_Init(SDL_INIT_VIDEO) != 0) throw std::runtime_error(SDL_GetError());
        window = SDL_CreateWindow("RetroCam 2.0", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                  width, height, SDL_WINDOW_SHOWN);
        if (window) renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
        if (renderer) texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565,
                                                  SDL_TEXTUREACCESS_STREAMING, width, height);
        if (!texture) {
            const std::string error = SDL_GetError();
            release();
            throw std::runtime_error(error);
        }
    }

    ~Desktop() override { release(); }

    bool poll() override
    {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT ||
                (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE)) return false;
            if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) {
                if (event.button.button != SDL_BUTTON_LEFT) continue;
                setPoint(event.button.x, event.button.y, event.type == SDL_MOUSEBUTTONDOWN);
                break;
            }
            if (event.type == SDL_MOUSEMOTION) setPoint(event.motion.x, event.motion.y, point.down);
        }
        return true;
    }

    Pointer pointer() const override { return point; }

    void flush(int x, int y, int w, int h, const std::uint8_t* pixels) override
    {
        const SDL_Rect rect{x, y, w, h};
        SDL_UpdateTexture(texture, &rect, pixels, w * 2);
        dirty = true;
    }

    void present() override
    {
        if (!dirty) return;
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);
        dirty = false;
    }

private:
    void setPoint(int x, int y, bool down)
    {
        point = {std::clamp(x, 0, width - 1), std::clamp(y, 0, height - 1), down};
    }

    void release()
    {
        if (texture) SDL_DestroyTexture(texture);
        if (renderer) SDL_DestroyRenderer(renderer);
        if (window) SDL_DestroyWindow(window);
        SDL_Quit();
    }

    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    SDL_Texture* texture = nullptr;
    Pointer point;
    bool dirty = false;
};
}
std::unique_ptr<Platform> sdl() { return std::make_unique<Desktop>(); }

void sdlTestTap(int x, int y)
{
    SDL_Event event{};
    event.button.type = SDL_MOUSEBUTTONDOWN;
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = x;
    event.button.y = y;
    if (SDL_PushEvent(&event) != 1) throw std::runtime_error("Could not enqueue simulated press");
    event.button.type = SDL_MOUSEBUTTONUP;
    if (SDL_PushEvent(&event) != 1) throw std::runtime_error("Could not enqueue simulated release");
}
}
