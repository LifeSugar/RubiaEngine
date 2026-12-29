# Rubia Runtime

`RUBIA_BUILD_APPS` 控制 GLFW 运行时和材质展厅。常规构建下 `VulkanApp` 默认启动独立的 [Qt 6 编辑器](../editor/qt/README.md)。指定 `--runtime` 时只创建空窗口和呈现设备，指定 `--preparation-gallery` 时直接将材质展厅渲染到窗口。只构建运行时可加 `-DRUBIA_BUILD_QT_EDITOR=OFF`，此时无参数进入空运行时。

## 运行时调试层

ImGui 默认关闭。需要调试时在单独的目录启用它，再为运行命令附加 `--debug-overlay`。

```sh
cmake --preset debug -B build/runtime-diag -DRUBIA_ENABLE_IMGUI_DEBUG=ON
cmake --build build/runtime-diag --target VulkanApp
./build/runtime-diag/bin/VulkanApp --preparation-gallery --debug-overlay
./build/runtime-diag/bin/VulkanApp --runtime --debug-overlay
```

按 **F3** 隐藏或显示帧率、帧时间、分辨率、可见绘制数和场景状态。面板仅供查看，不保存布局。即使编译了调试支持，未传入参数的运行时也不会创建 ImGui 上下文或安装输入回调。编辑器始终使用 Qt。

`App` 在创建 Vulkan 后端之后按需构造调试层。帧循环只借用当前帧的 `GuiOverlay`，没有调试数据时传入空指针。重建交换链前等待 GPU，重建后再刷新调试渲染管线。关闭时先销毁调试层，再释放后端和窗口。
