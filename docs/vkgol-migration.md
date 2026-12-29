# VkGol 迁移交接

目标是在 **VkGol 仓库**里把 `learn_vulkan` 作为 Git submodule 引入，复用
`vkcore` 和 `vkpresentation`。保留 VkGol 的 Slang shader、棋盘规则、交互和显示效果。
本文件是执行计划，尚未在 VkGol 完成迁移。

对照版本为 VkGol `c38b2e8` 和 learn_vulkan `3bdba6e`。执行时取后者最新的
`origin/main`，记录实际提交。下文路径默认相对 VkGol 根目录。
新库详细接口见 [使用指南](vulkan-core-refactor.md)。

## 1. 接入并固定版本

先检查 `git status --short`。交接时 VkGol 的 `src/core/Buffer.hpp` 有本地修改，
清理旧目录前先确认并保留用户改动。以下命令只在首次接入时执行。

```sh
git switch -c refactor/vkc
git submodule add -b main https://github.com/ZX-Ning/learn_vulkan.git third_party/learn_vulkan
git submodule update --init --remote --checkout third_party/learn_vulkan
git -C third_party/learn_vulkan rev-parse HEAD
git add .gitmodules third_party/learn_vulkan
git diff --cached --submodule=short
```

父仓库提交的是具体 SHA。`-b main` 指定主动升级时跟踪的分支。
其他开发者和 CI 使用 `git clone --recurse-submodules`，已有工作区执行
`git submodule update --init --recursive`。日常构建不加 `--remote`。
以后升级时确认子模块工作区干净，再执行上面的 `--remote --checkout` 命令，
检查 `git diff --submodule=log`，跑完验收后单独提交新的 gitlink。
共享库如需修复，先在上游提交并推送，再更新 VkGol 指针。

## 2. 修改 xmake

两个仓库的应用目标目前都叫 `learn_vulkan`。只包含子模块的两个库目录，
引入其根脚本会重复注册应用、ImGui 和 stb，还会引入 3D 资源依赖。
下面保留 VkGol 原来的目标名，兼容已有运行命令。沿用父项目的构建规则和警告设置。

```lua
add_rules("mode.debug", "mode.release")
set_policy("build.warning", true)
set_warnings("all", "extra")

includes("third_party/learn_vulkan/src/core")
includes("third_party/learn_vulkan/src/presentation")
add_requires("glm")
includes("third_party/") -- VkGol 自己的 ImGui 和 stb

target("learn_vulkan", function()
    set_kind("binary")
    set_languages("c17", "c++23")
    set_rundir(os.projectdir())
    add_files("src/*.cpp", "src/renderer/*.cpp")
    add_deps("vkpresentation", "imgui_vulkan_sdl3", "stb")
    add_packages("glm")
    add_defines("GLM_FORCE_DEPTH_ZERO_TO_ONE", "GLM_ENABLE_EXPERIMENTAL")
end)
```

- `vkpresentation` 公开依赖 `vkcore` 和 SDL3。`vkcore` 传递 Vulkan-Hpp、VMA、
  include 路径和宏。移除 VkGol 根脚本里重复的 Vulkan、VMA、SDL 配置。
  保留 ImGui 对象目标自身的后端宏，检查其 SDL 包与 presentation 解析到同一配置。
- 确认父项目 `third_party/xmake.lua` 只加载自己的依赖，避免通配加载子模块根目录。
- **先移走旧头文件，再编译应用。** 即使排除了旧 .cpp，`src/ImguiApp.cpp`
  里的 `#include "core/VulkanContext.hpp"` 也可能优先找到同目录下的旧实现。
  将旧 `src/core/vertex.hpp` 中的顶点定义和 `fullScreenQuadVertices` 留在
  VkGol 的 `src/renderer/Quad.hpp`，其余旧 core 在核对后移除。
  不要重复编译 `VmaUsage.cpp`。检查旧 `../core/` 引用和全局前置声明。
- 新头文件使用 `"core/VulkanContext.hpp"`、`"presentation/Presenter.hpp"`
  等路径。共享类型统一加 `vkc::`。先单独构建两个库，再迁移应用。

## 3. 按职责替换

