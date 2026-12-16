#include "Common.hlsli"

cbuffer FrameConstants : register(b0)
{
    float2 ViewportSize;
    float2 InvViewportSize;
    float  TimeSeconds;
    uint   HasSceneTextures; // 1 = BackBuffer 清晰纹理与 Kawase 模糊纹理链均已绑定
    float2 _FramePad;
};

// t0: 原始清晰游戏画面快照 (用于水滴透镜清晰折射与边缘色散采样)
// t1: 轻度 Kawase 模糊纹理 (1/2 分辨率升采样终态，细腻磨砂)
// t2: 深度 Kawase 模糊纹理 (1/8 分辨率深层散景，厚重空间毛玻璃)
Texture2D<float4> SceneSharpTex      : register(t0);
Texture2D<float4> SceneMediumBlurTex : register(t1);
Texture2D<float4> SceneDeepBlurTex   : register(t2);
SamplerState      LinearClampSampler : register(s0);

struct VSInstanceInput
{
    float4 RectBounds      : INST_RECT;      // xy = TopLeft (px), zw = Size (px)
    float4 CornerRadii     : INST_RADII;     // x = TL, y = TR, z = BR, w = BL (px)
    float4 FillColorTop    : INST_FILL_TOP;  // Straight RGBA (玻璃着色色调 Top)
    float4 FillColorBottom : INST_FILL_BOT;  // Straight RGBA (玻璃着色色调 Bottom)
    float4 BorderColor     : INST_BORDER;    // Straight RGBA (边缘高光基底色)
    float4 ShadowColor     : INST_SHADOW;    // Straight RGBA (投影 / 外发光色)
    float4 Metrics         : INST_METRICS;   // x = BorderThickness, y = ShadowSoftness, z = ShadowOffsetX, w = ShadowOffsetY
    float4 GlassOpticsA    : INST_GLASS_A;   // x = GlassOpacity, y = BlurAmount [0..1], z = RefractionPx, w = BevelWidthPx
    float4 GlassOpticsB    : INST_GLASS_B;   // x = ChromaticDispersion, y = SpecularIntensity, z = Vibrancy, w = NoiseIntensity
    float4 ClipRect        : INST_CLIP;      // xy = ClipMin (px), zw = ClipMax (px)
};

struct VSOutput
{
    float4 Position                        : SV_POSITION;
    float2 PixelPos                        : TEXCOORD0;
    nointerpolation float4 RectCenterHalf  : TEXCOORD1;
    nointerpolation float4 CornerRadii     : TEXCOORD2;
    nointerpolation float4 FillColorTop    : TEXCOORD3;
    nointerpolation float4 FillColorBottom : TEXCOORD4;
    nointerpolation float4 BorderColor     : TEXCOORD5;
    nointerpolation float4 ShadowColor     : TEXCOORD6;
    nointerpolation float4 Metrics         : TEXCOORD7;
    nointerpolation float4 GlassOpticsA    : TEXCOORD8;
    nointerpolation float4 GlassOpticsB    : TEXCOORD9;
    nointerpolation float4 ClipRect        : TEXCOORD10;
};

// 在三级模糊金字塔 (清晰 -> 轻磨砂 -> 深散景) 之间连续平滑插值采样单坐标
float3 SampleScenePyramid(float2 uv, float blurAmount)
{
    float2 safeUv = clamp(uv, InvViewportSize * 0.5, 1.0.xx - InvViewportSize * 0.5);
    float3 sharp  = SceneSharpTex.SampleLevel(LinearClampSampler, safeUv, 0.0).rgb;

    if (blurAmount <= 0.001)
    {
        return sharp;
    }

    float3 medBlur = SceneMediumBlurTex.SampleLevel(LinearClampSampler, safeUv, 0.0).rgb;
    if (blurAmount <= 0.5)
    {
        return lerp(sharp, medBlur, blurAmount * 2.0);
    }

    float3 deepBlur = SceneDeepBlurTex.SampleLevel(LinearClampSampler, safeUv, 0.0).rgb;
    return lerp(medBlur, deepBlur, saturate((blurAmount - 0.5) * 2.0));
}

