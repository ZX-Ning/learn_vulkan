<!--This document is AI generated-->

# Using the Vulkan core and renderer

`src/core` provides device setup, GPU resources, pipeline creation, descriptor
bindings, and transfers. `src/renderer` uses those building blocks to render a
scene and present it through SDL. The windowed application and the standalone
compute example show the two ways to use the core. [App.cpp](../src/App.cpp) ·
[ComputeTest.cpp](../src/ComputeTest.cpp)

## Library targets

Both libraries use the `vkc` namespace and C++23. The application owns the
scene, vertex formats, ImGui integration and render passes.

- For compute or offscreen rendering, include [src/core](../src/core/xmake.lua)
  in xmake and use `add_deps("vkcore")`. This exports the include path,
  Vulkan-Hpp, VMA and their required preprocessor definitions.
- For SDL windows, also include [src/presentation](../src/presentation/xmake.lua)
  and use `add_deps("vkpresentation")`. This brings in SDL3 and `vkcore`.
  Include `"presentation/Window.hpp"` and `"presentation/Presenter.hpp"`
  alongside `"core/VulkanContext.hpp"`.

## Build and run

Run these commands from the repository root. The regular target uses a C++23
compiler, xmake, and a Vulkan 1.3 driver. Debug mode enables
`VK_LAYER_KHRONOS_validation` in both entry points. Install the Khronos validation
layer for a debug run, or configure with `-m release` to run with validation
disabled.

```sh
xmake f -m debug
xmake build
xmake run learn_vulkan                       # Open the default cube scene
xmake run learn_vulkan /path/to/model.glb      # Also accepts .gltf
xmake run learn_vulkan --compute             # Run vector addition headlessly
```

The compute entry point runs without SDL window initialization or a display
server. It reports success after comparing all 10,240 GPU results with CPU
results. `xmake run` starts from the project root so both paths resolve their
shader and asset paths. Use a model path directly and keep a `.gltf` file's
external buffers and images alongside it in their original relative locations.
The repository includes the SPIR-V binaries. After editing application shaders,
regenerate them with `shaders/compile.sh` using `slangc`. For ImGui shaders, run
`(cd shaders/imgui && sh compile.sh)`. [Build configuration](../xmake.lua) ·
[Application shader script](../shaders/compile.sh)

## Device capabilities, requirements and creation plans

`VulkanContext` depends on Vulkan-Hpp and VMA, with no SDL/window requirement.
The baseline is Vulkan 1.3. Core-promoted functionality uses Vulkan 1.1/1.2/1.3
feature structures rather than requiring the legacy extension names.

```cpp
vkc::ContextDesc desc;
desc.validation = true;
desc.device.queueFlags = vk::QueueFlagBits::eCompute;
desc.device.requiredCapabilities = {vkc::DeviceCapability::Synchronization};
desc.device.optionalCapabilities = {vkc::DeviceCapability::Float16Storage};
vkc::VulkanContext ctx(desc); // No surface, presentation or graphics requirements.
```

- `queryDeviceCapabilities` collects properties, queues, extensions and core features.
- `DeviceRequirements` declares required/optional capability bundles and extensions.
  Public configuration uses `DeviceCapability` rather than individual Vulkan bits:

  | Capability             | Required Vulkan bits                                                        |
  | ---------------------- | --------------------------------------------------------------------------- |
  | Synchronization        | synchronization2                                                            |
  | Rendering              | synchronization2, dynamicRendering, shaderDrawParameters                    |
  | Int8Storage            | shaderInt8, storageBuffer8BitAccess, uniformAndStorageBuffer8BitAccess      |
  | Float16Storage         | shaderFloat16, storageBuffer16BitAccess, uniformAndStorageBuffer16BitAccess |
  | DeviceScopeMemoryModel | vulkanMemoryModel, vulkanMemoryModelDeviceScope                             |

  A bundle is supported only if every constituent bit is available. Required
  bundles reject the device when incomplete; optional bundles enable all bits or
  none. Accepted bundles are combined when creating core feature structures.
  Rendering also exposes Synchronization in the enabled capability set. Int8/16
  storage covers storage and uniform buffers, not push constants or stage I/O.

