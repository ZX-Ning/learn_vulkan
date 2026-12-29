#include "common/VulkanFixture.hpp"
#include "core/BindingLayout.hpp"
#include "core/RenderPipeline.hpp"
#include "core/Transfer.hpp"
#include "utils.hpp"

TEST_CASE_METHOD(
    tests::ComputeFixture,
    "Compute specialization controls the output of a storage binding",
    "[compute][binding]"
) {
    const vkc::DescriptorBinding bindings[] = {
        {0,
         vk::DescriptorType::eStorageBuffer,
         vk::ShaderStageFlagBits::eCompute}
    };
    vkc::BindingLayout setLayout(ctx.device(), bindings);
    const auto handle = setLayout.handle();
    auto layout = ctx.device().createPipelineLayout(
        vk::PipelineLayoutCreateInfo{}.setSetLayouts(handle)
    );
    auto shader = vkc::decodeSpirv(readFile("test/shaders/buffer.spv"));
    uint32_t factor = 13;
    std::array entries{vk::SpecializationMapEntry{7, 0, sizeof(factor)}};
    vkc::ComputePipelineDesc desc{
        .layout = *layout,
        .shader = {
            .spirv = shader,
            .entryPoint = "main",
            .specialization = {entries, objectAsRawBytes(factor)}
        }
    };

    SECTION("empty entry point") {
        desc.shader.entryPoint.clear();
        REQUIRE_THROWS_AS(
            vkc::createComputePipeline(ctx.device(), desc),
            std::invalid_argument
        );
    }
    SECTION("specialization outside data") {
        entries[0].offset = sizeof(factor);
        REQUIRE_THROWS_AS(
            vkc::createComputePipeline(ctx.device(), desc),
            std::invalid_argument
        );
    }
    SECTION("dispatch with a custom factor") {
        auto cache = ctx.device().createPipelineCache({});
        auto pipeline = vkc::createComputePipeline(ctx.device(), desc, cache);

        auto output = ctx.createBuffer(
            {1024,
             vk::BufferUsageFlagBits::eStorageBuffer |
                 vk::BufferUsageFlagBits::eTransferSrc}
        );
        auto set = setLayout.allocate(*ctx.descriptorPool());
        const vkc::BufferBinding writes[] = {{0, output}};
        setLayout.updateBufferBindings(*set, writes);
        ctx.submitAndWait([&](auto& cmd) {
            cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *pipeline);
            cmd.bindDescriptorSets(
                vk::PipelineBindPoint::eCompute, *layout, 0, *set, {}
            );
            cmd.dispatch(32, 1, 1);
        });
        std::vector<uint32_t> result(256);
        vkc::readBufferSync(
            ctx,
            output,
            {reinterpret_cast<uint8_t*>(result.data()),
             result.size() * sizeof(uint32_t)}
        );
        for (uint32_t i = 0; i < result.size(); ++i) {
            REQUIRE(result[i] == i * factor);
        }
    }
}
