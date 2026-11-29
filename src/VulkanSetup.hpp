#ifndef VULKAN_SETUP_HPP
#define VULKAN_SETUP_HPP
#include "core/VulkanContext.hpp"
#include "utils.hpp"
struct Window;
ContextDesc rendererContextDesc(
    Window& window, bool validation = !IS_RELEASE
);
#endif
