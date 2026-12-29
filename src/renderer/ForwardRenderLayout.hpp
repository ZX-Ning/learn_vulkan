#ifndef FORWARD_RENDER_LAYOUT_HPP
#define FORWARD_RENDER_LAYOUT_HPP

#include <vulkan/vulkan_raii.hpp>

namespace vkc {
class VulkanContext;
}  // namespace vkc

struct ForwardRenderLayout {
    vk::raii::DescriptorSetLayout sceneSetLayout{nullptr};
    vk::raii::DescriptorSetLayout materialSetLayout{nullptr};
    vk::raii::PipelineLayout pipelineLayout{nullptr};

    explicit ForwardRenderLayout(const vkc::VulkanContext& context);
};

#endif  // FORWARD_RENDER_LAYOUT_HPP
