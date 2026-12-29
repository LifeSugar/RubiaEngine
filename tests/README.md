# 测试

- `unit/`：资产、着色器编译、渲染调度、资源准备和 GUI 接口检查。
- `integration/`：应用生命周期、后端接口、编辑器工作流及展厅回归。
- `qt/` 覆盖 [Qt 6 编辑器](../apps/editor/qt/README.md) 的离屏交互、材质编辑、纹理重导入回滚、场景文件和原生 Vulkan 视口像素检查。
- `vulkan/`：Vulkan 上传、管线、绘制列表和呈现检查。
- `shaders/`：Vulkan 管线测试专用 GLSL fixture，不属于正式应用的 Slang 资源路径。

Qt 6 是唯一编辑器。集成测试由
`RubiaIntegrationTests` 执行，不被正式应用链接。交互展厅与展厅测试共享
`apps/runtime/gallery/GalleryContent` 的材质和场景构建，GPU 读回、断言和报告留在测试中。

## 构建与运行

```powershell
cmake --preset debug-vs -DBUILD_TESTING=ON -DRUBIA_ENABLE_GPU_TESTS=ON
cmake --build build/debug-vs --config Debug --parallel 6
ctest --test-dir build/debug-vs -C Debug --output-on-failure
```

`RUBIA_ENABLE_GPU_TESTS` 默认关闭；开启后注册隐藏窗口 Vulkan 回归，需要可用的
Vulkan 设备和 Debug 构建使用的 validation layer。离屏渲染测试直接验证 GPU 读回和纹理重导入回滚。

直接运行集成测试时，以测试程序所在目录为工作目录，例如：

```powershell
Push-Location build/debug-vs/bin/tests
./RubiaIntegrationTests.exe --preparation-gallery-test
Pop-Location
```

支持参数：`--asset-test`、`--startup-test`、`--render-test`、`--offscreen-test`、
`--editor-assets-test`、`--preparation-gallery-test`。资源和 Windows 运行库由构建自动复制。
展厅回归输出位于测试工作目录的 `gallery-results/`。

纯应用构建使用 `-DBUILD_TESTING=OFF`，不会创建测试库、测试可执行文件或 fixture 编译目标。

启用 [运行时调试层](../apps/runtime/README.md) 后，`gui-layer-test` 验证上下文和适配器的生命周期。同时开启 GPU 测试时，`runtime-overlay-test` 使用 `--overlay-test` 验证调试绘制与交换链重建。`runtime-smoke-test` 在两种构建中均保持调试层关闭。
