#ifndef VKC_WINDOW_HPP
#define VKC_WINDOW_HPP

#include <SDL3/SDL_video.h>

#include <memory>
#include <string_view>
#include <tuple>

namespace vk::raii {
class SurfaceKHR;
class Instance;
}  // namespace vk::raii

namespace vkc {

struct WindowSize {
    int width;
    int height;
};

struct WindowDeleter {
    void operator()(SDL_Window* window) const noexcept;
};
using SDLWindowWrapper = std::unique_ptr<SDL_Window, WindowDeleter>;

struct Window {
private:
    SDLWindowWrapper window;

public:
    enum ScalingType {
        MAC_OR_WAYLAND,
        WINDOWS_OR_X11,
    } scalingType;
    explicit Window(int width, int height, std::string_view title);

    Window(const Window&) = delete;
    Window& operator=(const Window&) = delete;
    Window(Window&&) = delete;
    Window& operator=(Window&&) = delete;
    ~Window();

    WindowSize getWindowSize() const;
    WindowSize getFrameSize() const;
    SDL_Window* getWindowPtr();
    vk::raii::SurfaceKHR createSurface(const vk::raii::Instance& instance);
    std::tuple<ScalingType, float> getScale();
    int getKeyState(int key);
};

}  // namespace vkc

#endif  // VKC_WINDOW_HPP