- `resolveDevice` returns `std::variant<DevicePlan, DeviceErrors>`: an owned
  creation plan on success, or rejection reasons on failure.
  A single queue family must satisfy all requested flags and optional presentation.
- `ctx.capabilities()` describes support. `ctx.enabledDevice()` describes what was
  enabled, including unavailable optional capabilities. Bits outside accepted capability bundles are
  disabled. `ContextDesc::gpuPreference` selects Discrete (default), Integrated,
  or None. Ranking happens only among eligible devices. If the preferred type is
  unavailable, another integrated/discrete GPU is preferred over other device
  types. Equal scores keep enumeration order; None picks the first eligible device.

  ```cpp
  desc.gpuPreference = vkc::GpuPreference::Integrated;
  ```

- Extension adapters supply `check(device, capabilities)` and `enable(chain)`.
  The check returns a diagnostic on failure. `DeviceFeatureChain` is a type alias
  for Vulkan-Hpp `vk::StructureChain`, with core 1.0/1.1/1.2/1.3 feature structures
  and the currently supported extended-dynamic-state structure. DevicePlan unlinks
  the optional extension node by default. Adapters modify fields with `get<T>()`
  and activate supported optional nodes with `relink<T>()`. Do not assign an entire
  feature structure because that would overwrite the pNext links. Vulkan-Hpp owns
  the structures and maintains links across copies/moves; no custom linked list
  or virtual node allocation is used. New extension feature types require updating
  the alias and default unlink list; dynamic chain storage can be reconsidered if
  the number of extensions grows.
- Adapters must validate extension-specific feature bits, property limits and
  dependencies and declare dependent extensions. The library deliberately does
  not implement a registry covering every Vulkan extension. Unknown extension
  names can still be required/preferred without an adapter when no extra feature
  bits are needed. The chain types are fixed at compile time; duplicate extension requests are rejected.
- Application-specific matrix types and dimensions belong in GEMM adapters.
- `rendererContextDesc(window, validation)` adds SDL instance extensions, a
  surface callback, the required swapchain extension and `Rendering` capability.
  It requests one queue family with graphics, compute, and presentation support.
  The callback uses the window during construction. Keep the window alive until
  the context and its surface are destroyed. [VulkanSetup.cpp](../src/presentation/VulkanSetup.cpp)
- Surface format selection belongs to Swapchain; pipeline creation receives its
  color format explicitly. Memory-budget allocation flags are used only when that
  optional extension was enabled.

Context privately owns its Vulkan objects and exposes borrowed const accessors.
Native handles must not be manually destroyed. Devices/allocators must outlive
all resources. The context logs the selected device and validation status at
startup. [VulkanContext.hpp](../src/core/VulkanContext.hpp) ·
[DeviceConfig.hpp](../src/core/DeviceConfig.hpp)

## Buffer, image, view and sampler ownership

Use `ctx.createBuffer(desc)` to allocate a move-only `Buffer`. The caller owns
the returned buffer and keeps the context alive. `BufferDesc::usage` declares
what Vulkan will do with the buffer. `BufferDesc::memory` selects its CPU access
policy. `Device` is the default, `Upload` allows `write()`, and `Readback` allows
`read()`. The CPU access methods check bounds and flush or invalidate
noncoherent memory. Wait for GPU accesses before overwriting or destroying the
buffer. [Buffer.hpp](../src/core/Buffer.hpp)

For example, with a `std::span<const uint8_t> inputBytes` and a context with
`Synchronization` enabled, create and initialize a storage buffer as follows.

```cpp
auto input = ctx.createBuffer({
    .size = inputBytes.size_bytes(),
    .usage = vk::BufferUsageFlagBits::eStorageBuffer |
             vk::BufferUsageFlagBits::eTransferDst,
});
vkc::uploadBufferSync(ctx, input, inputBytes);
```

`GpuImage` is a move-only VMA image owner with value-owned ImageDesc metadata:
format, extent, mips, array layers, samples, type, tiling and usage. Images start
in Undefined layout. `createImageView` returns an independent RAII image view;
`device.createSampler` returns an independent sampler that can serve many images.
All views and GPU accesses must end before their image is destroyed/reassigned.

