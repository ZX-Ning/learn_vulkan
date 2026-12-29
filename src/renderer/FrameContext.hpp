#ifndef FRAMECONTEXT_HPP
#define FRAMECONTEXT_HPP

#include <cstdint>
#include <memory>
#include <vector>
#include <vulkan/vulkan_raii.hpp>

#include "core/Texture.hpp"

namespace vkc {
class Buffer;
class VulkanContext;
}  // namespace vkc

struct FrameContext {
    vk::raii::DescriptorSet sceneDescriptorSet{nullptr};
    vk::raii::DescriptorSet postSourceSet{nullptr};
    std::unique_ptr<vkc::Texture> pingpongTexture;
    std::shared_ptr<vkc::Buffer> sceneUniformBuf;
    std::unique_ptr<vkc::Texture> depthTexture;

    FrameContext(
        const vkc::VulkanContext& ctx,
        vk::raii::DescriptorSet&& sceneSet,
        vk::raii::DescriptorSet&& postSet,
        vk::Extent2D extent
    );

    void recreateTextures(const vkc::VulkanContext& ctx, vk::Extent2D extent);
    void transitionDepthToAttachment(vk::raii::CommandBuffer& cmd);

    static std::vector<FrameContext> createFrameInFlights(
        const vkc::VulkanContext& ctx,
        uint32_t frameCount,
        vk::Extent2D extent,
        vk::DescriptorSetLayout sceneSetLayout,
        vk::DescriptorSetLayout postSetLayout
    );
};

#endif  // FRAMECONTEXT_HPP
