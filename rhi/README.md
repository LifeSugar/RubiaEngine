# RHI 与 Vulkan 模块

| 目录 | CMake 目标 | 职责 |
| --- | --- | --- |
| `rhi/include/rhi/` | `Rubia::Rhi` | 定义跨后端的设备、资源、命令、上传和呈现接口，头文件不暴露 Vulkan 类型。 |
| `rhi/vulkan/` | `Rubia::RhiVulkan` | 实现 RHI 接口，管理原生对象、同步与生命周期。可独立于 Engine、Renderer 和窗口库构建。 |
| `renderer/{core,passes,pipeline,resources}/` | `Rubia::Renderer` | 通过 RHI 组织帧调度、绘制、资源准备和管线策略。 |
| `renderer/vulkan/` | `Rubia::RendererVulkan` | 连接 Renderer 与 Vulkan 后端，负责默认管线、描述转换、GUI 命令适配和视口截图。 |

## Renderer 与后端的分工

[render::Renderer](../renderer/core/Renderer.hpp) 是通用基类，持有帧调度器、准备会话、管线缓存和每帧绑定。
后端通过 `initializeRenderer()` 借给它设备、管线设备、上传服务、呈现表面和帧执行器。
表面和执行器可以由同一对象实现。后端析构时应先调用 `shutdownRenderer()`，再释放这些对象。

1. [Renderer::renderFrame()](../renderer/core/Renderer.cpp) 校验输入、编译绘制列表，并通过 `executePresentationFrame()` 获取帧和提交命令。只有成功提交才轮换帧槽。
2. [VulkanRenderer::recordPasses()](../renderer/vulkan/VulkanRenderer.cpp) 将当前槽的原生帧缓冲包装成 `PassTarget`，提供 GUI 命令上下文，再调用通用的 `recordFramePipeline()`。
3. [VulkanFrameTargets](../renderer/vulkan/VulkanFrameTargets.hpp) 根据场景与编辑器输出需求选择格式、检查采样支持并创建附件。尺寸变化时复用兼容的渲染通道，整批替换附件和输出绑定。

## 新增代码放在哪里

- 只涉及 Vulkan 对象或 RHI 契约的实现放在 `rhi/vulkan/`。例如 `VulkanContext` 管理实例、表面和设备，窗口层通过回调创建表面或借出原生句柄。
- `VulkanPresentation` 管理交换链与帧槽，`VulkanResourceDevice` 和 `VulkanUploadService` 负责资源与上传，`VulkanPipelineDevice` 负责原生管线。它们都属于 RHI。
- 需要理解 Renderer 数据或 Engine 接口的 Vulkan 代码放在 `renderer/vulkan/`。例如 `PipelineDescriptionAdapter` 转换上层管线描述，`VulkanGuiCommandContext` 实现 Engine 的 GUI 接口。

两个 Vulkan 目录分别维护自己的 `CMakeLists.txt`。使用后端的代码链接对应目标，并沿用
`#include "vulkan/Device.hpp"` 这类路径。通用 Renderer 只使用 `#include "rhi/..."` 访问 RHI。
