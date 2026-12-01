# Native OpenGL / Vulkan comparison

This is the native companion to the browser guide in the repository root. It uses **real OpenGL 3.3 and Vulkan calls** through GLFW. Both paths render the same colored 2D triangle or rotating 3D cube, using the same vertex data and camera math.

Run each backend separately to compare the two applications side by side. The OpenGL path sets context state and issues draw calls. The Vulkan path creates a device, swapchain, render pass, pipeline, buffers, command buffers and synchronization objects before submitting work to a queue.

## Requirements

- C++17 compiler and CMake 3.18 or newer
- GLFW 3.3+, GLEW 2.2+, OpenGL 3.3 capable driver
- Vulkan headers and loader, a Vulkan capable driver, and `glslangValidator` (from glslang tools or the Vulkan SDK)
- A local graphical session (X11/Wayland on Linux, desktop session on Windows/macOS)

On Debian or Ubuntu, install the development packages:

```sh
sudo apt install build-essential cmake libglfw3-dev libglew-dev libgl1-mesa-dev libvulkan-dev glslang-tools mesa-vulkan-drivers
```

`mesa-vulkan-drivers` supplies a software Vulkan implementation on many Linux systems. A hardware Vulkan driver is preferable for normal use. For Windows, install the Vulkan SDK and use vcpkg to provide GLFW and GLEW to CMake. On macOS, Vulkan requires a compatible portability implementation such as MoltenVK; the Linux build is the one verified for this project.

## Build

From the repository root:

```sh
cmake -S native -B native/build -DCMAKE_BUILD_TYPE=Release
cmake --build native/build -j
```

CMake compiles the Vulkan GLSL shaders to SPIR-V during the build. The resulting executable is `native/build/native-compare` on Linux.

## Run

```sh
./native/build/native-compare --api gl --scene 2d
./native/build/native-compare --api vk --scene 2d
./native/build/native-compare --api gl --scene 3d
./native/build/native-compare --api vk --scene 3d
```

Open two terminals to show the OpenGL and Vulkan windows together. Use **1** for the 2D triangle, **2** for the 3D cube, **Space** to pause rotation, and **Esc** to quit. `--api gl` is the default. `--frames N` exits after N rendered frames and is useful for automated smoke checks. `--help` lists the options.

## Where the APIs differ in this code

| Step | OpenGL | Vulkan |
| --- | --- | --- |
| Setup | Create an OpenGL context | Create instance, surface, device, queues and swapchain |
| Geometry | Upload data to bound buffers and configure a vertex array | Allocate and bind memory for vertex and index buffers |
| Shader and state | Compile GLSL and set mutable context state | Compile GLSL to SPIR-V and create a graphics pipeline |
| Draw | Set a matrix uniform and call `glDraw*` | Record binds, push a matrix constant, call `vkCmdDraw*`, submit command buffer |
| Display | Swap window buffers | Acquire a swapchain image, synchronize, and present it |

This sample is for API comparison, not benchmarking. The renderers use the same simple scene but presentation, color formats and driver paths can differ. Do not infer relative frame rates from it. The root browser guide covers broader tradeoffs such as portability, threading and memory management.

## Files

- `src/scene.hpp`: shared vertices, indices and transform math
- `src/opengl.cpp`: OpenGL renderer
- `src/vulkan.cpp`: Vulkan renderer
- `shaders/`: Vulkan GLSL compiled to SPIR-V by CMake
