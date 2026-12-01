# OpenGL / Vulkan — Visual and Native Field Guide

A small, interactive 2D/3D guide to the major differences between OpenGL and Vulkan. It explains how the APIs organize a frame, compares 18 practical topics, and offers a short decision guide.

## Native application on this branch

The [`native/`](native/) project uses actual OpenGL and Vulkan APIs to draw the same 2D triangle and rotating 3D cube in local windows. See the [native build and run guide](native/README.md). The browser guide below remains available for the broader API comparison.

## Run locally

No build step or dependencies are required. Open `index.html` in a modern browser, or serve this directory:

```sh
python3 -m http.server 3000
```

Then visit `http://localhost:3000`.

## What to explore

- **2D / 3D scene:** Switch between a triangle and a rotating cube. Adjust rotation speed.
- **Frame stages:** Select setup, resources, pipeline, commands, or presentation to see what each API asks the app to handle.
- **Comparison:** Filter 18 topics across workflow, control, and ecosystem.
- **Pseudocode and choice guide:** See the programming model and where each API tends to fit.

The scene is drawn using browser Canvas 2D, including a software projection for the cube. It is a conceptual visualization; it does **not** call native OpenGL or Vulkan or benchmark either API. Browser applications use WebGL or WebGPU for GPU graphics. Real performance depends on the scene, driver, hardware, API version, and implementation quality.

## Project structure

```text
index.html   page content and semantic structure
styles.css   responsive styling
app.js       comparison data and canvas interaction
```

## Sources

- [Khronos OpenGL](https://www.khronos.org/opengl/)
- [OpenGL Registry](https://registry.khronos.org/OpenGL/index_gl.php)
- [Vulkan Learn](https://www.vulkan.org/learn)
- [Vulkan Tutorial](https://docs.vulkan.org/tutorial/latest/)
- [Vulkan Specification](https://registry.khronos.org/vulkan/specs/latest/html/vkspec.html)

## License

MIT. See [LICENSE](LICENSE).
