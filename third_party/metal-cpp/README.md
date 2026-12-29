# Apple Metal-cpp

Vendored from [apple/metal-cpp](https://github.com/apple/metal-cpp/tree/8cdde68ae36a636c84cbb48ebcbc8f3b60251ea0)
at tag `release/metal-cpp_macOS27.0.1_iOS27.0.1` (Apache 2.0, see LICENSE.txt).
The Foundation, Metal and QuartzCore directories are unmodified. MetalFX and
the single-header generation tool are omitted.

On macOS, link `Rubia::MetalCpp` for C++17 headers, the implementation and
the three system frameworks. Only `rhi/metal/MetalCpp.cpp` defines the private
implementation macros. The ImGui renderer is a separate `Rubia::ImGuiMetal`
target. It also brings in AppKit.

To test the dependency without building the Vulkan application, run

```sh
cmake --preset debug -B build/metal-debug -DRUBIA_BUILD_METAL=ON -DRUBIA_BUILD_VULKAN=OFF -DRUBIA_BUILD_APPS=OFF
cmake --build build/metal-debug
ctest --test-dir build/metal-debug --output-on-failure
```

Set `RUBIA_BUILD_METAL=OFF` to omit the Apple targets and Objective-C++.
