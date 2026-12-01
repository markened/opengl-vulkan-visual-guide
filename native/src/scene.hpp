#pragma once

#include <array>
#include <cmath>
#include <cstdint>

// Both APIs read this exact interleaved position/color layout.
struct Vertex { float pos[3]; float color[3]; };

// The first three vertices form the 2D triangle; the next 24 form six cube faces.
constexpr std::array<Vertex, 27> vertices = {{
    {{ 0.0f,  0.78f, 0.0f}, {0.28f, 0.91f, 0.75f}},
    {{-0.78f, -0.60f, 0.0f}, {0.25f, 0.52f, 0.96f}},
    {{ 0.78f, -0.60f, 0.0f}, {0.98f, 0.62f, 0.36f}},
    // Four vertices per face keep edges visible rather than smoothing colors across them.
    {{-0.65f,-0.65f, 0.65f}, {0.28f,0.91f,0.75f}},
    {{ 0.65f,-0.65f, 0.65f}, {0.28f,0.91f,0.75f}},
    {{ 0.65f, 0.65f, 0.65f}, {0.28f,0.91f,0.75f}},
    {{-0.65f, 0.65f, 0.65f}, {0.28f,0.91f,0.75f}},
    {{ 0.65f,-0.65f,-0.65f}, {0.72f,0.51f,0.93f}},
    {{-0.65f,-0.65f,-0.65f}, {0.72f,0.51f,0.93f}},
    {{-0.65f, 0.65f,-0.65f}, {0.72f,0.51f,0.93f}},
    {{ 0.65f, 0.65f,-0.65f}, {0.72f,0.51f,0.93f}},
    {{-0.65f,-0.65f,-0.65f}, {0.25f,0.52f,0.96f}},
    {{-0.65f,-0.65f, 0.65f}, {0.25f,0.52f,0.96f}},
    {{-0.65f, 0.65f, 0.65f}, {0.25f,0.52f,0.96f}},
    {{-0.65f, 0.65f,-0.65f}, {0.25f,0.52f,0.96f}},
    {{ 0.65f,-0.65f, 0.65f}, {0.98f,0.43f,0.52f}},
    {{ 0.65f,-0.65f,-0.65f}, {0.98f,0.43f,0.52f}},
    {{ 0.65f, 0.65f,-0.65f}, {0.98f,0.43f,0.52f}},
    {{ 0.65f, 0.65f, 0.65f}, {0.98f,0.43f,0.52f}},
    {{-0.65f, 0.65f, 0.65f}, {0.92f,0.77f,0.36f}},
    {{ 0.65f, 0.65f, 0.65f}, {0.92f,0.77f,0.36f}},
    {{ 0.65f, 0.65f,-0.65f}, {0.92f,0.77f,0.36f}},
    {{-0.65f, 0.65f,-0.65f}, {0.92f,0.77f,0.36f}},
    {{-0.65f,-0.65f,-0.65f}, {0.38f,0.83f,0.50f}},
    {{ 0.65f,-0.65f,-0.65f}, {0.38f,0.83f,0.50f}},
    {{ 0.65f,-0.65f, 0.65f}, {0.38f,0.83f,0.50f}},
    {{-0.65f,-0.65f, 0.65f}, {0.38f,0.83f,0.50f}}
}};

// Two triangles per cube face. These indices start at vertex 3.
constexpr std::array<uint16_t, 36> cubeIndices = {{
    3,4,5, 3,5,6,  7,8,9, 7,9,10,
    11,12,13, 11,13,14,  15,16,17, 15,17,18,
    19,20,21, 19,21,22,  23,24,25, 23,25,26
}};

// Column-major matrices match GLSL mat4 and OpenGL's glUniformMatrix4fv layout.
struct Mat4 { float m[16]{}; };

inline Mat4 identity() {
    Mat4 a{}; a.m[0]=a.m[5]=a.m[10]=a.m[15]=1.0f; return a;
}
inline Mat4 multiply(const Mat4& a, const Mat4& b) {
    Mat4 c{};
    // Column-major indexing: element at row r, column c is m[c*4+r].
    for (int col=0; col<4; ++col)
        for (int row=0; row<4; ++row)
            for (int k=0; k<4; ++k)
                c.m[col*4+row] += a.m[k*4+row] * b.m[col*4+k];
    return c;
}
inline Mat4 rotationY(float a) {
    Mat4 m=identity(); float c=std::cos(a),s=std::sin(a);
    m.m[0]=c; m.m[2]=-s; m.m[8]=s; m.m[10]=c; return m;
}
inline Mat4 rotationX(float a) {
    Mat4 m=identity(); float c=std::cos(a),s=std::sin(a);
    m.m[5]=c; m.m[6]=s; m.m[9]=-s; m.m[10]=c; return m;
}
inline Mat4 translation(float x,float y,float z) {
    Mat4 m=identity(); m.m[12]=x;m.m[13]=y;m.m[14]=z; return m;
}
inline Mat4 perspective(float aspect,bool vulkan) {
    constexpr float pi=3.14159265358979323846f;
    float f=1.0f/std::tan(55.0f*pi/360.0f), n=0.1f, far=100.0f;
    Mat4 m{};m.m[0]=f/aspect;m.m[5]=vulkan?-f:f;m.m[11]=-1.0f;
    // Vulkan uses depth 0..1 and an inverted clip-space Y relative to OpenGL.
    // OpenGL uses depth -1..1. Matching these conventions keeps the scene upright.
    if (vulkan) { m.m[10]=far/(n-far);m.m[14]=(far*n)/(n-far); }
    else { m.m[10]=(far+n)/(n-far);m.m[14]=(2.0f*far*n)/(n-far); }
    return m;
}
inline Mat4 sceneMvp(bool is3d,bool vulkan,float aspect,float angle) {
    // The triangle is already in clip space; the cube needs model, view and projection.
    if (!is3d) return identity();
    const Mat4 model=multiply(rotationY(angle),rotationX(-0.35f));
    return multiply(perspective(aspect,vulkan),multiply(translation(0,0,-3.6f),model));
}
