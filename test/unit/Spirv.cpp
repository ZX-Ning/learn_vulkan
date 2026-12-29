#include <algorithm>
#include <array>
#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <cstring>
#include <stdexcept>

#include "core/RenderPipeline.hpp"

namespace {
// decodeSpirv checks the header and copies words, not shader semantics.
constexpr std::array<uint32_t, 6> words{
    0x07230203, 0x00010000, 0, 1, 0, 0x00010000
};
}  // namespace

TEST_CASE(
    "SPIR-V decoding preserves words from an unaligned byte span", "[spirv]"
) {
    alignas(uint32_t) std::array<uint8_t, sizeof(words) + 1> storage{};
    std::memcpy(storage.data() + 1, words.data(), sizeof(words));

    const auto decoded = vkc::decodeSpirv(std::span(storage).subspan(1));
    REQUIRE(decoded.size() == words.size());
    CHECK(std::ranges::equal(decoded, words));
}

TEST_CASE("SPIR-V decoding rejects incomplete or corrupt headers", "[spirv]") {
    std::array<uint8_t, sizeof(words)> storage{};
    std::memcpy(storage.data(), words.data(), sizeof(words));
    std::span<uint8_t> bytes(storage);

    SECTION("empty input") {
        bytes = {};
    }
    SECTION("four complete words") {
        bytes = bytes.first(16);
    }
    SECTION("complete header followed by a partial word") {
        bytes = bytes.first(21);
    }
    SECTION("wrong magic in a complete header") {
        bytes[0] ^= 1;
    }

    REQUIRE_THROWS_AS(vkc::decodeSpirv(bytes), std::invalid_argument);
}
