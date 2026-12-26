#version 330 core
// 可分离高斯模糊（每次绑定一个方向）：uDir 含方向与步长（UV 单位），uSigma 为高斯 sigma（步长单位）
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uTex;
uniform vec2  uDir;
uniform float uSigma;
uniform int   uSteps;   // 奇数采样数

void main() {
    int halfSteps = uSteps / 2;
    float sigma = max(uSigma, 0.35);
    vec4 acc = vec4(0.0);
    float sumw = 0.0;
    for (int k = -halfSteps; k <= halfSteps; ++k) {
        float w = exp(-0.5 * float(k * k) / (sigma * sigma));
        acc += texture(uTex, vUV + uDir * float(k)) * w;
        sumw += w;
    }
    fragColor = acc / sumw;
}
