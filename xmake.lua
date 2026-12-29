add_rules("mode.debug", "mode.release")
set_policy("build.warning", true)
set_warnings("all", "extra")

includes("src/core")
includes("src/presentation")
add_requires("glm", "fastgltf")

option("tests", {default = false, showmenu = true, description = "Enable local unit and integration tests"})

includes("third_party/")

target("learn_vulkan", function()
    set_kind("binary")
    set_rundir(os.projectdir())
    set_languages("c17", "c++23")
    add_files("src/*.cpp", "src/assets/*.cpp", "src/renderer/*.cpp")
    add_deps("vkpresentation")
    add_packages("glm", "fastgltf")
    -- fastgltf's static Base64 code uses the bundled simdutf library.
    add_linkorders("fastgltf", "fastgltf_simdutf")
    add_deps("imgui_vulkan_sdl3", "stb")

    add_defines("GLM_FORCE_DEPTH_ZERO_TO_ONE", "GLM_ENABLE_EXPERIMENTAL")
    on_load(function(target)
        if (is_plat("mingw")) then target:add("links", "stdc++exp") end
    end)
end)

if has_config("tests") and os.isfile(path.join(os.scriptdir(), "test", "xmake.lua")) then
    includes("test")
end