| VkGol 原代码 | 迁移落点 |
| --- | --- |
| `main.cpp`、`WindowApp` | 用 `vkc::Window` 创建窗口。事件循环、按键、退出、ImGui 事件转发仍在 VkGol。先保留 `AppState`。 |
| `RenderApp::drawFrame`、`FrameContext` | 删除 acquire、fence、semaphore、命令池录制管理、submit、present 和 swapchain 重建代码。交给 `vkc::Presenter::draw`。 |
| `RenderApp::resetGOL`、`GOLPass` | 保留随机初始化、两个棋盘 buffer、compute pipeline、两组描述符和一张显示纹理。 |
| `RenderApp::record` | 保留显示 pipeline、四边形和纹理描述符。可先放在 RenderApp，后续按需拆 DisplayPass。 |
| `ImguiApp` | 去掉 `SwapChain&`，传入窗口、context、颜色格式和帧槽数。参考 [Imgui.cpp](../src/Imgui.cpp) 的后端初始化和格式更新，保留 VkGol 的控件。 |

先跑通清屏和窗口 resize，再接 compute，最后接四边形、ImGui 和 reset。
不引入本仓库的 Renderer、Scene、模型加载、深度图和后处理。

### 初始化和帧循环

```cpp
vkc::Window window(1280, 720, "VkGol");
auto desc = vkc::rendererContextDesc(window, true); // 验收时开启 validation
desc.device.requiredCapabilities.push_back(vkc::DeviceCapability::Int8Storage);
vkc::VulkanContext ctx(desc);
vkc::Presenter presenter(ctx, *window.getWindowPtr(), 2);
```

保留 `rendererContextDesc` 已配置的 Rendering、graphics + compute 队列、
surface 和 swapchain 扩展。当前 shader 使用 int8 存储和运算，缺少能力时应报告
设备选择失败。原始字段改用 `ctx.device()`、`ctx.allocator()`、`ctx.queue()` 等 getter。

下面的业务方法为建议接口，`presenter.draw` 和帧字段对应实际 API。

```cpp
// SDL 事件处理后，退出时跳过本帧
auto* ui = imgui.buildFrame(state);
if (state.resetGOLRequested) {
    ctx.device().waitIdle();
    resetGOL(state.golSize);
    updateGOLTextureDescriptor();
    state.resetGOLRequested = false;
}
presenter.draw([&](const vkc::PresentFrame& frame) {
    display.setColorFormat(frame.colorFormat);
    imgui.setColorFormat(frame.colorFormat);
    gol.record(frame.cmd);
    display.record(frame.cmd, frame.colorView, frame.extent, ui);
});
```

- 初始化用 `presenter.colorFormat()` 和 `presenter.frameCount()`。格式变化才重建相关
  graphics pipeline 和 ImGui Vulkan 资源。尺寸变化只更新 viewport、scissor 和变换。
- Presenter 已经开始录制，并负责交换链图像进入和离开 color attachment layout。
  回调内先完成 compute 和复制，再 beginRendering，绘制棋盘、ImGui，最后 endRendering。
  不自行 begin/end 命令缓冲。最小化或重建时回调可能跳过，此时不要推进模拟。
- 退出和异常清理时，在销毁 GPU 资源前等待设备空闲。先释放业务资源和 ImGui，
  再销毁 Presenter、context、窗口。若录制失败后要继续运行，避免提交前提前翻转
  逻辑状态，可在回调末尾标记已录制，等 draw 正常返回后再提交 CPU 侧状态。

## 4. 保持棋盘数据和 shader 契约

1. 用 `ctx.createBuffer` 分配 A、B，各 `size_t(width) * height` 字节，
   usage 为 StorageBuffer | TransferSrc | TransferDst。保留默认 64×64 和
   10% 存活概率，数据为 int8 的 0 或 1。初始 `current = 0`，用
   `vkc::uploadBufferSync` 把字节上传到 A。B 由第一次 dispatch 全量写入。
2. 用同一个 `vkc::BindingLayout` 声明 set 0 的 binding 0、1，均为 compute
   storage buffer。用 `layout.allocate(*ctx.descriptorPool())` 分配两套 set，
   `updateBufferBindings` 分别写入 A→B 和 B→A。pipeline layout 使用
   `layout.handle()` 及 offset 0、8 字节的 compute push constant。
3. 用 `vkc::decodeSpirv` 和 `vkc::createComputePipeline`，参考
   [ComputeTest.cpp](../src/ComputeTest.cpp)。当前 `gol.spv` 的入口为 `main`，
   Slang 源函数名为 `update`。传两个 uint32 的宽高，dispatch
   `((width + 15) / 16, (height + 15) / 16, 1)`。
