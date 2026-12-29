#include "core/DeviceConfig.hpp"

#include <catch2/catch_test_macros.hpp>

namespace {
using vkc::DeviceCapability;
using vkc::DeviceErrors;
using vkc::DevicePlan;
using Queue = vk::QueueFlagBits;

struct DeviceConfigFixture {
    vkc::DeviceCapabilities caps{};
    vkc::DeviceRequirements request{};

    DeviceConfigFixture() {
        caps.properties.apiVersion = vk::ApiVersion13;
        caps.queues.push_back({.queueFlags = Queue::eCompute, .queueCount = 1});
    }

    vkc::DeviceResolution resolve() const {
        // No surface or driver-backed extension checks in this fixture.
        return vkc::resolveDevice(
            vk::raii::PhysicalDevice{nullptr}, caps, request
        );
    }
};
}  // namespace

TEST_CASE_METHOD(
    DeviceConfigFixture, "Reject invalid device requirements", "[device]"
) {
    SECTION("Vulkan 1.2") {
        caps.properties.apiVersion = vk::ApiVersion12;
    }
    SECTION("empty queue flags") {
        request.queueFlags = {};
    }
    SECTION("no queues") {
        caps.queues.clear();
    }
    SECTION("required synchronization2 missing") {
        request.requiredCapabilities = {DeviceCapability::Synchronization};
    }
    SECTION("queue family has zero queues") {
        caps.queues.front().queueCount = 0;
    }
    SECTION("required extension missing") {
        request.extensions.push_back(
            {.name = "VK_TEST_missing", .check = {}, .enable = {}}
        );
    }
    SECTION("presentation without a surface") {
        request.present = true;
        caps.extensions.emplace_back(vk::KHRSwapchainExtensionName);
        request.extensions.push_back(
            {.name = vk::KHRSwapchainExtensionName, .check = {}, .enable = {}}
        );
    }

    auto result = resolve();
    REQUIRE(std::holds_alternative<DeviceErrors>(result));
    CHECK_FALSE(std::get<DeviceErrors>(result).empty());
}

TEST_CASE_METHOD(
    DeviceConfigFixture,
    "Duplicate supported extensions are rejected before a second enable",
    "[device][extension]"
) {
    const std::string name = "VK_TEST_duplicate";
    caps.extensions.push_back(name);
    int calls = 0;
    const vkc::ExtensionRequest ext{
        .name = name, .check = {}, .enable = [&](auto&) { ++calls; }
    };
    request.extensions = {ext, ext};
    CHECK(std::holds_alternative<DeviceErrors>(resolve()));
    CHECK(calls <= 1);
}

TEST_CASE_METHOD(
    DeviceConfigFixture,
    "A single queue family must support all requested operations",
    "[device][queue]"
) {
    request.queueFlags = Queue::eGraphics | Queue::eCompute;
    caps.queues.push_back({.queueFlags = Queue::eGraphics, .queueCount = 1});
    REQUIRE(std::holds_alternative<DeviceErrors>(resolve()));

    caps.queues.push_back({.queueFlags = request.queueFlags, .queueCount = 1});
    auto result = resolve();
    REQUIRE(std::holds_alternative<DevicePlan>(result));
    CHECK(std::get<DevicePlan>(result).queueFamilyIndex == 2);
}

TEST_CASE_METHOD(
    DeviceConfigFixture,
    "Rendering enables synchronization exactly once",
    "[device][features]"
) {
    caps.features11.shaderDrawParameters = true;
    caps.features13.dynamicRendering = true;
    caps.features13.synchronization2 = true;
    request.requiredCapabilities = {DeviceCapability::Rendering};
    SECTION("implicit synchronization") {}
    SECTION("also requested explicitly") {
        request.optionalCapabilities = {
            DeviceCapability::Synchronization, DeviceCapability::Rendering
        };
    }

    auto result = resolve();
    REQUIRE(std::holds_alternative<DevicePlan>(result));
    const auto& plan = std::get<DevicePlan>(result);
    CHECK(plan.enabled(DeviceCapability::Rendering));
    CHECK(plan.enabled(DeviceCapability::Synchronization));
    CHECK(plan.enabledCapabilities.size() == 2);
    CHECK(plan.featureChain.get<vk::PhysicalDeviceVulkan11Features>()
              .shaderDrawParameters);
    const auto& f13 =
        plan.featureChain.get<vk::PhysicalDeviceVulkan13Features>();
    CHECK(f13.synchronization2);
    CHECK(f13.dynamicRendering);
}

