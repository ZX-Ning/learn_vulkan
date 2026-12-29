#include "common/VulkanFixture.hpp"
#include "core/RenderPipeline.hpp"
#include "renderer/ForwardRenderLayout.hpp"
#include "renderer/vertex.hpp"
#include "utils.hpp"

TEST_CASE_METHOD(
    tests::GraphicsFixture,
    "Forward shader creates pipelines with and without depth",
    "[renderer][pipeline]"
) {
    auto graphicsWords = vkc::decodeSpirv(readFile("shaders/shader.spv"));
    std::array colors{
        vkc::ColorTargetDesc{.format = vk::Format::eR8G8B8A8Unorm}
    };
    ForwardRenderLayout graphicsLayout(ctx);
    std::array bindings{ModelVertex::bindingDescription()};
    auto attributes = ModelVertex::attributeDescriptions();
    vkc::GraphicsPipelineDesc graphicsDesc{
        .layout = *graphicsLayout.pipelineLayout,
        .vertex =
            {.spirv = graphicsWords,
             .entryPoint = "vertMain",
             .specialization = {}},
        .fragment =
            {.spirv = graphicsWords,
             .entryPoint = "fragMain",
             .specialization = {}},
        .vertexBindings = bindings,
        .vertexAttributes = attributes,
        .colorTargets = colors
    };
    auto graphics = vkc::createGraphicsPipeline(ctx.device(), graphicsDesc);
    REQUIRE(bool(*graphics));
    graphicsDesc.depthFormat = vk::Format::eD32Sfloat;
    graphicsDesc.depthStencil.depthTestEnable = true;
    graphicsDesc.depthStencil.depthWriteEnable = true;
    graphicsDesc.depthStencil.depthCompareOp = vk::CompareOp::eLess;
    graphicsDesc.rasterization.cullMode = vk::CullModeFlagBits::eBack;
    auto graphicsWithDepth =
        vkc::createGraphicsPipeline(ctx.device(), graphicsDesc);
    REQUIRE(bool(*graphicsWithDepth));
}
