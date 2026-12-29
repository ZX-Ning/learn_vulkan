#include <algorithm>
#include <array>
#include <numeric>
#include <type_traits>

#include "common/VulkanFixture.hpp"
#include "core/Transfer.hpp"

static_assert(!std::is_copy_constructible_v<vkc::Buffer>);
static_assert(std::is_nothrow_move_constructible_v<vkc::Buffer>);

namespace {
struct BufferFixture : tests::ComputeFixture {
    const VmaAllocator allocator = ctx.allocator();
    vkc::Buffer device{
        allocator,
        {1024,
         vk::BufferUsageFlagBits::eStorageBuffer |
             vk::BufferUsageFlagBits::eTransferSrc |
             vk::BufferUsageFlagBits::eTransferDst}
    };
};
}  // namespace

TEST_CASE_METHOD(
    BufferFixture,
    "Chunked buffer uploads and readback handle short tails",
    "[buffer][transfer]"
) {
    std::vector<uint8_t> input(1024);
    std::iota(input.begin(), input.end(), 0);
    // Small chunks exercise multiple submissions and a short final chunk.
    vkc::uploadBufferSync(ctx, device, input, 0, 127);
    std::vector<uint8_t> actual(1024);
    vkc::readBufferSync(ctx, device, actual, 0, 113);
    REQUIRE(actual == input);
    std::array<uint8_t, 5> patch{9, 8, 7, 6, 5};
    vkc::uploadBufferSync(ctx, device, patch, 1019, 3);
    std::copy(patch.begin(), patch.end(), input.begin() + 1019);
    vkc::readBufferSync(ctx, device, actual);
    REQUIRE(actual == input);
}

TEST_CASE_METHOD(
    BufferFixture,
    "One batch uploads two non-overlapping ranges",
    "[buffer][transfer]"
) {
    std::vector<uint8_t> input(1024);
    std::fill_n(input.begin(), 512, 0x42);
    std::fill(input.begin() + 512, input.end(), 0x73);
    {
        vkc::UploadBatch batch(allocator);
        ctx.submitAndWait([&](auto& cmd) {
            batch.upload(cmd, device, std::span(input).first(512));
            batch.upload(cmd, device, std::span(input).subspan(512), 512);
        });
    }
    std::vector<uint8_t> actual(1024);
    vkc::readBufferSync(ctx, device, actual, 0, 113);
    REQUIRE(actual == input);
}

TEST_CASE_METHOD(
    BufferFixture, "Buffers reject invalid sizes, usages and ranges", "[buffer]"
) {
    REQUIRE_THROWS_AS(
        vkc::Buffer(allocator, {0, vk::BufferUsageFlagBits::eStorageBuffer}),
        std::invalid_argument
    );
    std::vector<uint8_t> actual(1024);
    std::array<uint8_t, 5> patch{9, 8, 7, 6, 5};
    vkc::uploadBufferSync(ctx, device, {}, device.size());
    vkc::readBufferSync(ctx, device, {}, device.size());
    REQUIRE_THROWS_AS(
        vkc::uploadBufferSync(ctx, device, patch, 1020), std::out_of_range
    );
    REQUIRE_THROWS_AS(
        vkc::readBufferSync(ctx, device, actual, 1), std::out_of_range
    );
    REQUIRE_THROWS_AS(
        vkc::uploadBufferSync(ctx, device, patch, 0, 0), std::invalid_argument
    );
    REQUIRE_THROWS_AS(device.write(patch), std::logic_error);
    vkc::Buffer host(
        allocator,
        {16, vk::BufferUsageFlagBits::eUniformBuffer, vkc::MemoryAccess::Upload}
    );
    host.write(patch, 11);
    REQUIRE_THROWS_AS(host.write(patch, 12), std::out_of_range);
    REQUIRE_THROWS_AS(
        vkc::uploadBufferSync(ctx, host, patch), std::invalid_argument
    );
}

TEST_CASE_METHOD(
    BufferFixture,
    "Moving a buffer preserves its contents and transfers ownership",
    "[buffer]"
) {
    std::vector<uint8_t> input(1024);
    std::iota(input.begin(), input.end(), 0);
    vkc::uploadBufferSync(ctx, device, input);
    std::vector<uint8_t> actual(1024);
    vkc::Buffer host(
        allocator,
        {16, vk::BufferUsageFlagBits::eUniformBuffer, vkc::MemoryAccess::Upload}
    );
    auto oldHandle = device.handle();
    vkc::Buffer moved(std::move(device));
    REQUIRE(moved.handle() == oldHandle);
    REQUIRE(!device.handle());
    host = std::move(moved);
    REQUIRE(host.handle() == oldHandle);
    REQUIRE(!moved.handle());
    vkc::readBufferSync(ctx, host, actual);
    REQUIRE(actual == input);
}
