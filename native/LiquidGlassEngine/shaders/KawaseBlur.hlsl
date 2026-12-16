// ============================================================================
// KawaseBlur.hlsl - Dual-Kawase Multi-Pass Downsample & Upsample Pyramid
// 复用硬件双线性插值采样器，以极低带宽消耗实现大半径无块状伪影丝滑散景模糊
// ============================================================================

cbuffer BlurPassConstants : register(b0)
{
    float2 SourceTexelSize; // 1.0 / SourceWidth, 1.0 / SourceHeight
    float  BlurOffset;      // 采样扩散步长 (通常为 1.0 ~ 1.5)
    float  _BlurPad;
};

Texture2D<float4> SourceTexture : register(t0);
SamplerState      LinearClamp   : register(s0);

struct FullscreenVSOut
{
    float4 Position : SV_POSITION;
    float2 UV       : TEXCOORD0;
};

// 单三角形全屏覆盖 (SV_VertexID = 0, 1, 2)，无须任何顶点缓冲区且无对角线线程浪费
FullscreenVSOut VSMain(uint vertexId : SV_VertexID)
{
    FullscreenVSOut o;
    o.UV = float2((vertexId << 1) & 2, vertexId & 2);
    o.Position = float4(o.UV * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);
    return o;
}

// Dual-Kawase 降采样 (5 次双线性采样等效 9-Tap 滤波核：中心权重 4/8，四角半像素偏移各 1/8)
float4 PSDownsample(FullscreenVSOut input) : SV_TARGET
{
    float2 uv = input.UV;
    float2 halfPixel = SourceTexelSize * 0.5 * BlurOffset;

    float4 sum = SourceTexture.SampleLevel(LinearClamp, uv, 0.0) * 4.0;
    sum += SourceTexture.SampleLevel(LinearClamp, uv - halfPixel, 0.0);
    sum += SourceTexture.SampleLevel(LinearClamp, uv + halfPixel, 0.0);
    sum += SourceTexture.SampleLevel(LinearClamp, uv + float2(halfPixel.x, -halfPixel.y), 0.0);
    sum += SourceTexture.SampleLevel(LinearClamp, uv - float2(halfPixel.x, -halfPixel.y), 0.0);

    return float4(sum.rgb * 0.125, 1.0);
}

// Dual-Kawase 升采样 (8 次双线性帐篷核 Tent Filter：正交四邻域权重 1/12，对角四邻域权重 2/12)
float4 PSUpsample(FullscreenVSOut input) : SV_TARGET
{
    float2 uv = input.UV;
    float2 hp = SourceTexelSize * 0.5 * BlurOffset;

    float4 sum = 0.0.xxxx;
    sum += SourceTexture.SampleLevel(LinearClamp, uv + float2(-hp.x * 2.0, 0.0), 0.0);
    sum += SourceTexture.SampleLevel(LinearClamp, uv + float2(-hp.x,  hp.y),     0.0) * 2.0;
    sum += SourceTexture.SampleLevel(LinearClamp, uv + float2(0.0,    hp.y * 2.0), 0.0);
    sum += SourceTexture.SampleLevel(LinearClamp, uv + float2( hp.x,  hp.y),     0.0) * 2.0;
    sum += SourceTexture.SampleLevel(LinearClamp, uv + float2( hp.x * 2.0, 0.0), 0.0);
    sum += SourceTexture.SampleLevel(LinearClamp, uv + float2( hp.x, -hp.y),     0.0) * 2.0;
    sum += SourceTexture.SampleLevel(LinearClamp, uv + float2(0.0,   -hp.y * 2.0), 0.0);
    sum += SourceTexture.SampleLevel(LinearClamp, uv + float2(-hp.x, -hp.y),     0.0) * 2.0;

    return float4(sum.rgb * (1.0 / 12.0), 1.0);
}
