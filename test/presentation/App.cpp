#include "App.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_timer.h>

#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <memory>

TEST_CASE("App renders, resizes and handles SDL quit", "[app]") {
    const char* model = std::getenv("VKC_TEST_MODEL");
    App app(true, model ? model : "");
    int count = 0;
    std::unique_ptr<SDL_Window*, decltype(&SDL_free)> windows(
        SDL_GetWindows(&count), SDL_free
    );
    REQUIRE(windows);
    REQUIRE(count == 1);
    REQUIRE(SDL_SetWindowSize(windows.get()[0], 800, 600));

    const auto timer = SDL_AddTimer(
        1500,
        [](void*, SDL_TimerID, Uint32) -> Uint32 {
            SDL_Event quit{};
            quit.type = SDL_EVENT_QUIT;
            SDL_PushEvent(&quit);
            return 0;
        },
        nullptr
    );
    REQUIRE(timer != 0);
    try {
        app.run();
    }
    catch (...) {
        SDL_RemoveTimer(timer);
        throw;
    }
    SDL_RemoveTimer(timer);
}
