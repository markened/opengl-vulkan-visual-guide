#pragma once

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <iostream>
#include <string>

// Shared input and animation state keeps the two renderers on the same scene.
struct SceneState {
    bool is3d = false;
    bool paused = false;
    bool framebufferResized = false;
    float angle = 0.4f;
    double lastTime = 0.0;
    int frames = 0;
    int maxFrames = 0;
    std::string apiName;
};

inline void updateTitle(GLFWwindow* window, const SceneState& state) {
    const std::string title = state.apiName + " | " + (state.is3d ? "3D cube" : "2D triangle") +
                              " | 1: 2D  2: 3D  Space: pause  Esc: exit";
    glfwSetWindowTitle(window, title.c_str());
}

inline void keyCallback(GLFWwindow* window, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    // Each window stores its own SceneState in GLFW's user pointer.
    auto* state = static_cast<SceneState*>(glfwGetWindowUserPointer(window));
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(window, GLFW_TRUE);
    if (key == GLFW_KEY_1) state->is3d = false;
    if (key == GLFW_KEY_2) state->is3d = true;
    if (key == GLFW_KEY_SPACE) state->paused = !state->paused;
    updateTitle(window, *state);
}

inline void resizeCallback(GLFWwindow* window, int, int) {
    static_cast<SceneState*>(glfwGetWindowUserPointer(window))->framebufferResized = true;
}

inline void tick(GLFWwindow* window, SceneState& state) {
    const double now = glfwGetTime();
    // Cap large gaps (for example, after dragging a window) to avoid a jump in rotation.
    const double delta = std::clamp(now - state.lastTime, 0.0, 0.1);
    state.lastTime = now;
    if (!state.paused) state.angle += static_cast<float>(delta) * 0.8f;
    ++state.frames;
    if (state.maxFrames > 0 && state.frames >= state.maxFrames)
        glfwSetWindowShouldClose(window, GLFW_TRUE);
}

int runOpenGL(SceneState state);
int runVulkan(SceneState state);
