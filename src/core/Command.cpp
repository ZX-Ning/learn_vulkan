#include "Command.hpp"

#include <stdexcept>
#include <utility>

#include "VulkanContext.hpp"

namespace vkc {

CommandPool::CommandPool(
    const VulkanContext& context, vk::CommandPoolCreateFlags flags
)
    : device_(context.device()),
      flags_(flags),
      pool_(device_.createCommandPool(
          {.flags = flags, .queueFamilyIndex = context.queueFamilyIndex()}
      )) {}

std::vector<vk::raii::CommandBuffer> CommandPool::allocate(
    uint32_t count
) const {
    if (!count) {
        throw std::invalid_argument("Command buffer count must be positive");
    }
    return device_.allocateCommandBuffers(
        {.commandPool = *pool_,
         .level = vk::CommandBufferLevel::ePrimary,
         .commandBufferCount = count}
    );
}

vk::raii::CommandBuffer CommandPool::allocate() const {
    auto buffers = allocate(1);
    return std::move(buffers.front());
}

void CommandPool::reset() {
    pool_.reset({});
}

CommandSlot::CommandSlot(const VulkanContext& context, CommandPool& pool)
    : context_(context), cmd_(nullptr), fence_(nullptr) {
    if (&context.device() != &pool.device_ ||
        !(pool.flags_ & vk::CommandPoolCreateFlagBits::eResetCommandBuffer)) {
        throw std::invalid_argument(
            "CommandSlot requires a resettable pool from the same context"
        );
    }
    if (!context.enabledDevice().enabled(DeviceCapability::Synchronization)) {
        throw std::invalid_argument("CommandSlot requires synchronization2");
    }
    cmd_ = pool.allocate();
    fence_ = context.device().createFence({});
}

CommandSlot::~CommandSlot() {
    if (*fence_ && state_ == State::Pending) {
        try {
            wait();
        }
        catch (const vk::DeviceLostError&) {
            // No outstanding work can complete after device loss.
        }
    }
}

bool CommandSlot::ready() const {
    if (state_ == State::Pending &&
        fence_.getStatus() == vk::Result::eSuccess) {
        state_ = State::Idle;
    }
    return state_ == State::Idle;
}

void CommandSlot::wait() const {
    if (state_ == State::Recording) {
        throw std::logic_error("Cannot wait on a slot while recording it");
    }
    if (state_ == State::Pending) {
        if (context_.device().waitForFences(*fence_, vk::True, UINT64_MAX) !=
            vk::Result::eSuccess) {
            throw std::runtime_error("Failed to wait for command slot");
        }
        state_ = State::Idle;
    }
}

void CommandSlot::submit(
    const CommandRecorder& record, const SubmitDesc& desc
) {
    wait();
    recordAndSubmit(record, desc);
}

bool CommandSlot::trySubmit(
    const CommandRecorder& record, const SubmitDesc& desc
) {
    if (!ready()) {
        return false;
    }
    recordAndSubmit(record, desc);
    return true;
}

void CommandSlot::recordAndSubmit(
    const CommandRecorder& record, const SubmitDesc& desc
) {
    cmd_.reset();
    cmd_.begin({.flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit});
    state_ = State::Recording;
    try {
        record(cmd_);
        cmd_.end();
    }
    catch (...) {
        state_ = State::Idle;
        cmd_.reset();
        throw;
    }
    // A failed submit must never leave a slot waiting on an unsignaled fence.
    state_ = State::Idle;
    const vk::CommandBufferSubmitInfo command{.commandBuffer = *cmd_};
    context_.device().resetFences(*fence_);
    context_.queue().submit2(
        vk::SubmitInfo2{}
            .setWaitSemaphoreInfos(desc.waits)
            .setCommandBufferInfos(command)
            .setSignalSemaphoreInfos(desc.signals),
        *fence_
    );
    state_ = State::Pending;
}

}  // namespace vkc
