#include "Common.hlsli"

cbuffer FrameConstants : register(b0)
{
    float2 ViewportSize;
    float2 InvViewportSize;
    float  TimeSeconds;
    float3 _FramePad;
};

struct VSInstanceInput
{
    // Instance Slot 0..7 (Per-Instance Data, StepRate = 1)
    float4 RectBounds      : INST_RECT;      // xy = TopLeft (px), zw = Size (px)
    float4 CornerRadii     : INST_RADII;     // x = TL, y = TR, z = BR, w = BL (px)
    float4 FillColorTop    : INST_FILL_TOP;  // Straight RGBA [0..1]
    float4 FillColorBottom : INST_FILL_BOT;  // Straight RGBA [0..1]
    float4 BorderColor     : INST_BORDER;    // Straight RGBA [0..1]
    float4 ShadowColor     : INST_SHADOW;    // Straight RGBA [0..1]
    float4 Metrics         : INST_METRICS;   // x = BorderThickness, y = ShadowSoftness, z = ShadowOffsetX, w = ShadowOffsetY
};

struct VSOutput
{
    float4 Position        : SV_POSITION;
    float2 PixelPos        : TEXCOORD0;
    nointerpolation float4 RectCenterHalf : TEXCOORD1; // xy = Center, zw = HalfSize
    nointerpolation float4 CornerRadii    : TEXCOORD2;
    nointerpolation float4 FillColorTop   : TEXCOORD3;
    nointerpolation float4 FillColorBottom: TEXCOORD4;
    nointerpolation float4 BorderColor    : TEXCOORD5;
    nointerpolation float4 ShadowColor    : TEXCOORD6;
    nointerpolation float4 Metrics        : TEXCOORD7;
};

VSOutput VSMain(VSInstanceInput inst, uint vertexId : SV_VertexID)
{
    // 6 个顶点构成 2 个三角形 (0,1,2) 与 (2,1,3)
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

    // 自动向外扩展 Quad 包围盒，给平滑 SDF 阴影与抗锯齿边缘留足像素裕量
    float expand = shadowSoftness * 1.5 + max(abs(shadowOffset.x), abs(shadowOffset.y)) + borderThickness + 3.0;

    float2 quadMin  = inst.RectBounds.xy - expand;
    float2 quadSize = inst.RectBounds.zw + expand * 2.0;

    float2 unitPos  = kUnitCorners[vertexId];
    float2 pixelPos = quadMin + unitPos * quadSize;

    // 像素坐标 -> DX11 NDC 坐标 [-1, 1] (Y 轴翻转)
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
    return o;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    float2 center   = input.RectCenterHalf.xy;
    float2 halfSize = max(input.RectCenterHalf.zw, float2(0.5, 0.5));
    float2 localPos = input.PixelPos - center;

    float borderThickness = input.Metrics.x;
    float shadowSoftness  = input.Metrics.y;
    float2 shadowOffset   = input.Metrics.zw;

    // 1. 计算主形状精确 SDF 距离与抗锯齿像素宽度
    float sdfDist = SdRoundedBox(localPos, halfSize, input.CornerRadii);
    float aaWidth = max(fwidth(sdfDist), 1.0);

    // 2. 平滑解析 SDF 投影 (Drop Shadow)
    float4 outPremul = float4(0.0, 0.0, 0.0, 0.0);
    if (input.ShadowColor.a > 0.001 && shadowSoftness > 0.1)
    {
        float shadowDist = SdRoundedBox(localPos - shadowOffset, halfSize, input.CornerRadii);
        // 使用平滑高斯近似衰减曲线营造柔和浮动阴影
        float shadowMask = 1.0 - smoothstep(-shadowSoftness * 0.25, shadowSoftness, shadowDist);
        shadowMask *= shadowMask;
        float4 shadowColor = float4(input.ShadowColor.rgb, input.ShadowColor.a * shadowMask);
        outPremul = CompositePremultipliedOver(outPremul, ToPremultiplied(shadowColor));
    }

    // 3. 面板主体垂直渐变填充 + 顶部微弱菲涅尔环境光过渡 (为阶段 2 LiquidGlass 奠定视觉质感)
    float fillMask = SdfFillAlpha(sdfDist, aaWidth);
    if (fillMask > 0.0005)
    {
        float gradT = saturate((localPos.y + halfSize.y) / max(halfSize.y * 2.0, 1.0));
        float4 fillStraight = lerp(input.FillColorTop, input.FillColorBottom, gradT);
        fillStraight.a *= fillMask;
        outPremul = CompositePremultipliedOver(outPremul, ToPremultiplied(fillStraight));
    }

    // 4. 亚像素抗锯齿内描边 (结合顶部斜向高光调制)
    float borderMask = SdfInnerBorderAlpha(sdfDist, borderThickness, aaWidth);
    if (borderMask > 0.0005 && input.BorderColor.a > 0.001)
    {
        // 左上角至右下角的细微菲涅尔高光梯度
        float2 normDir = localPos / max(halfSize, float2(1.0, 1.0));
        float specularMod = lerp(1.18, 0.72, saturate((normDir.x * 0.35 + normDir.y * 0.65) * 0.5 + 0.5));
        float4 borderStraight = float4(saturate(input.BorderColor.rgb * specularMod), input.BorderColor.a * borderMask);
        outPremul = CompositePremultipliedOver(outPremul, ToPremultiplied(borderStraight));
    }

    // 完全透明像素直接裁剪，降低带宽消耗
    if (outPremul.a <= 0.0005)
    {
        discard;
    }

    return outPremul;
}
