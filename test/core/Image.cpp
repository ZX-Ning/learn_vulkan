#include <algorithm>
#include <array>

#include "common/VulkanFixture.hpp"
#include "core/Texture.hpp"
#include "core/Transfer.hpp"

namespace {
struct ImageFixture : tests::ComputeFixture {
    const VmaAllocator allocator = ctx.allocator();
    vkc::GpuImage image{
        allocator,
        {.format = vk::Format::eR8G8B8A8Unorm,
         .extent = {8, 8, 1},
         .mipLevels = 3,
         .arrayLayers = 2,
         .usage = vk::ImageUsageFlagBits::eSampled |
                  vk::ImageUsageFlagBits::eStorage |
                  vk::ImageUsageFlagBits::eTransferDst |
                  vk::ImageUsageFlagBits::eTransferSrc}
    };
    vk::ImageSubresourceRange imageRange{
        vk::ImageAspectFlagBits::eColor, 1, 1, 1, 1
    };
    vkc::ImageAccess general{
        vk::ImageLayout::eGeneral,
        vk::PipelineStageFlagBits2::eComputeShader,
        vk::AccessFlagBits2::eShaderRead | vk::AccessFlagBits2::eShaderWrite
    };
    vkc::ImageUploadDesc imageUpload{
        .region =
            {.bufferOffset = 4,
             .bufferRowLength = 6,
             .bufferImageHeight = 5,
             .imageSubresource = {vk::ImageAspectFlagBits::eColor, 1, 1, 1},
             .imageExtent = {4, 4, 1}},
        .before = {},
        .after = general
    };
};
}  // namespace

TEST_CASE_METHOD(
    ImageFixture,
    "Image and texture moves preserve the image and view",
    "[image]"
) {
    auto imageHandle = image.handle();
    vkc::GpuImage movedImage(std::move(image));
    REQUIRE(!image.handle());
    REQUIRE(movedImage.handle() == imageHandle);
    image = std::move(movedImage);
    REQUIRE(!movedImage.handle());
    REQUIRE(image.handle() == imageHandle);
    auto view = vkc::createImageView(
        ctx.device(),
        image,
        {.viewType = vk::ImageViewType::e2D, .subresourceRange = imageRange}
    );
    auto sampler = ctx.device().createSampler(
        {.magFilter = vk::Filter::eNearest, .minFilter = vk::Filter::eNearest}
    );
    // Composition moves keep the image and its view together; standalone
    // samplers remain shareable.
    vkc::Texture composed(
        std::move(image), std::move(view), std::move(sampler)
    );
    vkc::Texture movedTexture(std::move(composed));
    composed = std::move(movedTexture);
    REQUIRE(composed.image().handle() == imageHandle);
    REQUIRE(!movedTexture.image().handle());
}

TEST_CASE_METHOD(
    ImageFixture,
    "Images reject empty extents and out of bounds views",
    "[image]"
) {
    REQUIRE_THROWS_AS(
        vkc::GpuImage(
            allocator,
            {.format = vk::Format::eR8G8B8A8Unorm,
             .extent = {0, 1, 1},
             .usage = vk::ImageUsageFlagBits::eSampled}
        ),
        std::invalid_argument
    );
    auto badRange = imageRange;
    badRange.baseMipLevel = 3;
    REQUIRE_THROWS_AS(
        vkc::createImageView(
            ctx.device(),
            image,
            {.viewType = vk::ImageViewType::e2D, .subresourceRange = badRange}
        ),
        std::out_of_range
    );
}

