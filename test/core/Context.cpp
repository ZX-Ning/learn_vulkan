#include <algorithm>

#include "common/VulkanFixture.hpp"

TEST_CASE(
    "Headless device resolves optional capabilities and extension hooks",
    "[context]"
) {
    auto config = tests::graphicsConfig();
    // Optional extensions/features must not become universal requirements.
    config.device.optionalCapabilities = {
        vkc::DeviceCapability::Float16Storage,
        vkc::DeviceCapability::Int8Storage,
        vkc::DeviceCapability::DeviceScopeMemoryModel
    };
    config.device.extensions.push_back(
        {"VK_TEST_nonexistent_optional", false, {}, {}}
    );
    config.device.extensions.push_back(
        {vk::EXTExtendedDynamicStateExtensionName,
         false,
         [](const auto& device, const auto&) -> std::string {
             auto features = device.template getFeatures2<
                 vk::PhysicalDeviceFeatures2,
                 vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>();
             return features.template get<
                                vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>()
                            .extendedDynamicState
                      ? ""
                      : "extendedDynamicState is unavailable";
         },
         [](vkc::DeviceFeatureChain& chain) {
             chain.get<vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>()
                 .extendedDynamicState = true;
             chain.relink<vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>();
         }}
    );
    vkc::VulkanContext ctx(config);
    tests::ValidationMonitor monitor(ctx);
    REQUIRE(
        ctx.enabledDevice()
            .featureChain
            .isLinked<vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT>() ==
        ctx.enabledDevice().enabledExtension(
            vk::EXTExtendedDynamicStateExtensionName
        )
    );
    REQUIRE(!*ctx.surface());
    REQUIRE(
        !ctx.enabledDevice().enabledExtension(vk::KHRSwapchainExtensionName)
    );
    REQUIRE(!ctx.enabledDevice().unavailableOptional.empty());
    REQUIRE(
        ctx.enabledDevice().enabled(vkc::DeviceCapability::Float16Storage) ==
        ctx.capabilities().supports(vkc::DeviceCapability::Float16Storage)
    );
    REQUIRE(
        ctx.enabledDevice().enabled(vkc::DeviceCapability::Synchronization)
    );
}

TEST_CASE("Context rejects missing required extensions", "[context]") {
    auto impossible = tests::computeConfig();
    impossible.device.extensions = {
        {.name = "VK_TEST_required_missing", .check = {}, .enable = {}}
    };
    REQUIRE_THROWS_AS(vkc::VulkanContext{impossible}, std::runtime_error);
}

TEST_CASE_METHOD(
    tests::ComputeFixture,
    "Compute context does not require rendering or extensions",
    "[context]"
) {
    REQUIRE(!ctx.enabledDevice().enabled(vkc::DeviceCapability::Rendering));
    REQUIRE(ctx.enabledDevice().enabledExtensions.empty());
    ctx.submitAndWait([](auto&) {});
}

TEST_CASE_METHOD(
    tests::ComputeFixture,
    "GPU selection honors preference among eligible devices",
    "[context]"
) {
    auto computeConfig = tests::computeConfig();
    // Exercise real selection for both GPU preferences and neutral ordering.
    // Eligibility still includes all required capabilities before ranking.
    auto candidates = ctx.instance().enumeratePhysicalDevices();
    std::vector<vk::PhysicalDeviceProperties> eligible;
    for (const auto& candidate : candidates) {
        auto caps = vkc::queryDeviceCapabilities(candidate);
        if (std::holds_alternative<vkc::DevicePlan>(
                vkc::resolveDevice(candidate, caps, computeConfig.device)
            )) {
            eligible.push_back(caps.properties);
        }
    }
    REQUIRE(!eligible.empty());
    for (auto preference :
         {vkc::GpuPreference::Integrated,
          vkc::GpuPreference::Discrete,
          vkc::GpuPreference::None}) {
        computeConfig.gpuPreference = preference;
        vkc::VulkanContext selected(computeConfig);
        tests::ValidationMonitor monitor(selected);
        const auto& properties = selected.capabilities().properties;
        if (preference == vkc::GpuPreference::None) {
            REQUIRE(properties.deviceID == eligible.front().deviceID);
            REQUIRE(properties.vendorID == eligible.front().vendorID);
            REQUIRE(properties.deviceName == eligible.front().deviceName);
        }
        else {
            const auto preferredType =
                preference == vkc::GpuPreference::Integrated
                    ? vk::PhysicalDeviceType::eIntegratedGpu
                    : vk::PhysicalDeviceType::eDiscreteGpu;
            const bool available = std::any_of(
                eligible.begin(), eligible.end(), [&](const auto& device) {
                    return device.deviceType == preferredType;
                }
            );
            if (available) {
                CHECK(properties.deviceType == preferredType);
            }
        }
        selected.submitAndWait([](auto&) {});
    }
}
