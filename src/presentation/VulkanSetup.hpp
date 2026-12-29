#ifndef VULKAN_SETUP_HPP
#define VULKAN_SETUP_HPP
#include "core/VulkanContext.hpp"

namespace vkc {

struct Window;

#ifdef NDEBUG
inline constexpr bool defaultValidation = false;
#else
inline constexpr bool defaultValidation = true;
#endif

ContextDesc rendererContextDesc(Window& window, bool validation = defaultValidation);

}  // namespace vkc

#endif
