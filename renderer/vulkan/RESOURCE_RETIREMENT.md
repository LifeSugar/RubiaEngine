# Renderer 资源退休边界

`rhi::PresentationSurface` 配置窗口输出并获取短期 `AcquiredFrame`；帧只公开
`PassTarget` 和 `OutputDescription`，不要求可采样纹理、原生 image index 或同步句柄。
因此 OpenGL 默认 framebuffer 也能实现同一契约。当前只实现 Vulkan 后端。

`rhi::FrameExecutor` 管理 CPU 帧槽、命令录制、提交和呈现。Vulkan 的
`VulkanPresentation` 实现这两个接口，内部持有 `SwapchainResources` 和 `FrameContext`。
CPU 帧槽数量独立于交换链 image count；图像索引、binary semaphore 和 fence 不进入通用 Renderer。
现有 Vulkan pipeline / ImGui 适配仍通过专用接口取得 render pass、command buffer 和 image count。

`PresentationConfig` 当前协商 SDR format 和 FIFO / Mailbox / Immediate 呈现偏好；
不支持的呈现模式退回 FIFO，实际配置由 `OutputDescription` 返回。默认 BGRA8 UNorm 保持现有
GUI 色彩行为。零尺寸配置暂停 acquire；非零配置恢复。HDR 协商不在当前范围。

`render::executePresentationFrame()` 负责通用帧顺序，`FrameScheduler` 独立记录提交完成与资源退休。
`render::Renderer` 持有调度器，编译绘制列表并在成功提交后轮换帧槽。
`VulkanRenderer::recordPasses()` 在录制期间提供原生目标和 GUI 命令上下文。

## 所有权与提交

- `RenderAssetStore` 保存当前驻留版本，发布替换时将旧对象移交给调用方提供的退休容器。
- `ResourcePreparationService` 借用 Renderer 的 `FrameScheduler::pending()`，不管理帧槽或 fence。
- `RetirementBatch` 只持有对象，不等待 GPU；入队分配失败不会移动源对象。
- `FrameScheduler::pending()` 尚未关联成功提交。每个帧槽的 `retired` 由该槽最近一次成功提交保护。
- 材质参数 buffer、descriptor pool、模板引用和绑定元数据作为一个整体退休。

一次 `executePresentationFrame()` 的相关顺序：

1. 等待当前帧槽的上一次提交完成。
2. 重置旧 command pool，清空该槽上一轮的 `retired`。
3. 获取交换链图像，录制并提交新命令。
4. 仅在 `FrameExecutor::submit()` 成功后，立即用无分配、无异常的 `commitSuccess()` 将待退休对象转交给该槽，然后调用 `present()`。
5. 下次复用该槽时，等待这次提交的 fence 后才能释放这一批对象。

不能在步骤 2 释放 `FrameScheduler::pending()`：其他帧槽可能仍使用其中的资源，当前槽的旧 fence
并不覆盖这些提交。获取图像失败、录制异常或提交失败时，待退休批次继续保留；提交成功后
即使 presentation 要求 resize，批次也已经正确关联到提交。不能等待已 reset 却没有成功提交的 fence 来恢复渲染。

取图后丢弃帧、录制或提交异常会使 Vulkan 呈现会话失效，后端拒绝重用同步资源。
恢复时先 device idle、reset commands、收集退休对象，再调用 `configure()` 重建交换链和帧槽。
`Unavailable` 跳过本帧，`NeedsReconfigure` / `Suboptimal` 请求重配；`SurfaceLost` 需要宿主重建
平台 surface / presentation session，不能仅当作普通 resize。

无更新时，两个容器都为空，正常帧不遍历全部资源、不收集每次 draw 的所有权引用。
Resize、场景释放和 Renderer 关闭在 device idle 后重置旧命令并清理待提交及帧槽两类批次。
单独调用 `waitIdle()` 只同步，不改变容器所有权；`drainRetiredResources()` 则等待并清理两类批次。

## 当前适用范围

- Mesh、Shader、ShaderProgram、MaterialTemplate、Material 替换通过退休容器交接，
  Cache 的这些发布入口不再调用 `waitIdle()`。
- 通用 Texture 发布创建全部受影响材质的新 descriptor set，再集中切换纹理与绑定；
  旧纹理与旧绑定作为一个整体退休，不调用 `waitIdle()`。所有可能失败的分配在切换前完成。
- `GpuMaterial` 用 `shared_ptr<const Buffer>` 持有已发布参数；纹理绑定版本共享该 buffer，
  `withTextures()` 只写新 descriptor，拒绝原来的 set。真正的参数创建仍分配新 buffer。
- 纹理发布同步更新受影响材质的驻留依赖版本。准备调度器在依赖完成后再次检查驻留结果，
  避免 Mesh 依赖刷新把已经更新的材质重建一遍、重新分配参数。
- 编辑器纹理重导入在发布边界提交文件、CPU 资产和 GPU 绑定。失败时回滚文件，保留原资源。
- 当前相关渲染和上传都在同一 graphics queue，发布发生在 `renderFrame()` 外且不与录制交错。
  被替换对象不允许被后续命令重新引用。Cache 的直接 `reset()` 仍要求调用方先完成所有 GPU 使用。
- 增加其他资源使用队列、可重放旧命令或原地纹理更新时，必须扩展同步及依赖失效规则。
- 持续发布但不提交帧会积累待退休资源；本次不包含流式显存预算、背压和多批次上传。

独立使用 `ResourcePreparationService` 的调用方也必须提供退休容器，并负责在 GPU 使用完成后
清理；容器、Cache 和 Device 的生命周期需要覆盖相应使用期。

## 可选运行时调试层

Qt 视口独立管理呈现。只有运行时调试构建且显式请求调试层时，应用才会创建
`ImGuiLayer` 和 GLFW、Vulkan 适配器。帧循环只传递借用的 `GuiOverlay`。
重配前先等待 GPU，重配后再刷新调试渲染后端。

图像数量不变时重建 Vulkan GUI pipeline；图像数量改变时重新初始化后端，以更新官方
ImGui 的绘制缓冲环。所有字体图集维护仍在 prepare 阶段执行，不在已开启的 render pass 内上传。

## 应用后端入口与运行接口

`App::initBackend()` 根据 `RunConfig::graphicsApi` 选择具体实现，当前创建
`VulkanApplicationBackend`；Direct3D12 / Metal / OpenGL 选择会明确报未实现，不自动回退。
窗口使用平台层 `platform::glfw::Window`，其尺寸为 `platform::Extent2D`。

应用后端接口负责帧渲染、呈现重配、场景准备和资源准备。调试适配器独立于后端接口。
关闭时取消任务并等待 GPU，销毁调试层和资源准备会话，停止 renderer，释放驻留资源，
最后销毁后端设备与窗口。

边界检查禁止运行层重新包含 Vulkan 头文件或使用 `Vk*` 类型；替身后端测试直接运行
真实 App 帧循环，覆盖 scene / GUI-only 分支、跳帧、重配请求、关闭顺序和未实现 API 拒绝。
