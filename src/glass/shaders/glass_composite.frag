#version 330 core
// 液态玻璃合成 pass：
//   折射（圆角 SDF 梯度驱动的凸透镜边缘位移）+ RGB 色散
//   + 高斯模糊背景 + 饱和度/亮度增益 + 白色薄雾
//   + 顶边镜面高光 + 内侧 1px 亮圈 + 圆角 SDF 蒙版（羽化抗锯齿）
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uBlurred;    // 全窗模糊背景（与窗口 UV 同空间）
uniform vec2  uWin;            // 窗口帧缓冲尺寸（物理像素）
uniform vec4  uRect;           // 玻璃矩形 x,y,w,h（GL 坐标，原点左下）
uniform float uRadius;         // 圆角半径（px）
uniform float uFeather;        // 边缘羽化（px）
uniform float uRefraction;     // 折射位移上限（px）
uniform float uRefrWidth;      // 折射带宽度（px）
uniform float uDispersion;     // RGB 色散半径（px）
uniform vec4  uTint;           // 白雾 rgba
uniform float uSaturation;
uniform float uBrightness;
uniform float uSpecWidth;      // 顶边高光带宽度（px）
uniform float uSpecStrength;   // 顶边高光强度
uniform float uRim;            // 内侧 1px 亮圈强度
uniform float uOpacity;        // 玻璃层整体透明度

float sdRoundRect(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return min(max(q.x, q.y), 0.0) + length(max(q, vec2(0.0))) - r;
}

void main() {
    vec2 frag = vUV * uWin;
    vec2 center = uRect.xy + uRect.zw * 0.5;
    vec2 halfv  = max(uRect.zw * 0.5 - vec2(0.5), vec2(1.0));
    float r = clamp(uRadius, 0.0, min(halfv.x, halfv.y));
    vec2 rel = frag - center;
    float d = sdRoundRect(rel, halfv, r);        // <0 内部
    if (d > uFeather) { fragColor = vec4(0.0); return; }
    float inside = 1.0 - smoothstep(-uFeather, uFeather, d);

    // SDF 数值梯度 ≈ 边缘内法线（折射方向）
    vec2 e = vec2(1.0, 0.0);
    float dx = sdRoundRect(rel + e,    halfv, r) - sdRoundRect(rel - e,    halfv, r);
    float dy = sdRoundRect(rel + e.yx, halfv, r) - sdRoundRect(rel - e.yx, halfv, r);
    vec2 grad = normalize(vec2(dx, dy) + vec2(1e-5, 1e-5));

    // 折射：越靠边缘越强（smoothstep 形），沿内法线位移采样
    float edgeT = clamp(-d / uRefrWidth, 0.0, 1.0);
    edgeT = edgeT * edgeT * (3.0 - 2.0 * edgeT);
    vec2 uvB = vUV + (grad * (uRefraction * uRefrWidth * edgeT)) / uWin;

    // RGB 色散：三通道用略不同的折射偏移
    vec2 dispPx = grad * uDispersion * edgeT;
    vec3 col;
    col.r = texture(uBlurred, uvB + dispPx / uWin).r;
    col.g = texture(uBlurred, uvB).g;
    col.b = texture(uBlurred, uvB - dispPx / uWin).b;

    // 饱和度 / 亮度增益 + 局部可读性遮罩：
    // 中心区域使用完整 tint 遮盖，边缘折射带逐渐减薄（保留玻璃通透感）。
    float luma = dot(col, vec3(0.2126, 0.7152, 0.0722));
    col = mix(vec3(luma), col, uSaturation) * uBrightness;
    float coreMask = smoothstep(0.0, 1.0, clamp(-d / max(uRefrWidth * 1.6, 1.0), 0.0, 1.0));
    float tintA = mix(uTint.a * 0.62, uTint.a, coreMask);
    col = mix(col, uTint.rgb, tintA);

    // 顶边镜面高光（距玻璃顶边越近越亮）
    float topDist = (uRect.y + uRect.w) - frag.y;
    col += vec3(exp(-max(topDist, 0.0) / uSpecWidth) * uSpecStrength);

    // 内侧 1px 亮圈（玻璃厚度感）
    col += vec3(exp(-abs(d + 0.75) * 1.5) * uRim);

    float alpha = inside * uOpacity;
    fragColor = vec4(col, alpha);
}
