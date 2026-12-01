cmake_minimum_required(VERSION 3.18)
project(opengl_vulkan_native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(OpenGL REQUIRED)
find_package(Vulkan REQUIRED)
find_package(GLEW REQUIRED)
find_package(glfw3 3.3 REQUIRED)
find_program(GLSLANG_VALIDATOR glslangValidator REQUIRED)

# Vulkan consumes SPIR-V, so compile its GLSL shaders as part of every build.
# OpenGL compiles its GLSL source at runtime in opengl.cpp.
set(SHADER_OUTPUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_OUTPUT_DIR}")
foreach(STAGE vert frag)
  add_custom_command(
    OUTPUT "${SHADER_OUTPUT_DIR}/scene.${STAGE}.spv"
    COMMAND "${GLSLANG_VALIDATOR}" -V --target-env vulkan1.0
            "${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.${STAGE}"
            -o "${SHADER_OUTPUT_DIR}/scene.${STAGE}.spv"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/scene.${STAGE}"
    VERBATIM
  )
  list(APPEND SHADER_OUTPUTS "${SHADER_OUTPUT_DIR}/scene.${STAGE}.spv")
endforeach()
add_custom_target(native_shaders DEPENDS ${SHADER_OUTPUTS})

add_executable(native-compare src/main.cpp src/opengl.cpp src/vulkan.cpp)
add_dependencies(native-compare native_shaders)
target_include_directories(native-compare PRIVATE src)
target_compile_definitions(native-compare PRIVATE NATIVE_SHADER_DIR="${SHADER_OUTPUT_DIR}")
target_link_libraries(native-compare PRIVATE glfw GLEW::GLEW OpenGL::GL Vulkan::Vulkan)
if(MSVC)
  target_compile_options(native-compare PRIVATE /W4)
else()
  target_compile_options(native-compare PRIVATE -Wall -Wextra -Wpedantic -Wno-missing-field-initializers)
endif()
