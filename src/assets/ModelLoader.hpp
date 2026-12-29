#ifndef MODELLOADER_HPP
#define MODELLOADER_HPP

#include <filesystem>

#include "../renderer/Model.hpp"

namespace vkc {
class VulkanContext;
}  // namespace vkc

struct ModelLoader {
    static Model loadSimpleCubeModel(
        const vkc::VulkanContext& context,
        vk::DescriptorSetLayout materialSetLayout
    );
    static Model loadGltfModel(
        const vkc::VulkanContext& context,
        vk::DescriptorSetLayout materialSetLayout,
        const std::filesystem::path& path
    );
};

#endif // MODELLOADER_HPP
