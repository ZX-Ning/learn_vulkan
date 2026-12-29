if (is_plat("linux")) then
    add_requires("libsdl3", {configs = {wayland = true}})
else
    add_requires("libsdl3", {system = false})
end

target("vkpresentation", function()
    set_kind("static")
    set_languages("c++23")
    add_files("*.cpp")
    add_includedirs("..", {public = true})
    add_deps("vkcore", {public = true})
    add_packages("libsdl3", {public = true})
end)
