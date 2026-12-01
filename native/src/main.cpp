#include "common.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv) {
    SceneState state;
    state.apiName = "OpenGL";
    // Both backends accept the same command-line options and keyboard controls.
    for (int i=1; i<argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--api" && i+1 < argc) {
            const std::string value = argv[++i];
            if (value == "gl") state.apiName = "OpenGL";
            else if (value == "vk") state.apiName = "Vulkan";
            else { std::cerr << "Expected --api gl or vk\n"; return 2; }
        } else if (arg == "--scene" && i+1 < argc) {
            const std::string value = argv[++i];
            if (value == "2d") state.is3d = false;
            else if (value == "3d") state.is3d = true;
            else { std::cerr << "Expected --scene 2d or 3d\n"; return 2; }
        } else if (arg == "--frames" && i+1 < argc) {
            try { state.maxFrames = std::stoi(argv[++i]); }
            catch (...) { std::cerr << "Expected a positive frame count\n"; return 2; }
            if (state.maxFrames < 1) { std::cerr << "Expected a positive frame count\n"; return 2; }
        } else if (arg == "--help" || arg == "-h") {
            std::cout << "Usage: native-compare [--api gl|vk] [--scene 2d|3d] [--frames N]\n"
                      << "Controls: 1=2D, 2=3D, Space=pause, Esc=exit\n";
            return 0;
        } else { std::cerr << "Unknown or incomplete option: " << arg << "\n"; return 2; }
    }
    glfwSetErrorCallback([](int code,const char* message) { std::cerr << "GLFW " << code << ": " << message << '\n'; });
    // GLFW supplies the native window. Each backend chooses its own graphics API.
    if (!glfwInit()) { std::cerr << "Could not initialize GLFW. A local graphical session is required.\n"; return 1; }
    try {
        const int result = state.apiName == "Vulkan" ? runVulkan(state) : runOpenGL(state);
        glfwTerminate();
        return result;
    } catch (const std::exception& e) {
        std::cerr << state.apiName << " error: " << e.what() << '\n';
        glfwTerminate();
        return 1;
    }
}
