#ifndef PRESENTER_HPP
#define PRESENTER_HPP

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>
#include <vulkan/vulkan_raii.hpp>

struct SDL_Window;

#include "core/Command.hpp"

namespace vkc {

class VulkanContext;
struct SwapChain;

enum class DrawResult {
    Submitted,  // Queue submission succeeded, even if present went out of date.
    NotReady,   // Frame slot or swapchain image unavailable. Retry later.
    Skipped,    // No drawable surface or swapchain needs recreation.
};

struct PresentFrame {
    vk::raii::CommandBuffer& cmd;
    uint32_t frameIndex;
    vk::ImageView colorView;
    vk::Extent2D extent;
    vk::Format colorFormat;
};

// Presents to the SDL window for which the context's surface was created.
// Both must outlive the presenter. Drain the queue before destroying it.
class Presenter {
public:
    Presenter(
        const VulkanContext& context,
        SDL_Window& window,
        uint32_t framesInFlight = 2
    );
    ~Presenter();
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;

    uint32_t frameCount() const noexcept;
    vk::Format colorFormat() const noexcept;

    using RecordFn = std::function<void(const PresentFrame&)>;

    // Call on the SDL main thread. The callback runs after the frame slot is
    // idle, with the swapchain image ready to use as a color attachment. Its
    // contents are discarded at the start of each frame. End any rendering
    // scope before returning and leave the swapchain image in attachment
    // layout. Keep resources used by the callback alive until their frame slot
    // is idle. Queue and command-pool access must be externally synchronized.
    // Both methods skip the callback on NotReady and Skipped.
    DrawResult draw(const RecordFn& record);

    // Poll the frame fence and image acquisition with zero timeout.
    // Swapchain recreation and presentation can still block.
    [[nodiscard]] DrawResult tryDraw(const RecordFn& record);

private:
    struct FrameSlot {
        CommandSlot commands;
        vk::raii::Semaphore imageAvailable;
    };

    DrawResult drawImpl(const RecordFn& record, uint64_t timeout);
    void recreate(vk::Extent2D drawableExtent);

    const VulkanContext& context_;
    SDL_Window& window_;
    std::unique_ptr<SwapChain> swapChain_;
    CommandPool commandPool_;
    std::vector<FrameSlot> frames_;
    std::vector<vk::raii::Semaphore> renderFinished_;
    vk::Extent2D drawableExtent_{};
    uint32_t frameIndex_ = 0;
    bool recreatePending_ = false;
};

}  // namespace vkc

#endif  // PRESENTER_HPP
