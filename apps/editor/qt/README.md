# Rubia Editor · Qt 6

`RubiaEditor` 是默认的 Qt 6 Widgets 编辑器。启动时打开空场景。用 **File → Open material study** 打开[材质示例](../../../Assets/Scenes/MaterialStudy.rubia)，在 **Assets → Materials** 双击一个材质就能开始编辑。也可以从 **Add → Suzanne sample** 添加实例，或把 GLB / glTF 文件拖到层级树。

## 构建

在仓库根目录使用 CMake 3.23 以上版本、Ninja 和 C++17。预设从环境变量 `VCPKG_ROOT` 加载工具链。需要 Qt 6.5 以上版本的 Widgets、SlangCompiler 2026.1 以上版本、Assimp、Stb、Ktx 和 SPIRV-Cross core。着色视口还需要 Vulkan SDK、可用的驱动和窗口环境。macOS 实测使用 Qt 6.12.1 和 MoltenVK。

```sh
cmake --preset qt-debug -DQt6_ROOT=/path/to/Qt/6.x/platform
cmake --build --preset qt-debug
ctest --test-dir build/qt-debug --output-on-failure
```

常规 `debug`、`release` 和 VS 预设也默认构建 Qt 编辑器。可以直接用 CMake 打开，Visual Studio 的启动项目为 `RubiaEditor`。

```sh
cmake --preset debug
cmake --build --preset debug --target run-editor
```

`Qt6_ROOT` 指向包含 `lib/cmake/Qt6` 的安装前缀，例如 `macos`、`gcc_64` 或 `msvc2022_64`。若 CMake 已能找到 Qt，可省略该参数。仅构建应用时给构建命令加上 `--target RubiaEditor`。

| 平台 | 直接加载示例的启动命令 |
| --- | --- |
| macOS | `./build/qt-debug/bin/RubiaEditor.app/Contents/MacOS/RubiaEditor Assets/Models/Suzanne.glb` |
| Linux | `./build/qt-debug/bin/RubiaEditor Assets/Models/Suzanne.glb` |
| Windows PowerShell | `.\build\qt-debug\bin\RubiaEditor.exe Assets\Models\Suzanne.glb` |

开发构建优先读取源码目录下的 `Assets`。应用同时附带着色器、Suzanne 模型和示例场景。macOS 通过 Finder 启动时使用包内的 `Contents/Resources/Assets`，保存这个内置示例时会提示另存。用 **File → Open folder** 切换到项目素材目录。

macOS 的默认构建使用 `macdeployqt` 部署 Qt 框架和平台插件，将 Slang 编译器与运行库一起放入应用包，并进行本地临时签名与校验。着色视口还需要系统中可用的 Vulkan 驱动。对外分发时需另行完成目标平台的依赖部署与签名。

- `qt-debug` 启用 `RUBIA_BUILD_QT_EDITOR`，关闭旧入口 `RUBIA_BUILD_APPS` 和实验性 `RUBIA_BUILD_METAL`。如果同时构建两个应用，`VulkanApp` 不带参数、传入 `--editor` 或 `--editor --empty` 都会启动 Qt 6。`--imgui` 启动旧界面，`--runtime` 和 `--preparation-gallery` 分别启动运行时与展厅。单独构建旧版时可指定 `-DRUBIA_BUILD_QT_EDITOR=OFF`。
- 只需 CPU 线框时，在新构建目录配置 `cmake --preset qt-debug -B build/qt-wire -DRUBIA_BUILD_VULKAN=OFF`，再执行 `cmake --build build/qt-wire`。导入器和默认材质仍会使用 Slang。如果机器上有 Vulkan 构建，也可以直接用 `--wireframe` 启动。
- `--default-layout` 本次跳过布局的读写。平时关闭窗口会保存窗口大小、位置和停靠面板布局。**View** 可重新打开隐藏面板，**Reset layout** 恢复默认排列。

## 常用操作

| 位置 | 操作 |
| --- | --- |
| File | **New scene**、**Open scene**、**Save scene** 和 **Save scene as** 使用系统快捷键。打开素材文件夹用 `Ctrl+Shift+O`，macOS 使用 `⌘⇧O`。 |
| 视口 | 单击按实例包围盒选取，左键拖动旋转，右键、中键或 Shift 加左键拖动平移，滚轮缩放。点击 **Perspective** 切换相机角度。 |
| 快捷键 | `F` 让场景入镜，`G` 显示或隐藏地面网格，`W` 在着色视口和 CPU 线框之间切换。 |
| Hierarchy | 搜索、展开模型节点、点击眼睛切换可见性。拖放到实例上会将模型添加为子实例。 |
| Inspector | 编辑实例的局部位置、角度和缩放，覆盖材质。点击属性链接查看模型、网格、材质和纹理，左箭头返回。变换和可见性支持系统撤销及重做快捷键。 |
| Assets | 输入目录并回车，双击进入文件夹或导入文件。可切换列表和图标。Models、Materials、Textures 展示当前会话的资源，双击模型可再次实例化。 |
| Import | 可批量选择资源。纹理支持选择色彩空间，KTX2 使用文件元数据。着色器可指定阶段和入口点。 |
| Console | 查看初始化、导入和视口错误。`Ctrl+J` 打开控制台，macOS 使用 `⌘J`。 |

