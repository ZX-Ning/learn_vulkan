#include <array>

#include "common/VulkanFixture.hpp"
#include "core/Transfer.hpp"
#include "renderer/PostProcessPass.hpp"

TEST_CASE_METHOD(
    tests::GraphicsFixture,
    "Fullscreen pass preserves orientation and applies gamma",
    "[renderer][postprocess]"
) {
    constexpr vk::Extent3D size{2, 2, 1};
    constexpr auto format = vk::Format::eR8G8B8A8Unorm;
    constexpr auto color = vk::ImageAspectFlagBits::eColor;
    constexpr vk::ImageSubresourceRange range{
        .aspectMask = color,
        .levelCount = 1,
        .layerCount = 1,
    };
    constexpr vk::BufferImageCopy region{
        .imageSubresource = {.aspectMask = color, .layerCount = 1},
        .imageExtent = size,
    };
    constexpr std::array<uint8_t, 16> pixels{
        128,
        0,
        0,
        255,
        0,
        255,
        0,
        255,
        0,
        0,
        255,
        255,
        255,
        255,
        255,
        255,
    };
    vkc::GpuImage source(
        ctx.allocator(),
        {
            .format = format,
            .extent = size,
            .usage = vk::ImageUsageFlagBits::eTransferDst |
                     vk::ImageUsageFlagBits::eSampled,
        }
    );
    vkc::GpuImage target(
        ctx.allocator(),
        {
            .format = format,
            .extent = size,
            .usage = vk::ImageUsageFlagBits::eColorAttachment |
                     vk::ImageUsageFlagBits::eTransferSrc,
        }
    );
    const auto& device = ctx.device();
    const vk::ImageViewCreateInfo viewInfo{
        .viewType = vk::ImageViewType::e2D,
        .subresourceRange = range,
    };
    auto sourceView = vkc::createImageView(device, source, viewInfo);
    auto targetView = vkc::createImageView(device, target, viewInfo);
    auto sampler = device.createSampler({
        .magFilter = vk::Filter::eLinear,
        .minFilter = vk::Filter::eLinear,
    });

    PostProcessPass pass(device);
    pass.setColorFormat(device, format);
    const auto layout = pass.sourceSetLayout();
    auto sets = device.allocateDescriptorSets(
        vk::DescriptorSetAllocateInfo{.descriptorPool = ctx.descriptorPool()}
            .setSetLayouts(layout)
    );
    const vk::DescriptorImageInfo sampled{
        *sampler, *sourceView, vk::ImageLayout::eShaderReadOnlyOptimal
    };
    device.updateDescriptorSets(
        vk::WriteDescriptorSet{
            .dstSet = *sets.front(),
            .descriptorCount = 1,
            .descriptorType = vk::DescriptorType::eCombinedImageSampler,
            .pImageInfo = &sampled,
        },
        {}
    );

    vkc::uploadImageSync(
        ctx,
        source,
        pixels,
        {
            .region = region,
            .before = {},
            .after = {
                sampled.imageLayout,
                vk::PipelineStageFlagBits2::eFragmentShader,
                vk::AccessFlagBits2::eShaderSampledRead
            },
        }
    );
    vkc::Buffer readback(
        ctx.allocator(),
        {
            .size = pixels.size(),
            .usage = vk::BufferUsageFlagBits::eTransferDst,
            .memory = vkc::MemoryAccess::Readback,
        }
    );
    const auto render = [&](float gamma) {
        ctx.submitAndWait([&](auto& cmd) {
            const vkc::ImageAccess colorWrite{
                vk::ImageLayout::eColorAttachmentOptimal,
                vk::PipelineStageFlagBits2::eColorAttachmentOutput,
                vk::AccessFlagBits2::eColorAttachmentWrite,
            };
            const vkc::ImageAccess transferRead{
                vk::ImageLayout::eTransferSrcOptimal,
                vk::PipelineStageFlagBits2::eTransfer,
                vk::AccessFlagBits2::eTransferRead,
            };
            vkc::imageBarrier(cmd, target, range, {}, colorWrite);
            pass.record(
                cmd,
                *targetView,
                {size.width, size.height},
                *sets.front(),
                gamma
            );
            vkc::imageBarrier(cmd, target, range, colorWrite, transferRead);
            cmd.copyImageToBuffer(
                target.handle(), transferRead.layout, readback.handle(), region
            );
            const vk::MemoryBarrier2 hostRead{
                .srcStageMask = vk::PipelineStageFlagBits2::eTransfer,
                .srcAccessMask = vk::AccessFlagBits2::eTransferWrite,
                .dstStageMask = vk::PipelineStageFlagBits2::eHost,
                .dstAccessMask = vk::AccessFlagBits2::eHostRead,
            };
            cmd.pipelineBarrier2(
                vk::DependencyInfo{}.setMemoryBarriers(hostRead)
            );
        });
        std::array<uint8_t, pixels.size()> result{};
        readback.read(result);
        return result;
    };
    CHECK(render(1.f) == pixels);
    auto corrected = pixels;
    corrected[0] = 64;
    CHECK(render(2.f) == corrected);
}