`Texture` optionally composes an image, view and sampler, with safe destruction
and move-assignment order. It has no staging, descriptor bindings or upload policy.
See the renderer's presets for sampled sRGB, depth, and floating-point render
targets. [Image.hpp](../src/core/Image.hpp) · [Texture.hpp](../src/core/Texture.hpp) ·
[Textures.cpp](../src/renderer/Textures.cpp)

## Command pools and asynchronous submission

Use `ctx.createCommandPool()` for independent recording. The pool uses the
context's queue family. `pool.allocate()` returns one primary Vulkan-Hpp RAII
command buffer and `pool.allocate(count)` returns a vector. The context must
outlive the pool, and the pool must outlive its buffers and slots. Only call
`pool.reset()` after all work from that pool has finished.

For repeated submissions, enable `DeviceCapability::Synchronization` (included
in `Rendering`) and keep the default `eResetCommandBuffer` pool flag.
Each [CommandSlot](../src/core/Command.hpp) reuses one buffer and fence.

```cpp
auto pool = ctx.createCommandPool();
vkc::CommandSlot slot(ctx, pool);
// dst has transfer destination usage and a size divisible by four.
const vkc::CommandRecorder clear = [&](vk::raii::CommandBuffer& cmd) {
    cmd.fillBuffer(dst.handle(), 0, dst.size(), 0);
};
if (slot.trySubmit(clear)) {
    // The callback has run. The GPU may still be writing dst.
    slot.wait();
}
```

- `submit(record)` waits for prior use of this slot, records inline and submits.
  `trySubmit(record)` returns false without calling the recorder if busy.
  Both propagate recording exceptions and allow retry.
- `ready()` polls the fence. `wait()` and slot destruction drain pending work.
  Keep resources, including upload staging, alive through completion. Record
  barriers for dependent GPU accesses. The slot adds none.
- The optional second argument, `SubmitDesc`, borrows spans of
  `vk::SemaphoreSubmitInfo` for waits and signals during submission.
  [Presenter](../src/presentation/Presenter.cpp) uses a dedicated pool and
  one slot per frame, with presentation semaphores indexed by swapchain image.
- Give parallel recording threads separate pools. The context still has one
  queue. Serialize submissions and presentation on that queue, including calls
  from `submitAndWait`. To record on workers and submit later on one thread,
  allocate raw RAII command buffers instead of using slots.

## Transfers and command recording

`submitAndWait(record)` owns a temporary command buffer and completion fence. The
callback records commands only; referenced resources must survive through the
whole call. Queue and command-pool access requires external host synchronization.
Recording exceptions occur before submission. Device-loss recovery is outside
this helper's scope.

Choose a transfer API based on who submits the commands.

| API                                      | Use                                                                                                                              |
| ---------------------------------------- | -------------------------------------------------------------------------------------------------------------------------------- |
| `uploadBufferSync(ctx, dst, bytes)`      | Upload to a buffer with `eTransferDst` and wait for completion.                                                                  |
| `readBufferSync(ctx, src, bytes)`        | Copy from a buffer with `eTransferSrc` to staging and wait before reading into the CPU span.                                     |
| `uploadImageSync(ctx, dst, bytes, desc)` | Upload a region to an image with `eTransferDst` and apply the supplied before/after states.                                      |
| `UploadBatch::upload(cmd, ...)`          | Record transfers alongside other work in an existing command buffer. Keep the batch and destinations alive until GPU completion. |

The synchronous helpers submit to the context's queue and wait for their own
fences. The buffer helpers accept byte offsets and a configurable chunk size for
staging. `readBufferSync()` inserts a barrier before the copy and a transfer to
host dependency after it. Call it directly after `submitAndWait()` on the same
context. Synchronize work from other queues before using the helper.
`UploadBatch` owns staging, so create it outside the recording callback. For
recorded buffer uploads, insert the dependency required by the next use, such
as transfer write to compute storage read. [Transfer.hpp](../src/core/Transfer.hpp) ·
[Transfer.cpp](../src/core/Transfer.cpp)

