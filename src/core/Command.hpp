#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <vector>
#include <vulkan/vulkan_raii.hpp>

namespace vkc {

class VulkanContext;
using CommandRecorder = std::function<void(vk::raii::CommandBuffer&)>;

// The context must outlive the pool, and the pool must outlive its buffers.
// Externally synchronize all pool access, including command recording.
class CommandPool {
public:
    [[nodiscard]] vk::raii::CommandBuffer allocate() const;
    [[nodiscard]] std::vector<vk::raii::CommandBuffer> allocate(
        uint32_t count
    ) const;

    // All submissions using this pool must have completed.
    void reset();
    vk::CommandPool handle() const noexcept {
        return *pool_;
    }

private:
    friend class VulkanContext;
    friend class CommandSlot;
    CommandPool(const VulkanContext& context, vk::CommandPoolCreateFlags flags);

    const vk::raii::Device& device_;
    vk::CommandPoolCreateFlags flags_;
    vk::raii::CommandPool pool_;
};

struct SubmitDesc {
    std::span<const vk::SemaphoreSubmitInfo> waits{};
    std::span<const vk::SemaphoreSubmitInfo> signals{};
};

// Owns one primary buffer and its completion fence. Requires synchronization2
// and an individually resettable pool. Serialize access to the pool and queue.
// Keep referenced resources and semaphores alive until GPU completion.
class CommandSlot {
public:
    CommandSlot(const VulkanContext& context, CommandPool& pool);
    CommandSlot(CommandSlot&&) noexcept = default;
    ~CommandSlot();

    bool ready() const;
    void wait() const;

    // Recording is synchronous. Only wait for the previous submission.
    void submit(const CommandRecorder& record, const SubmitDesc& desc = {});
    // Returns false without invoking record if the slot is still in flight.
    [[nodiscard]] bool trySubmit(
        const CommandRecorder& record, const SubmitDesc& desc = {}
    );

private:
    void recordAndSubmit(const CommandRecorder& record, const SubmitDesc& desc);

    const VulkanContext& context_;
    vk::raii::CommandBuffer cmd_;
    vk::raii::Fence fence_;
    enum class State { Idle, Recording, Pending };
    mutable State state_ = State::Idle;
};

}  // namespace vkc