TEST_CASE_METHOD(
    DeviceConfigFixture,
    "Int8 storage requires all three feature bits",
    "[device][features]"
) {
    auto& f = caps.features12;
    f.shaderInt8 = f.storageBuffer8BitAccess =
        f.uniformAndStorageBuffer8BitAccess = true;
    request.requiredCapabilities = {DeviceCapability::Int8Storage};
    REQUIRE(std::holds_alternative<DevicePlan>(resolve()));

    SECTION("no int8 arithmetic") {
        f.shaderInt8 = false;
    }
    SECTION("no storage access") {
        f.storageBuffer8BitAccess = false;
    }
    SECTION("no uniform and storage access") {
        f.uniformAndStorageBuffer8BitAccess = false;
    }
    CHECK(std::holds_alternative<DeviceErrors>(resolve()));
}

TEST_CASE_METHOD(
    DeviceConfigFixture,
    "An incomplete optional float16 bundle leaves no enabled bits",
    "[device][features]"
) {
    caps.features12.shaderFloat16 = true;
    caps.features11.storageBuffer16BitAccess = true;
    caps.features11.uniformAndStorageBuffer16BitAccess = false;
    request.optionalCapabilities = {DeviceCapability::Float16Storage};

    auto result = resolve();
    REQUIRE(std::holds_alternative<DevicePlan>(result));
    const auto& plan = std::get<DevicePlan>(result);
    CHECK_FALSE(plan.enabled(DeviceCapability::Float16Storage));
    CHECK(plan.unavailableOptional.size() == 1);
    const auto& f11 =
        plan.featureChain.get<vk::PhysicalDeviceVulkan11Features>();
    CHECK_FALSE(f11.storageBuffer16BitAccess);
    CHECK_FALSE(f11.uniformAndStorageBuffer16BitAccess);
    CHECK_FALSE(plan.featureChain.get<vk::PhysicalDeviceVulkan12Features>()
                    .shaderFloat16);
}

TEST_CASE_METHOD(
    DeviceConfigFixture,
    "Required float16 storage needs the complete feature bundle",
    "[device][features]"
) {
    request.requiredCapabilities = {DeviceCapability::Float16Storage};
    caps.features12.shaderFloat16 = true;
    caps.features11.storageBuffer16BitAccess = true;
    REQUIRE(std::holds_alternative<DeviceErrors>(resolve()));

    caps.features11.uniformAndStorageBuffer16BitAccess = true;
    auto result = resolve();
    REQUIRE(std::holds_alternative<DevicePlan>(result));
    CHECK(
        std::get<DevicePlan>(result).enabled(DeviceCapability::Float16Storage)
    );
}

TEST_CASE_METHOD(
    DeviceConfigFixture,
    "Extension checks gate feature chain changes",
    "[device][extension]"
) {
    using Features = vk::PhysicalDeviceExtendedDynamicStateFeaturesEXT;
    const std::string name = vk::EXTExtendedDynamicStateExtensionName;
    bool checked = false;
    bool enabled = false;
    std::string reason;
    request.extensions.push_back(
        {.name = name,
         .required = false,
         .check =
             [&](const auto&, const auto&) {
                 checked = true;
                 return reason;
             },
         .enable =
             [&](vkc::DeviceFeatureChain& chain) {
                 enabled = true;
                 chain.relink<Features>();
                 chain.get<Features>().extendedDynamicState = true;
             }}
    );

    SECTION("unadvertised extension skips check") {}
    SECTION("advertised but missing a feature") {
        caps.extensions.push_back(name);
        reason = "feature unavailable";
    }
    SECTION("supported extension") {
        caps.extensions.push_back(name);
    }

    auto result = resolve();
    REQUIRE(std::holds_alternative<DevicePlan>(result));
    const auto& plan = std::get<DevicePlan>(result);
    const bool supported = !caps.extensions.empty() && reason.empty();
    CHECK(checked == !caps.extensions.empty());
    CHECK(enabled == supported);
    CHECK(plan.enabledExtension(name) == supported);
    CHECK(plan.unavailableOptional.empty() == supported);
    CHECK(plan.featureChain.isLinked<Features>() == supported);
    CHECK(
        bool(plan.featureChain.get<Features>().extendedDynamicState) ==
        supported
    );
}