```cpp
vkc::UploadBatch batch(ctx.allocator());
ctx.submitAndWait([&](auto& cmd) {
    batch.upload(cmd, image, pixels, vkc::ImageUploadDesc{
        .region = {
            .imageSubresource = {vk::ImageAspectFlagBits::eColor, 0, 0, 1},
            .imageExtent = image.desc().extent
        },
        .after = {vk::ImageLayout::eGeneral,
                  vk::PipelineStageFlagBits2::eComputeShader,
                  vk::AccessFlagBits2::eShaderRead}
    });
});
```

Image uploads accept explicit buffer pitch/offset, mip/layer/extent/offset, prior
layout/stage/access and final layout/stage/access. They transition only the supplied
mip and layers through TransferDst. Repeated or partial updates must provide the
actual prior state; Undefined discards contents of the selected subresources.
`imageBarrier` also accepts an explicit range and before/after states. Synchronization2 must be enabled when recording these barriers. There is
no implicit state tracking or queue-family ownership transfer.

The initial upload helper supports selected uncompressed color formats (listed
in `pixelBytes`), single-sample images, one mip per region and multiple array
layers. It validates pitches, offsets, dimensions, byte requirements and usage.
Compressed, depth/stencil and multiplanar uploads require separate format-aware
handling; raw Vulkan recording remains available. Image uploads currently stage
one whole supplied region rather than splitting it into bounded chunks.

## Descriptor bindings and pipelines

`BindingLayout` copies `DescriptorBinding` declarations and owns the Vulkan
descriptor set layout. Declare each binding's number, descriptor type, and shader
stage visibility. Each binding has one descriptor. Binding numbers can be
sparse. `allocate(pool)` returns an RAII descriptor set from the supplied pool,
which must support freeing individual sets and outlive its sets. The context's
pool supports this. You can allocate multiple sets from one layout to bind
different resources with the same schema. [BindingLayout.hpp](../src/core/BindingLayout.hpp)

`updateBufferBindings()` uses the type declared in the layout for uniform and
storage buffer bindings. It validates buffer usage and byte bounds. The default
range covers the remaining bytes from the binding's offset. This updates the
descriptor set's buffer references. Use the transfer helpers or `Buffer::write()`
for buffer contents. Keep the buffers alive while the GPU uses them and wait for
pending uses before updating the set. Renderer image descriptors use Vulkan-Hpp
directly. [BindingLayout.cpp](../src/core/BindingLayout.cpp) ·
[FrameContext.cpp](../src/renderer/FrameContext.cpp)

Creation takes a borrowed RAII device and returns a move-only RAII pipeline.
Shader stages borrow aligned SPIR-V words, accept explicit entry-point names and
specialization data. `decodeSpirv` safely converts byte-oriented file input.

Graphics descriptions expose vertex input, assembly, rasterization, multisampling,
depth/stencil and per-color-target formats/blending. Viewport/scissor are dynamic.
`createGraphicsPipeline()` and `createComputePipeline()` take a compatible
pipeline layout and an optional RAII pipeline cache. Use `BindingLayout::handle()`
or a native descriptor set layout handle when creating a `vk::raii::PipelineLayout`.
The array order sets the shader's `set` numbers, and push constant ranges specify
which stages can access the bytes. Descriptor sets and pipeline layouts are
independently owned. [RenderPipeline.hpp](../src/core/RenderPipeline.hpp)

## Record a compute dispatch

The vector-add shader uses set 0, bindings 0/1/2, and a `uint32_t` push constant
for the element count. The example creates `bufferA` and `bufferB` with
`eStorageBuffer | eTransferDst`, and `bufferC` with
`eStorageBuffer | eTransferSrc`. With those buffers and the headless context,
declare the bindings and prepare the descriptor set as follows.
[ComputeTest.cpp](../src/ComputeTest.cpp) · [compute.slang](../shaders/compute.slang)

```cpp
constexpr auto storage = vk::DescriptorType::eStorageBuffer;
constexpr auto compute = vk::ShaderStageFlagBits::eCompute;
const std::array declarations{
    vkc::DescriptorBinding{0, storage, compute},
    vkc::DescriptorBinding{1, storage, compute},
    vkc::DescriptorBinding{2, storage, compute},
};
const vkc::BindingLayout bindings(ctx.device(), declarations);
const auto set = bindings.allocate(*ctx.descriptorPool());
const std::array buffers{
    vkc::BufferBinding{0, bufferA},
    vkc::BufferBinding{1, bufferB},
    vkc::BufferBinding{2, bufferC},
};
bindings.updateBufferBindings(*set, buffers);
```

