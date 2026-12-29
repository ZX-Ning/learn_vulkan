#include "presentation/Presenter.hpp"

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_timer.h>

#include "common/VulkanFixture.hpp"
#include "presentation/VulkanSetup.hpp"
#include "presentation/Window.hpp"

namespace {
struct RecordingError {};
struct PresenterFixture {
    vkc::Window window{320, 240, "Presenter test"};
    vkc::VulkanContext context{vkc::rendererContextDesc(window, true)};
    tests::ValidationMonitor validation{context};
    SDL_Window* sdlWindow = window.getWindowPtr();
    vkc::Presenter presenter{context, *sdlWindow};
    uint32_t frames = 0;
    vk::Extent2D renderedExtent{};
    const vkc::Presenter::RecordFn record =
        [this](const vkc::PresentFrame& frame) {
            REQUIRE(frame.frameIndex == frames % presenter.frameCount());
            const vk::RenderingAttachmentInfo color{
                .imageView = frame.colorView,
                .imageLayout = vk::ImageLayout::eColorAttachmentOptimal,
                .loadOp = vk::AttachmentLoadOp::eClear,
                .storeOp = vk::AttachmentStoreOp::eStore
            };
            frame.cmd.beginRendering(
                {.renderArea = {.extent = frame.extent},
                 .layerCount = 1,
                 .colorAttachmentCount = 1,
                 .pColorAttachments = &color}
            );
            frame.cmd.endRendering();
            renderedExtent = frame.extent;
            ++frames;
        };

    ~PresenterFixture() {
        context.device().waitIdle();
    }

    void drawFrames(unsigned count) {
        const auto goal = frames + count;
        const auto deadline = SDL_GetTicks() + 5000;
        while (frames < goal && SDL_GetTicks() < deadline) {
            SDL_PumpEvents();
            presenter.draw(record);
        }
        REQUIRE(frames == goal);
    }
};
}  // namespace

TEST_CASE_METHOD(
    PresenterFixture,
    "Presenter recovers after a recording exception",
    "[presenter]"
) {
    const auto fail = [](const vkc::PresentFrame&) { throw RecordingError{}; };
    REQUIRE_THROWS_AS(
        [&] {
            for (int attempt = 0; attempt < 8; ++attempt) {
                SDL_PumpEvents();
                presenter.draw(fail);
            }
        }(),
        RecordingError
    );
    drawFrames(4);
}

TEST_CASE_METHOD(
    PresenterFixture,
    "Polling advances exactly the submitted frames",
    "[presenter][poll]"
) {
    const auto deadline = SDL_GetTicks() + 5000;
    while (frames < 12 && SDL_GetTicks() < deadline) {
        SDL_PumpEvents();
        const auto before = frames;
        const auto result = presenter.tryDraw(record);
        REQUIRE(frames == before + (result == vkc::DrawResult::Submitted));
        if (result != vkc::DrawResult::Submitted) {
            SDL_Delay(1);
        }
    }
    REQUIRE(frames == 12);
}

TEST_CASE_METHOD(
    PresenterFixture,
    "Presenter follows SDL drawable resize",
    "[presenter][resize]"
) {
    drawFrames(1);
    const auto before = renderedExtent;
    REQUIRE(SDL_SetWindowSize(sdlWindow, 480, 320));
    REQUIRE(SDL_SyncWindow(sdlWindow));
    for (int i = 0; i < 12 && before == renderedExtent; ++i) {
        drawFrames(1);
    }
    REQUIRE(renderedExtent != before);
}
