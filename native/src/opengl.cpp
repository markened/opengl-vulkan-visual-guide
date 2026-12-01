#include <GL/glew.h>

#include "common.hpp"
#include "scene.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

namespace {
GLuint compileShader(GLenum type, const char* source) {
    // OpenGL accepts GLSL source strings and the driver compiles them at runtime.
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint ok = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        GLint size = 0; glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &size);
        std::string log(static_cast<size_t>(size), '\0');
        glGetShaderInfoLog(shader, size, nullptr, log.data());
        glDeleteShader(shader);
        throw std::runtime_error("OpenGL shader compile failed: " + log);
    }
    return shader;
}
GLuint makeProgram() {
    // A linked program pairs the vertex and fragment stages for later draw calls.
    static constexpr auto vertexSource = R"(
        #version 330 core
        layout(location=0) in vec3 inPosition;
        layout(location=1) in vec3 inColor;
        uniform mat4 mvp;
        out vec3 fragColor;
        void main() { gl_Position = mvp * vec4(inPosition, 1.0); fragColor = inColor; }
    )";
    static constexpr auto fragmentSource = R"(
        #version 330 core
        in vec3 fragColor;
        out vec4 outColor;
        void main() { outColor = vec4(fragColor, 1.0); }
    )";
    GLuint vs = compileShader(GL_VERTEX_SHADER, vertexSource);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    GLuint program = glCreateProgram();
    glAttachShader(program, vs); glAttachShader(program, fs); glLinkProgram(program);
    glDeleteShader(vs); glDeleteShader(fs);
    GLint ok = GL_FALSE; glGetProgramiv(program, GL_LINK_STATUS, &ok);
    if (!ok) {
        GLint size = 0; glGetProgramiv(program, GL_INFO_LOG_LENGTH, &size);
        std::string log(static_cast<size_t>(size), '\0');
        glGetProgramInfoLog(program, size, nullptr, log.data());
        glDeleteProgram(program);
        throw std::runtime_error("OpenGL program link failed: " + log);
    }
    return program;
}
}

int runOpenGL(SceneState state) {
    // Unlike Vulkan's surface, this GLFW window owns a current OpenGL context.
    glfwWindowHint(GLFW_CLIENT_API, GLFW_OPENGL_API);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
#ifdef __APPLE__
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#endif
    GLFWwindow* window = glfwCreateWindow(900, 700, "OpenGL", nullptr, nullptr);
    if (!window) throw std::runtime_error("OpenGL 3.3 window creation failed");
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    state.lastTime = glfwGetTime();
    glfwSetWindowUserPointer(window, &state);
    glfwSetKeyCallback(window, keyCallback);
    updateTitle(window, state);

    glewExperimental = GL_TRUE;
    // GLEW loads the modern OpenGL entry points from the active context.
    const GLenum glewResult = glewInit();
    if (glewResult != GLEW_OK) {
        const std::string error = reinterpret_cast<const char*>(glewGetErrorString(glewResult));
        glfwDestroyWindow(window);
        throw std::runtime_error("GLEW initialization failed: " + error);
    }
    glGetError(); // GLEW may query an extension that sets GL_INVALID_ENUM.
    std::cout << "OpenGL renderer: " << glGetString(GL_RENDERER) << "\n";
    const GLuint program = makeProgram();
    GLuint vao = 0, vbo = 0, ebo = 0;
    // The vertex array remembers attribute and index-buffer bindings. Later draws
    // use whichever program, vertex array and other state are currently bound.
    glGenVertexArrays(1, &vao); glGenBuffers(1, &vbo); glGenBuffers(1, &ebo);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(cubeIndices), cubeIndices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, pos)));
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, color)));
    glEnableVertexAttribArray(1);
    glEnable(GL_DEPTH_TEST);
    const GLint mvpLocation = glGetUniformLocation(program, "mvp");

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        int width=0,height=0;glfwGetFramebufferSize(window,&width,&height);
        if (width > 0 && height > 0) {
            glViewport(0,0,width,height);
            glClearColor(0.035f,0.065f,0.12f,1.0f);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            // Change mutable context state, then issue a draw using that state.
            // This is the main workflow contrast with Vulkan's recorded commands.
            glUseProgram(program);
            const Mat4 mvp=sceneMvp(state.is3d,false,static_cast<float>(width)/height,state.angle);
            glUniformMatrix4fv(mvpLocation,1,GL_FALSE,mvp.m);
            glBindVertexArray(vao);
            if (state.is3d) glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(cubeIndices.size()), GL_UNSIGNED_SHORT, nullptr);
            else glDrawArrays(GL_TRIANGLES,0,3);
            // GLFW requests presentation of the drawn back buffer.
            glfwSwapBuffers(window);
            tick(window,state);
        } else glfwWaitEvents();
    }
    glDeleteBuffers(1,&ebo);glDeleteBuffers(1,&vbo);glDeleteVertexArrays(1,&vao);glDeleteProgram(program);
    glfwDestroyWindow(window);
    return 0;
}