Pass `bindings.handle()` as the first set layout to `createPipelineLayout()` and
declare a four-byte compute push constant range at offset zero. Then pass that
pipeline layout and decoded `shaders/compute.spv` to `createComputePipeline()`.

The example keeps `UploadBatch` alive across `submitAndWait()`. It records two
copies, one transfer-write to compute-storage-read barrier, and the dispatch in
that submission. The recording code uses the prepared pipeline and set.

```cpp
cmd.bindPipeline(vk::PipelineBindPoint::eCompute, *pipeline);
cmd.bindDescriptorSets(
    vk::PipelineBindPoint::eCompute, *pipelineLayout, 0, *set, {}
);
cmd.pushConstants<uint32_t>(
    *pipelineLayout, vk::ShaderStageFlagBits::eCompute, 0, elementCount
);
cmd.dispatch(groupCount, 1, 1);
```

`dispatch()` takes workgroup counts. For this shader, a workgroup has 64 invocations,
so `groupCount = (elementCount + 63) / 64`. The shader checks the element index.
Keep pipeline, layout, set, buffers, and staging alive through completion, then
call `readBufferSync()` for C. Between dependent dispatches on the same queue,
record a `vk::MemoryBarrier2` with compute shader stages on both sides and the
access masks for the actual uses, such as shader storage write to shader storage
read. Use `vk::BufferMemoryBarrier2` when the memory dependency targets a
particular buffer range. The recording code also works on a render frame's
command buffer when placed outside an active rendering scope. [ComputeTest.cpp](../src/ComputeTest.cpp)

## Set up a renderer

`App` is the reference for initialization and teardown. Create a `Window`, make
the context with `rendererContextDesc()`, and construct a `Presenter` with the
same SDL window. Create `ForwardRenderLayout` before loading the model, since
`ModelLoader` uses its `materialSetLayout` to allocate material sets. Put the
loaded model in a `Scene::objects` entry and construct `Renderer` using the
presenter's frame count. Keep the layout, context, and scene resources alive
through rendering. [App.cpp](../src/App.cpp) · [ModelLoader.hpp](../src/assets/ModelLoader.hpp)

`Scene` holds the camera, view, and instances of shared models. A `RenderObject`
adds placement, scale, and rotation. A `Model` contains primitives, each with a
mesh and material. The mesh refers to vertex and index buffers. The material
refers to a texture and its descriptor set. `ForwardPass` owns the pipeline shared
by these draws. The glTF loader is intended for static triangles. It bakes node
transforms into geometry and uses base-color texture, base-color factor, and
vertex color with the current unlit shader. [Scene.hpp](../src/renderer/Scene.hpp) ·
[Model.hpp](../src/renderer/Model.hpp) · [GltfLoader.cpp](../src/assets/GltfLoader.cpp) ·
[Forward shader](../shaders/shader.slang)

## Record and present a frame

`App` handles input and builds ImGui draw data before entering the presenter's
recording callback. `RenderSettings` supplies clear color and post-process gamma.
The following excerpt uses the app's existing `imgui`, `presenter`, and `renderer`
objects. [App.cpp](../src/App.cpp)

```cpp
auto* drawData = imgui->buildFrame(scene, renderSettings, controls, frameTime, quit);
if (quit) {
    return;
}
presenter->draw([&](const vkc::PresentFrame& frame) {
    imgui->setColorFormat(frame.colorFormat);
    renderer->recordFrame(frame, scene, renderSettings, drawData);
});
```

