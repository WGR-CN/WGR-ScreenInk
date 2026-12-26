#pragma once
// WGR - Writing Glass Realtime | 开发者：WGR | GPL-3.0-or-later
// 液态玻璃参数包：纯数据结构，不继承 QObject，可跨线程自由拷贝。
// 阶段一（无桌面捕获）：GlassRenderer::setFallbackBackdrop() 提供内置测试背景用于离屏验证。
// 单位约定：所有像素参数均为"帧缓冲物理像素"；圆角半径按窗口逻辑像素换算是宿主（Phase 2）的责任。
#include <QColor>

struct GlassConfig {
    // ---- 模糊 ----
    float blurRadius = 22.0f;   // 目标模糊半径（背景像素，屏幕尺度）
    float downsample = 0.5f;    // 模糊用降采样比例（0.2~1.0），越小越快越糊
    int   blurSteps   = 13;     // 单方向高斯采样数（奇数 5/9/13/17/21）

    // ---- 折射（液态玻璃凸透镜边缘） ----
    float refraction      = 0.35f;  // 边缘折射位移上限（背景像素）
    float refractionWidth = 26.0f;  // 折射带宽度（像素）：从边缘向内渐弱
    float dispersion      = 1.2f;   // RGB 色散半径（像素）

    // ---- 材质 ----
    float tintR = 1.0f;             // 白色薄雾（提亮均化）
    float tintG = 1.0f;
    float tintB = 1.0f;
    float tintA = 0.40f;            // 薄雾强度（0~1）——0.10 在纯色壁纸上与裸桌面无法区分
    float saturation = 1.12f;       // 背景饱和度增益
    float brightness = 1.08f;       // 背景亮度增益

    // ---- 形状 ----
    float cornerRadius = 18.0f;     // 圆角半径（帧缓冲像素）
    float edgeFeather  = 2.0f;      // 圆角边缘抗锯齿羽化（像素）

    // ---- 高光 ----
    float specularWidth    = 5.0f;   // 顶边镜面高光带宽度（像素）
    float specularStrength = 0.55f;  // 顶边高光强度（0~1）
    float rimStrength      = 0.30f;  // 内侧 1px 亮圈（玻璃厚度感，0~1）

    // ---- 全局 ----
    float opacity = 1.0f;           // 玻璃层整体透明度（宿主动画驱动）
    bool  enabled = true;           // false 时 render() 不画（宿主回退 QSS 外观用）

    // UI-4 现代主题预设：深色偏暗蓝薄雾、浅色偏白雾，保证真实模糊在两套主题下都有层次
    // UI-4.1：提高中心区域 tint 遮盖度（配合 composite 的局部遮罩），在保留通透边缘的同时
    // 提升复杂高对比背景上的文字可读性；模糊半径/降采样/采样步数保持不变。
    static GlassConfig modernDark() {
        GlassConfig c;
        c.blurRadius = 28.0f;
        c.downsample = 0.5f;
        c.blurSteps = 13;
        c.refraction = 0.22f;
        c.refractionWidth = 20.0f;
        c.dispersion = 0.8f;
        c.tintR = 0.055f;
        c.tintG = 0.068f;
        c.tintB = 0.088f;
        c.tintA = 0.70f;
        c.saturation = 1.20f;
        c.brightness = 0.92f;
        c.cornerRadius = 18.0f;
        c.edgeFeather = 1.6f;
        c.specularWidth = 5.0f;
        c.specularStrength = 0.48f;
        c.rimStrength = 0.28f;
        c.opacity = 1.0f;
        c.clamp();
        return c;
    }

    static GlassConfig modernLight() {
        GlassConfig c;
        c.blurRadius = 28.0f;
        c.downsample = 0.5f;
        c.blurSteps = 13;
        c.refraction = 0.18f;
        c.refractionWidth = 18.0f;
        c.dispersion = 0.6f;
        c.tintR = 0.985f;
        c.tintG = 0.992f;
        c.tintB = 1.0f;
        c.tintA = 0.76f;
        c.saturation = 1.08f;
        c.brightness = 1.04f;
        c.cornerRadius = 18.0f;
        c.edgeFeather = 1.6f;
        c.specularWidth = 5.0f;
        c.specularStrength = 0.55f;
        c.rimStrength = 0.32f;
        c.opacity = 1.0f;
        c.clamp();
        return c;
    }

    // 钳制异常值，保证着色器循环与 FBO 尺寸安全
    void clamp() {
        blurRadius = blurRadius < 0.0f ? 0.0f : (blurRadius > 64.0f ? 64.0f : blurRadius);
        downsample = downsample < 0.2f ? 0.2f : (downsample > 1.0f ? 1.0f : downsample);
        if (blurSteps < 5) blurSteps = 5;
        if (blurSteps > 21) blurSteps = 21;
        if (blurSteps % 2 == 0) blurSteps += 1;
        refraction = refraction < 0.0f ? 0.0f : (refraction > 2.0f ? 2.0f : refraction);
        refractionWidth = refractionWidth < 1.0f ? 1.0f : (refractionWidth > 200.0f ? 200.0f : refractionWidth);
        dispersion = dispersion < 0.0f ? 0.0f : (dispersion > 8.0f ? 8.0f : dispersion);
        saturation = saturation < 0.0f ? 0.0f : (saturation > 2.0f ? 2.0f : saturation);
        brightness = brightness < 0.0f ? 0.0f : (brightness > 2.0f ? 2.0f : brightness);
        cornerRadius = cornerRadius < 0.0f ? 0.0f : cornerRadius;
        edgeFeather = edgeFeather < 0.5f ? 0.5f : (edgeFeather > 8.0f ? 8.0f : edgeFeather);
        specularWidth = specularWidth < 1.0f ? 1.0f : (specularWidth > 40.0f ? 40.0f : specularWidth);
        specularStrength = specularStrength < 0.0f ? 0.0f : (specularStrength > 1.0f ? 1.0f : specularStrength);
        rimStrength = rimStrength < 0.0f ? 0.0f : (rimStrength > 1.0f ? 1.0f : rimStrength);
        opacity = opacity < 0.0f ? 0.0f : (opacity > 1.0f ? 1.0f : opacity);
    }
};