4. `current` 指向本代输入，绑定 `sets[current]`；复制 **刚写完的**
   `buffers[current ^ 1]` 到纹理。每个成功录制并提交的模拟步只翻转一次。
   不使用 `frame.frameIndex` 选棋盘。reset 时恢复 A 为输入，重建资源并重写显示 set。
5. 在 VkGol 内用 `vkc::GpuImage`、`vkc::createImageView` 和 nearest sampler
   组成 `vkc::Texture`。保留 R8Unorm、TransferDst | Sampled、单 mip 单层。
   用 `*texture.view()` 和 `*texture.sampler()` 原生写入 set 0 binding 0
   的 combined image sampler。当前 BindingLayout 的更新助手只处理 buffer。
   存活值 1 采样后是 1/255，保留 shader 的 `value.r > 0` 判断。
6. `shader.spv` 使用 `vertMain`、`fragMain`。保留 pos/color/uv、顶点阶段
   64 字节矩阵、原始 quad 绘制方式和短边 95% 的居中正方形。用
   `vkc::createGraphicsPipeline` 设置一个匹配 frame.colorFormat 的 color target，
   无深度附件。保留背景色转换。

## 5. 同步检查表

沿用单队列和一张跨帧共享的显示纹理。以下各行按录制顺序执行，由 GOLPass 负责。
帧槽 fence 只保证该槽可复用，不能替代共享资源的跨帧依赖。

| 位置 | 源阶段和访问 | 目标阶段和访问 |
| --- | --- | --- |
| dispatch 前，覆盖上一代读写和复制 | ComputeShader + Transfer，ShaderRead/Write + TransferRead/Write | ComputeShader，ShaderRead/Write |
| dispatch 后，输出 buffer 即将被复制 | ComputeShader，ShaderWrite | Transfer，TransferRead |
| 复制前，显示图写入 | 首次 Undefined + None；以后 ShaderReadOnlyOptimal + FragmentShader + ShaderSampledRead | TransferDstOptimal + Transfer + TransferWrite |
| copyBufferToImage 后 | TransferDstOptimal + Transfer + TransferWrite | ShaderReadOnlyOptimal + FragmentShader + ShaderSampledRead |

前两行使用 `vk::MemoryBarrier2` 和 `cmd.pipelineBarrier2`。后两行使用
`vkc::imageBarrier`，范围为 color、mip 0、layer 0，数量各 1。记录纹理是否首次使用，
reset 新建纹理后重置标记。不要在每帧 waitIdle，也不要把模拟 dispatch 放进
dynamic rendering scope。参考 [Transfer.hpp](../src/core/Transfer.hpp)。

## 6. 验收与交付

在 VkGol 根目录运行。应用目标名按上文保留。

```sh
git submodule status
xmake f -m debug --toolchain=clang
xmake build vkcore
xmake build vkpresentation
(cd shaders && sh compile.sh)
spirv-dis shaders/gol.spv | grep -E 'OpEntryPoint|LocalSize|OpCapability'
spirv-dis shaders/shader.spv | grep OpEntryPoint
xmake build learn_vulkan
VK_LAYER_VALIDATE_SYNC=1 xmake run learn_vulkan
```

需要 Vulkan 1.3、支持所需 int8 特性的设备、SDL 显示环境和 Khronos validation layer。
重新编译 shader 需要 slangc，检查入口需要 SPIRV-Tools。已有可用 SPV 时可直接使用，
不要无意提交重编译产生的二进制差异。

- [ ] 启动日志确认实际设备和 validation 开启。构建只编译一份 VMA，无旧 core 引用。
- [ ] 用 64×64 全零棋盘，在中心放水平三连活细胞。第一代应为垂直三连，第二代回到水平。
      可用 `vkc::readBufferSync` 在提交后读回最新 buffer，逐字节比较，再确认显示无一代延迟。
- [ ] 恢复随机初始化，连续运行双帧槽。验证 UI 显隐、改大小、反复 reset、窗口缩放、
      最小化恢复、正常退出。棋盘居中且清晰，窗口 resize 不重置模拟。
- [ ] 检查无同步、layout、descriptor 生命周期及销毁顺序相关 validation 报错。
- [ ] 从干净的递归克隆重建，记录父仓库和子模块 SHA、GPU、测试结果和未验证项。

此前仅对 VkGol shader 和新 core 做过离屏两代 blinker 验证，读回像素均匹配。
完整窗口、UI 和 submodule 构建仍需在迁移后按本节复验。