| Component         | Responsibilities during a frame                                                                                                                                                                                                                                                  |
| ----------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `Presenter`       | Reads SDL drawable pixel size, skips minimized or zero-size windows, waits for the frame slot, acquires a swapchain image, and calls `draw`'s recorder with a `PresentFrame`. It transitions the swapchain image into and out of color attachment layout, submits, and presents. |
| `FrameContext`    | Stores each slot's scene UBO and set, offscreen color and depth textures, and the descriptor set that samples the offscreen color. The `pingpongTexture` member is the single offscreen color image for that frame slot.                                                         |
| `Renderer`        | Picks the resources by `frame.frameIndex`, transitions attachments for the forward pass, then transitions offscreen color from color-attachment write to fragment sampling for post-processing.                                                                                  |
| `ForwardPass`     | Updates the slot's scene UBO and draws indexed model primitives into the offscreen color and depth attachments. The scene UBO is at set 0 and the material sampler at set 1.                                                                                                     |
| `PostProcessPass` | Samples offscreen color in a fullscreen triangle, applies gamma from a fragment push constant, and records ImGui over the result when draw data is provided. Pass `nullptr` to `Renderer::recordFrame()` to render without an ImGui overlay.                                     |

`PresentFrame::extent` and `colorFormat` describe the actual swapchain attachment.
The presenter indexes command buffers, fences, and acquire semaphores by frame
slot. It indexes semaphores waited on by present by acquired image. Resize and
out-of-date or suboptimal swapchain status trigger recreation, with existing work
drained before replacing a live swapchain. `Renderer` rebuilds the per-frame
textures and rewrites their source sets when the extent changes. The post-process
and ImGui pipelines update when the color format changes. A callback must end its
rendering scope and leave the swapchain image in color attachment layout before
returning. Drain submitted work before destroying in-use resources, as `App::run()`
does on exit. [Presenter.cpp](../src/presentation/Presenter.cpp) ·
[Renderer.cpp](../src/renderer/Renderer.cpp) · [PostProcessPass.cpp](../src/renderer/PostProcessPass.cpp)

### Poll for a frame

Use `presenter->tryDraw(record)` when the SDL thread has other work to do.
It checks the frame fence and acquires an image with zero timeout. The usual
`draw(record)` waits for both. Swapchain recreation still drains the device,
and `presentKHR` can block in either mode.

Both methods return `vkc::DrawResult`:

- `Submitted` means the queue accepted the commands, even if presentation
  subsequently reported an out-of-date swapchain. Advance any simulation
  recorded in this frame exactly once. GPU completion comes later.
- `NotReady` means the slot or image is busy. Do other work or back off
  before retrying to avoid a busy loop.
- `Skipped` means there is no drawable surface or the swapchain is out of date.
  Keep processing SDL events.

Neither `NotReady` nor `Skipped` calls the recorder or advances the frame slot.

## Validation

For the supported entry points, use the debug commands above. For a headless
check with synchronization validation, run the following on Linux.

```sh
env -u DISPLAY -u WAYLAND_DISPLAY VK_LAYER_VALIDATE_SYNC=1 xmake run learn_vulkan --compute
```

For a windowed smoke check, launch the default scene, resize the window, and
close it. Check the validation diagnostics in the terminal.

Local Catch2 targets are available when `test/xmake.lua` exists. Enable them
with `--tests=y`. Each xmake test runs one suite. Use Catch2 tags to narrow a run.

| Target | Coverage | Runtime requirements |
| --- | --- | --- |
| `unit_tests` | Synthetic device capabilities and SPIR-V bytes | CPU only |
| `core_tests` | Device selection, command slots, transfers, compute pipelines | Vulkan 1.3 and validation layers, no display |
| `renderer_tests` | Forward pipeline creation and post-process pixel readback | Vulkan with graphics support and validation layers, no display |
| `presentation_tests` | Acquire, polling, resize, recovery and app shutdown | Vulkan with validation layers and an SDL display |

```sh
xmake f -m debug --tests=y
xmake test --output-on-failure 'unit_tests/*'
xmake test --output-on-failure 'core_tests/*' 'renderer_tests/*'
VK_LAYER_VALIDATE_SYNC=1 xmake test --output-on-failure  # All four suites
xmake run core_tests "[command]"
xmake run unit_tests "[device]"
VKC_TEST_MODEL=/path/to/model.glb xmake run presentation_tests "[app]"
```

Tests load precompiled SPIR-V and require no shader compiler. After editing
`test/shaders/buffer.slang`, run `sh test/shaders/compile.sh` with `slangc`
on your PATH and keep `buffer.spv` alongside its source.

The app smoke test uses the default scene unless `VKC_TEST_MODEL` is set.