### 材质

- **Add → PBR material** 从默认材质创建。材质面板支持颜色、数值、向量、矩阵、布尔值、纹理绑定、透明模式、裁剪阈值、双面和深度状态。预览球由 CPU 近似计算，采样未压缩的 RGBA8 基色贴图，完整着色效果以 Vulkan 视口为准。
- **Add → Shader material** 按着色器反射创建材质。先把 `Assets/shaders/editor_unlit.hlsl` 分别按顶点阶段 `VSMain`、片元阶段 `PSMain` 导入。选择这两个入口，点击 **Reflect shaders**，确认 `colorTexture` 对应 `colorSampler`，再设置颜色和纹理。
- 选择实例后在 **Inspector → Material** 指定覆盖材质，**From model** 恢复模型材质。编辑已使用的材质会同步更新所有引用。要单独调整一个实例，先用 **Duplicate** 创建副本，再把副本指定给该实例。

### 纹理

在 **Assets → Textures** 双击来源纹理，或在纹理检查器选择 **Settings**。可设置色彩空间、法线图、通道重排、Mip 生成与过滤、ETC1S / UASTC、RDO、Zstd 和运行时转码格式。KTX2 文件保留已有编码和 Mip 链。**Reimport** 使用上次成功的设置，材质检查器的 **Reimport textures** 会对有来源的绑定去重后逐一处理。

独立图片和 glTF 外部图片从原路径读取。内嵌图片按索引从 GLB / glTF 重新提取，内置占位图只读。导入线程把候选 KTX2 写入临时目录，发布失败会保留上次成功的纹理及设置。关闭文档后自动清理该文档的缓存。

### 场景文件

`.rubia` 是带版本号的 UTF-8 JSON。保存采用临时文件提交。场景包含层级、局部变换、可见性、材质绑定及参数、纹理处理设置、相机和网格。变换和可见性支持撤销。导入和编辑材质、重导入纹理也会触发未保存提醒。相机和网格随场景保存，单独调整它们不会触发提醒。

文件按场景目录记录源资源相对路径。移动项目时保留场景、模型、贴图和着色器的相对位置。模型内的材质与图片通过来源表下标引用，替换模型时请保持表顺序。加载会在独立的资产表中重新导入文件和重建缓存，成功后再切换当前文档。缺失资源或文件格式错误会保留当前场景，错误详情见 **Console**。

可直接使用 `RubiaEditor path/to/scene.rubia` 打开已有文件。CPU 线框使用近似遮挡，大型模型会抽样显示。着色视口初始化失败时自动切换到线框。若默认材质加载失败，请查看 Console，修复着色器路径或编译错误后重新启动。

## 依赖与验证

- `Rubia::EditorCore` 提供选择、相机、内容加载、异步导入和场景命令，仅依赖引擎和导入器。`EditorContext` 按次借用场景、资产及可选的资源准备接口。CPU 直接发布需显式开启 `cpuOnly`。
- `Rubia::EditorQt` 管理 `QMainWindow`、停靠区、撤销栈和事件循环。Windows 和 Linux 通过启用 Vulkan 的 Qt 构建取得 [QVulkanInstance 和窗口表面](https://doc.qt.io/qt-6.5/qvulkaninstance.html)，由 Qt 管理二者的生命周期。macOS 通过 `CAMetalLayer` 创建 MoltenVK 表面。交换链、渲染和上传均使用引擎 Vulkan 后端。
- `Rubia::EditorGui` 保留旧 ImGui 面板和状态适配。`VulkanApp` 通过独立进程启动 Qt，旧宿主和 Qt 前端分别链接各自的 UI 库。
- `editor-core-test` 无需 UI 和 GPU。`qt-editor-test` 使用 Qt offscreen 插件验证导入、材质创作和编辑、纹理重导入及回滚、场景往返、错误恢复和布局。可将 `RUBIA_TEST_CAPTURE` 设为绝对路径前缀保存空场景、示例和紧凑窗口截图。
- 启用 `-DRUBIA_ENABLE_GPU_TESTS=ON` 并重新构建后，`qt-viewport-test` 会打开原生窗口加载示例，验证提交帧和交换链尺寸。`qt-viewport-pixels-test` 另用纹理输出读回 GPU 像素，检查模型、选中框、材质与贴图刷新，以及重开后的像素一致性。设置 `RUBIA_TEST_CAPTURE` 后，还会生成带 `-shaded.png` 后缀的视口图。安装 Vulkan 验证层后，可以在运行测试前设置 `RUBIA_QT_VALIDATION=1`。

单独验证 EditorCore 时，可以在没有 Qt、GLFW、ImGui 和图形后端的配置中执行以下命令。

```sh
cmake --preset debug -B build/qt-headless -DRUBIA_BUILD_APPS=OFF -DRUBIA_BUILD_QT_EDITOR=OFF -DRUBIA_BUILD_VULKAN=OFF -DRUBIA_BUILD_METAL=OFF
cmake --build build/qt-headless --target editor_core_tests
ctest --test-dir build/qt-headless -R 'editor-core|render-boundary' --output-on-failure
```