TEST_CASE_METHOD(
    ImageFixture,
    "Pitched mip uploads and mixed batch updates preserve untouched pixels",
    "[image][transfer]"
) {
    std::vector<uint8_t> imageData(4 + 6 * 5 * 4, 0xee);
    std::vector<uint8_t> expectedImage(4 * 4 * 4);
    for (size_t y = 0; y < 4; ++y) {
        for (size_t x = 0; x < 16; ++x) {
            const auto value = static_cast<uint8_t>(y * 16 + x);
            imageData[4 + y * 24 + x] = value;
            expectedImage[y * 16 + x] = value;
        }
    }
    vkc::uploadImageSync(ctx, image, imageData, imageUpload);
    vkc::Buffer imageReadback(
        allocator,
        {64, vk::BufferUsageFlagBits::eTransferDst, vkc::MemoryAccess::Readback}
    );
    auto readImage = [&] {
        ctx.submitAndWait([&](auto& cmd) {
            vkc::ImageAccess transferSrc{
                vk::ImageLayout::eTransferSrcOptimal,
                vk::PipelineStageFlagBits2::eTransfer,
                vk::AccessFlagBits2::eTransferRead
            };
            vkc::imageBarrier(cmd, image, imageRange, general, transferSrc);
            cmd.copyImageToBuffer(
                image.handle(),
                transferSrc.layout,
                imageReadback.handle(),
                vk::BufferImageCopy{
                    .imageSubresource =
                        {vk::ImageAspectFlagBits::eColor, 1, 1, 1},
                    .imageExtent = {4, 4, 1}
                }
            );
            vk::MemoryBarrier2 hostRead{
                .srcStageMask = vk::PipelineStageFlagBits2::eTransfer,
                .srcAccessMask = vk::AccessFlagBits2::eTransferWrite,
                .dstStageMask = vk::PipelineStageFlagBits2::eHost,
                .dstAccessMask = vk::AccessFlagBits2::eHostRead
            };
            cmd.pipelineBarrier2(
                vk::DependencyInfo{}.setMemoryBarriers(hostRead)
            );
            vkc::imageBarrier(cmd, image, imageRange, transferSrc, general);
        });
        std::vector<uint8_t> bytes(64);
        imageReadback.read(bytes);
        REQUIRE(bytes == expectedImage);
    };
    readImage();
    // Update a region while preserving the existing contents/layout of the mip.
    std::array<uint8_t, 16> imagePatch{};
    imagePatch.fill(0xab);
    vkc::ImageUploadDesc patchUpload{
        .region =
            {.imageSubresource = {vk::ImageAspectFlagBits::eColor, 1, 1, 1},
             .imageOffset = {1, 1, 0},
             .imageExtent = {2, 2, 1}},
        .before = general,
        .after = general
    };
    auto buffer = ctx.createBuffer(
        {16,
         vk::BufferUsageFlagBits::eTransferSrc |
             vk::BufferUsageFlagBits::eTransferDst}
    );
    {
        vkc::UploadBatch mixed(allocator);
        ctx.submitAndWait([&](auto& cmd) {
            mixed.upload(cmd, image, imagePatch, patchUpload);
            mixed.upload(cmd, buffer, imagePatch);
        });
    }
    for (size_t y = 1; y < 3; ++y) {
        std::fill_n(expectedImage.begin() + y * 16 + 4, 8, 0xab);
    }
    readImage();

    std::array<uint8_t, 16> bytes{};
    vkc::readBufferSync(ctx, buffer, bytes);
    CHECK(bytes == imagePatch);
}

TEST_CASE_METHOD(
    ImageFixture,
    "Image uploads reject out of bounds regions and invalid data",
    "[image][transfer]"
) {
    std::array<uint8_t, 16> imagePatch{};
    imagePatch.fill(0xab);
    vkc::ImageUploadDesc patchUpload{
        .region =
            {.imageSubresource = {vk::ImageAspectFlagBits::eColor, 1, 1, 1},
             .imageOffset = {1, 1, 0},
             .imageExtent = {2, 2, 1}},
        .before = general,
        .after = general
    };
    auto invalidUpload = patchUpload;
    invalidUpload.region.imageSubresource.mipLevel = 3;
    REQUIRE_THROWS_AS(
        vkc::uploadImageSync(ctx, image, imagePatch, invalidUpload),
        std::out_of_range
    );
    invalidUpload = patchUpload;
    invalidUpload.region.imageExtent.width = 8;
    REQUIRE_THROWS_AS(
        vkc::uploadImageSync(ctx, image, imagePatch, invalidUpload),
        std::out_of_range
    );
    REQUIRE_THROWS_AS(
        vkc::uploadImageSync(
            ctx, image, std::span(imagePatch).first(2), patchUpload
        ),
        std::out_of_range
    );
    invalidUpload = patchUpload;
    invalidUpload.region.bufferOffset = 1;
    REQUIRE_THROWS_AS(
        vkc::uploadImageSync(ctx, image, imagePatch, invalidUpload),
        std::invalid_argument
    );
}
