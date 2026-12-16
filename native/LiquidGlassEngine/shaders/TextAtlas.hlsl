// ============================================================================
// TextAtlas.hlsl - DirectWrite 中文字体图集单批次实例化渲染着色器
// 单 Pass 内置 visionOS 多向柔光暗晕衬底 + 柔和微投影 + 预乘 Alpha 抗锯齿前景字形
// ============================================================================

cbuffer TextFrameConstants : register(b0)
{
    float2 ViewportSize;
    float2 InvViewportSize;
    float2 InvAtlasSize; // 1.0 / 2048.0, 1.0 / 2048.0
    float2 _TextPad;
};

Texture2D<float> FontAtlasTex     : register(t0);
SamplerState     LinearClampState : register(s0);

struct VSInput
{
    float4 ScreenRect : GLYPH_RECT;  // xy = TopLeft (px, 含 2px 光晕外扩边), zw = Size (px)
    float4 AtlasUv    : GLYPH_UV;    // xy = UVMin, zw = UVMax
    float4 TextColor  : GLYPH_COLOR; // Straight RGBA [0..1]
    float4 ClipRect   : GLYPH_CLIP;  // xy = ClipMin, zw = ClipMax
};

struct VSOutput
{
    float4 Position                 : SV_POSITION;
    float2 PixelPos                 : TEXCOORD0;
    float2 UV                       : TEXCOORD1;
    nointerpolation float4 Color    : TEXCOORD2;
    nointerpolation float4 ClipRect : TEXCOORD3;
};

VSOutput VSMain(VSInput inst, uint vertexId : SV_VertexID)
{
    static const float2 kUnitCorners[6] = {
        float2(0.0, 0.0),
        float2(1.0, 0.0),
        float2(0.0, 1.0),
        float2(0.0, 1.0),
        float2(1.0, 0.0),
        float2(1.0, 1.0)
    };

    float2 unit = kUnitCorners[vertexId];
    float2 px   = inst.ScreenRect.xy + unit * inst.ScreenRect.zw;

    float2 ndc;
    ndc.x = (px.x * InvViewportSize.x) * 2.0 - 1.0;
    ndc.y = 1.0 - (px.y * InvViewportSize.y) * 2.0;

    VSOutput o;
    o.Position = float4(ndc, 0.0, 1.0);
    o.PixelPos = px;
    o.UV       = lerp(inst.AtlasUv.xy, inst.AtlasUv.zw, unit);
    o.Color    = inst.TextColor;
    o.ClipRect = inst.ClipRect;
    return o;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    if (input.PixelPos.x < input.ClipRect.x || input.PixelPos.y < input.ClipRect.y ||
        input.PixelPos.x > input.ClipRect.z || input.PixelPos.y > input.ClipRect.w)
    {
        discard;
    }

    // 1. 中心前景字形采样 (DirectWrite 自然对称子像素超采样灰度覆盖率)
    float fgCov = FontAtlasTex.SampleLevel(LinearClampState, input.UV, 0.0);

    // 2. 四向 1px 柔光暗晕 + 下方 1.35px 微投影采样 (确保透亮毛玻璃在雪地/白云强光背景下汉字笔画刀锋般清晰)
    // 因为字形打包在图集时预留了 2px 透明安全边，邻域偏移采样绝不会串入相邻汉字
    float2 du = float2(InvAtlasSize.x, 0.0);
    float2 dv = float2(0.0, InvAtlasSize.y);

    float halo = 0.0;
    halo += FontAtlasTex.SampleLevel(LinearClampState, input.UV - du, 0.0);
    halo += FontAtlasTex.SampleLevel(LinearClampState, input.UV + du, 0.0);
    halo += FontAtlasTex.SampleLevel(LinearClampState, input.UV - dv, 0.0);
    float dropShadow = FontAtlasTex.SampleLevel(LinearClampState, input.UV - dv * 1.35 - du * 0.35, 0.0);
    // 注意：屏幕向下偏移 (+1.35px) 对应查询上方 (-1.35px) 的字形源像素！

    float haloAlpha   = saturate((halo * 0.28 + dropShadow * 0.72)) * 0.78 * input.Color.a;
    float fgAlpha     = saturate(fgCov) * input.Color.a;

    // Porter-Duff Premultiplied: 前景汉字覆盖在柔和暗色衬底之上
    float4 bgPremul = float4(float3(0.02, 0.03, 0.06) * haloAlpha, haloAlpha);
    float4 fgPremul = float4(input.Color.rgb * fgAlpha, fgAlpha);
    float4 outPremul = fgPremul + bgPremul * (1.0 - fgPremul.a);

    if (outPremul.a <= 0.002)
    {
        discard;
    }

    return outPremul;
}
