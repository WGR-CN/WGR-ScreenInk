#version 330 core
// 全屏四边形顶点着色器（液态玻璃管线共用）：位置 + UV 直通
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
out vec2 vUV;
void main() {
    vUV = aUV;
    gl_Position = vec4(aPos, 0.0, 1.0);
}
