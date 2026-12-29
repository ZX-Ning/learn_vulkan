add_requires("vulkan-hpp", "vulkan-memory-allocator")

target("vkcore", function()
    set_kind("static")
    set_languages("c++23")
    add_files("*.cpp")
    add_includedirs("..", {public = true})
    add_packages("vulkan-hpp", "vulkan-memory-allocator", {public = true})
    add_defines("VK_NO_PROTOTYPES", "VULKAN_HPP_NO_CONSTRUCTORS",
                "VULKAN_HPP_DISPATCH_LOADER_DYNAMIC=1",
                "VMA_STATIC_VULKAN_FUNCTIONS=0", "VMA_DYNAMIC_VULKAN_FUNCTIONS=1",
                {public = true})
end)
