#pragma once

#include <atomic>
#include <catch2/catch_test_macros.hpp>
#include <exception>

#include "core/VulkanContext.hpp"

namespace tests {

// Validation callbacks can run on a driver thread. Report on the test thread
// after test-local resources have been destroyed, before releasing the context.
class ValidationMonitor {
public:
    explicit ValidationMonitor(const vkc::VulkanContext& ctx)
        : messenger_(ctx.instance().createDebugUtilsMessengerEXT(
              {.messageSeverity =
                   vk::DebugUtilsMessageSeverityFlagBitsEXT::eError,
               .messageType =
                   vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral |
                   vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation |
                   vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance,
               .pfnUserCallback =
                   [](vk::DebugUtilsMessageSeverityFlagBitsEXT,
                      vk::DebugUtilsMessageTypeFlagsEXT,
                      const vk::DebugUtilsMessengerCallbackDataEXT*,
                      void* data) -> vk::Bool32 {
                   ++*static_cast<std::atomic<unsigned>*>(data);
                   return vk::False;
               },
               .pUserData = &errors_}
          )) {}

    ~ValidationMonitor() noexcept(false) {
        if (!std::uncaught_exceptions()) {
            CHECK(errors_.load() == 0);
        }
    }

private:
    std::atomic<unsigned> errors_{0};
    vk::raii::DebugUtilsMessengerEXT messenger_;
};

inline vkc::ContextDesc computeConfig() {
    vkc::ContextDesc desc;
    desc.validation = true;
    desc.device.requiredCapabilities = {vkc::DeviceCapability::Synchronization};
    return desc;
}

inline vkc::ContextDesc graphicsConfig() {
    auto desc = computeConfig();
    desc.device.queueFlags =
        vk::QueueFlagBits::eGraphics | vk::QueueFlagBits::eCompute;
    desc.device.requiredCapabilities = {vkc::DeviceCapability::Rendering};
    return desc;
}

struct ComputeFixture {
    vkc::VulkanContext ctx{computeConfig()};
    ValidationMonitor validation{ctx};
};

struct GraphicsFixture {
    vkc::VulkanContext ctx{graphicsConfig()};
    ValidationMonitor validation{ctx};
};

}  // namespace tests