VSOutput VSMain(VSInstanceInput inst, uint vertexId : SV_VertexID)
{
    static const float2 kUnitCorners[6] = {
        float2(0.0, 0.0),
        float2(1.0, 0.0),
        float2(0.0, 1.0),
        float2(0.0, 1.0),
        float2(1.0, 0.0),
        float2(1.0, 1.0)
    };

    float borderThickness = max(inst.Metrics.x, 0.0);
    float shadowSoftness  = max(inst.Metrics.y, 0.0);
    float2 shadowOffset   = inst.Metrics.zw;

    float expand = shadowSoftness * 1.5 + max(abs(shadowOffset.x), abs(shadowOffset.y)) + borderThickness + 3.0;

    float2 quadMin  = inst.RectBounds.xy - expand;
    float2 quadSize = inst.RectBounds.zw + expand * 2.0;

    float2 unitPos  = kUnitCorners[vertexId];
    float2 pixelPos = quadMin + unitPos * quadSize;

    float2 ndc;
    ndc.x = (pixelPos.x * InvViewportSize.x) * 2.0 - 1.0;
    ndc.y = 1.0 - (pixelPos.y * InvViewportSize.y) * 2.0;

    VSOutput o;
    o.Position        = float4(ndc, 0.0, 1.0);
    o.PixelPos        = pixelPos;
    o.RectCenterHalf  = float4(inst.RectBounds.xy + inst.RectBounds.zw * 0.5, inst.RectBounds.zw * 0.5);
    o.CornerRadii     = inst.CornerRadii;
    o.FillColorTop    = inst.FillColorTop;
    o.FillColorBottom = inst.FillColorBottom;
    o.BorderColor     = inst.BorderColor;
    o.ShadowColor     = inst.ShadowColor;
    o.Metrics         = inst.Metrics;
    o.GlassOpticsA    = inst.GlassOpticsA;
    o.GlassOpticsB    = inst.GlassOpticsB;
    o.ClipRect        = inst.ClipRect;
    return o;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    // GPU 级单批次容器边界裁剪 (CLIP_CHILDREN)：越出父级裁剪框的像素直接丢弃，绝不溢出
    if (input.PixelPos.x < input.ClipRect.x || input.PixelPos.y < input.ClipRect.y ||
        input.PixelPos.x > input.ClipRect.z || input.PixelPos.y > input.ClipRect.w)
    {
        discard;
    }

    float2 center   = input.RectCenterHalf.xy;
    float2 halfSize = max(input.RectCenterHalf.zw, float2(0.5, 0.5));
    float2 localPos = input.PixelPos - center;

    float borderThickness = input.Metrics.x;
    float shadowSoftness  = input.Metrics.y;
    float2 shadowOffset   = input.Metrics.zw;

    float glassOpacity        = saturate(input.GlassOpticsA.x);
    float blurAmount          = saturate(input.GlassOpticsA.y);
    float refractionPx        = input.GlassOpticsA.z;
    float bevelWidth          = max(input.GlassOpticsA.w, 1.0);

    float chromaticDispersion = clamp(input.GlassOpticsB.x, 0.0, 0.8);
    float specularIntensity   = max(input.GlassOpticsB.y, 0.0);
    float vibrancy            = max(input.GlassOpticsB.z, 0.0);
    float noiseIntensity      = clamp(input.GlassOpticsB.w, 0.0, 0.2);

    // 1. 主形状解析有向距离场与亚像素偏导宽度
    float sdfDist = SdRoundedBox(localPos, halfSize, input.CornerRadii);
    float aaWidth = max(fwidth(sdfDist), 1.0);

    // 2. 外部柔和浮动投影 / 发光光晕 (仅渲染在玻璃面板外围或半透明底层)
    float4 outPremul = 0.0.xxxx;
    if (input.ShadowColor.a > 0.001 && shadowSoftness > 0.1)
    {
        float shadowDist = SdRoundedBox(localPos - shadowOffset, halfSize, input.CornerRadii);
        float shadowMask = 1.0 - smoothstep(-shadowSoftness * 0.25, shadowSoftness, shadowDist);
        shadowMask *= shadowMask;
        // 液态玻璃主体内部抑制自身黑影穿透，保持水晶通透纯净度
        float outsideBody = (glassOpacity > 0.01) ? saturate(1.0 - SdfFillAlpha(sdfDist, aaWidth) * 0.88) : 1.0;
        float4 shadowColor = float4(input.ShadowColor.rgb, input.ShadowColor.a * shadowMask * outsideBody);
        outPremul = CompositePremultipliedOver(outPremul, ToPremultiplied(shadowColor));
    }

    // 3. 面板主体填充：支持【纯 SDF 矢量模式】与【真·光学液态玻璃折射模式】无缝融合
    float fillMask = SdfFillAlpha(sdfDist, aaWidth);
    if (fillMask > 0.0005)
    {
        float gradT = saturate((localPos.y + halfSize.y) / max(halfSize.y * 2.0, 1.0));
        float4 tintColor = lerp(input.FillColorTop, input.FillColorBottom, gradT);

        if (glassOpacity > 0.001 && HasSceneTextures != 0)
        {
            // ----------------------------------------------------------------
            // A. 计算液态水滴凸透镜 3D 边缘曲面剖面 (Circular Meniscus Bevel)
            // ----------------------------------------------------------------
            float inwardDist = max(-sdfDist, 0.0);
            float edgeRatio  = saturate(1.0 - inwardDist / bevelWidth);
            // 模拟真实水滴张力圆弧边缘斜率：靠近最外缘斜率陡峭，向中心平滑归零
            float bevelCurve = pow(edgeRatio, 2.15);

            float2 outwardDir = ComputeGlassBevelOutwardDir(localPos, halfSize, input.CornerRadii, bevelWidth);

            // 轻微叠加大球面微凸放大感 (中心到边缘的柔和透镜张力)
            float2 domeDir = localPos / max(max(halfSize.x, halfSize.y), 1.0);
            float2 surfaceSlope = outwardDir * (bevelCurve * 1.15) + domeDir * 0.08;
            float3 normal3D = normalize(float3(surfaceSlope, 1.0));

            // ----------------------------------------------------------------
            // B. 斯涅尔折射 UV 畸变 + RGB 棱镜边缘色散 (Chromatic Dispersion)
            // ----------------------------------------------------------------
            // 凸透镜向内聚光采样 (-outwardDir)，边缘背景图像产生真实液态弯曲拉伸
            float2 baseUv = input.PixelPos * InvViewportSize;
            float2 refractOffsetPx = -(outwardDir * bevelCurve * refractionPx + domeDir * (refractionPx * 0.10));
            float2 refractUvOffset = refractOffsetPx * InvViewportSize;

            // 液态玻璃边缘厚度处晶莹清透（混入更高比例清晰折射），中心过渡至丝滑 Kawase 磨砂
            float localBlur = blurAmount * lerp(1.0, 0.32, bevelCurve * 0.85);

            float3 refractedRgb;
            if (chromaticDispersion > 0.002 && length(refractOffsetPx) > 0.15)
            {
                float2 uvR = baseUv + refractUvOffset * (1.0 - chromaticDispersion);
                float2 uvG = baseUv + refractUvOffset;
                float2 uvB = baseUv + refractUvOffset * (1.0 + chromaticDispersion);

                refractedRgb.r = SampleScenePyramid(uvR, localBlur).r;
                refractedRgb.g = SampleScenePyramid(uvG, localBlur).g;
                refractedRgb.b = SampleScenePyramid(uvB, localBlur).b;
            }
            else
            {
                refractedRgb = SampleScenePyramid(baseUv + refractUvOffset, localBlur);
            }

            // ----------------------------------------------------------------
            // C. 鲜活度提亮 (Vibrancy) + 强光自适应柔化压制 (防止纯白云层/雪地过曝吃字)
            // ----------------------------------------------------------------
            refractedRgb = ApplyVibrancy(refractedRgb, vibrancy);

            float bgLuma = dot(refractedRgb, float3(0.2126, 0.7152, 0.0722));
            float highlightCompress = smoothstep(0.52, 0.98, bgLuma) * saturate(blurAmount * 1.35);
            refractedRgb = lerp(refractedRgb, refractedRgb * 0.68 + 0.05, highlightCompress);

            // tintColor.a 控制玻璃染色浓度：低 alpha 呈无色透明水晶，高 alpha 呈深邃有色琉璃
            float3 glassRgb = lerp(refractedRgb, tintColor.rgb, saturate(tintColor.a));

            // ----------------------------------------------------------------
            // D. 菲涅尔掠射反光 + Apple 双对角焦散流光 + 内部厚度次表面高光
            // ----------------------------------------------------------------
            float fresnel = pow(1.0 - saturate(normal3D.z), 2.4);

            // 主光源 (左上 -0.62, -0.78) 与冷色补光 (右下 0.68, 0.73) 营造立体玻璃倒角高光弧
            float2 keyLightDir = normalize(float2(-0.62, -0.78));
            float2 rimLightDir = normalize(float2( 0.68,  0.73));

            float keySpec = pow(saturate(dot(outwardDir, keyLightDir)), 2.6);
            float rimSpec = pow(saturate(dot(outwardDir, rimLightDir)), 3.2) * 0.65;

            // 玻璃内壁约 2.5px~6px 处的微妙焦散亮线 (Inner Caustic Rim)
            float causticBand = exp(-pow((inwardDist - 3.2) / 2.4, 2.0)) * (0.35 + 0.65 * keySpec);

            // 顶部柔和高光漫射洗墙感 (Top Specular Wash)
            float topWash = pow(saturate(1.0 - gradT), 2.6) * 0.10;

            float3 specularLight = (fresnel * (0.28 + 0.95 * keySpec + 0.60 * rimSpec) + causticBand * 0.24 + topWash)
                                 * specularIntensity
                                 * lerp(float3(1.0, 1.0, 1.0), input.BorderColor.rgb, 0.30);

            glassRgb += specularLight;

            // ----------------------------------------------------------------
            // E. 高频微噪点磨砂石英质感 (消除模糊色阶断层)
            // ----------------------------------------------------------------
            if (noiseIntensity > 0.0005)
            {
                float grain = (InterleavedGradientNoise(input.PixelPos) - 0.5) * noiseIntensity;
                glassRgb += grain.xxx;
            }

            // 与非玻璃模式按 glassOpacity 平滑混合
            float3 solidRgb = tintColor.rgb;
            float  finalAlpha = lerp(tintColor.a, 1.0, glassOpacity) * fillMask;
            float3 finalRgb   = lerp(solidRgb, saturate(glassRgb), glassOpacity);

            outPremul = CompositePremultipliedOver(outPremul, ToPremultiplied(float4(finalRgb, finalAlpha)));
        }
        else
        {
            tintColor.a *= fillMask;
            outPremul = CompositePremultipliedOver(outPremul, ToPremultiplied(tintColor));
        }
    }

    // 4. 亚像素解析抗锯齿高光玻璃刀锋边缘描边 (Crisp Diamond-Cut Rim Stroke)
    float borderMask = SdfInnerBorderAlpha(sdfDist, borderThickness, aaWidth);
    if (borderMask > 0.0005 && input.BorderColor.a > 0.001)
    {
        float2 outwardDir = ComputeGlassBevelOutwardDir(localPos, halfSize, input.CornerRadii, max(bevelWidth, 6.0));
        float2 keyDir     = normalize(float2(-0.62, -0.78));
        float2 bounceDir  = normalize(float2( 0.68,  0.73));

        // 玻璃边缘左上极亮、右下微亮、右上与左下清透呼吸感（正统 visionOS / iOS 26 玻璃刀锋描边）
        float angleHighlight = pow(saturate(dot(outwardDir, keyDir)), 1.8) * 1.15
                             + pow(saturate(dot(outwardDir, bounceDir)), 2.2) * 0.65
                             + 0.22;

        float modAlpha = saturate(input.BorderColor.a * lerp(1.0, angleHighlight, saturate(glassOpacity + 0.35)));
        float3 modRgb  = saturate(input.BorderColor.rgb * lerp(1.0, 0.85 + angleHighlight * 0.45, glassOpacity));

        float4 borderStraight = float4(modRgb, modAlpha * borderMask);
        outPremul = CompositePremultipliedOver(outPremul, ToPremultiplied(borderStraight));
    }

    if (outPremul.a <= 0.0005)
    {
        discard;
    }

    return outPremul;
}
