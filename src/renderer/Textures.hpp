#ifndef RENDERER_TEXTURES_HPP
#define RENDERER_TEXTURES_HPP
#include <memory>

#include "core/Texture.hpp"
namespace vkc {
class VulkanContext;
}  // namespace vkc
inline constexpr vk::Format PING_PONG_COLOR_FORMAT = vk::Format::eR16G16B16A16Sfloat;
inline constexpr vk::Format SCENE_DEPTH_FORMAT = vk::Format::eD32Sfloat;
std::shared_ptr<vkc::Texture> createDefaultTexture(const vkc::VulkanContext&, const vk::Extent3D&);
std::unique_ptr<vkc::Texture> createDepthTexture(const vkc::VulkanContext&, const vk::Extent3D&);
std::unique_ptr<vkc::Texture> createPingPongTexture(const vkc::VulkanContext&, const vk::Extent3D&);
#endif
