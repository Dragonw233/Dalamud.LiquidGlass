// ============================================================================
// Common.hlsli - LiquidGlassEngine SDF Geometry, Optics & Color Helpers
// ============================================================================

// 计算带独立四圆角的 2D 矩形精确有向距离场 (Signed Distance Field)
// p: 相对于矩形中心的像素坐标 (pixelPos - rectCenter)
// halfSize: 矩形半宽高 (0.5 * rectSize)
// radii: 四角圆角半径 (x = TopLeft, y = TopRight, z = BottomRight, w = BottomLeft)
float SdRoundedBox(float2 p, float2 halfSize, float4 radii)
{
    float maxRadius = min(halfSize.x, halfSize.y);
    float4 r = clamp(radii, 0.0.xxxx, maxRadius.xxxx);

    float2 selectedY = (p.x > 0.0) ? float2(r.y, r.z) : float2(r.x, r.w);
    float cornerRadius = (p.y < 0.0) ? selectedY.x : selectedY.y;

    float2 q = abs(p) - halfSize + cornerRadius;
    return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - cornerRadius;
}

// 计算 C1 连续、无对角折痕的液态玻璃边缘曲面 2D 外法线方向
// 利用 effR = max(cornerRadius, bevelWidth) 消除小圆角+宽斜面时的 45 度角平分线棱线伪影
float2 ComputeGlassBevelOutwardDir(float2 p, float2 halfSize, float4 radii, float bevelWidth)
{
    float maxRadius = min(halfSize.x, halfSize.y);
    float4 r = clamp(radii, 0.0.xxxx, maxRadius.xxxx);
    float2 selectedY = (p.x > 0.0) ? float2(r.y, r.z) : float2(r.x, r.w);
    float cornerRadius = (p.y < 0.0) ? selectedY.x : selectedY.y;

    float effR = min(max(cornerRadius, bevelWidth), maxRadius);
    float2 qBevel = abs(p) - (halfSize - effR);
    float2 w = max(qBevel, 0.0.xx);
    float lenW = length(w);

    if (lenW < 1e-4)
    {
        return float2(0.0, 0.0);
    }

    float2 signP = float2(p.x >= 0.0 ? 1.0 : -1.0, p.y >= 0.0 ? 1.0 : -1.0);
    return (w / lenW) * signP;
}

// 基于屏幕空间偏导数 (fwidth) 的亚像素解析抗锯齿覆盖率
float SdfFillAlpha(float sdfDist, float aaWidth)
{
    return saturate(0.5 - sdfDist / max(aaWidth, 1e-4));
}

// 内描边 SDF 环带抗锯齿覆盖率
float SdfInnerBorderAlpha(float sdfDist, float borderThickness, float aaWidth)
{
    if (borderThickness <= 0.01)
    {
        return 0.0;
    }

    float outerEdge = SdfFillAlpha(sdfDist, aaWidth);
    float innerEdge = SdfFillAlpha(sdfDist + borderThickness, aaWidth);
    return saturate(outerEdge - innerEdge);
}

// 保持亮度的色彩饱和度增强 (Vibrancy，防止毛玻璃模糊后暗部发灰发脏)
float3 ApplyVibrancy(float3 rgb, float saturation)
{
    float luma = dot(rgb, float3(0.2126, 0.7152, 0.0722));
    return max(lerp(luma.xxx, rgb, saturation), 0.0.xxx);
}

// Jorge Jimenez 交错梯度高频微噪点 (零纹理采样开销，消除模糊色带并营造磨砂石英微质感)
float InterleavedGradientNoise(float2 pixelPos)
{
    float3 magic = float3(0.06711056, 0.00583715, 52.9829189);
    return frac(magic.z * frac(dot(pixelPos, magic.xy)));
}

// 直通 Alpha 转预乘 Alpha
float4 ToPremultiplied(float4 straightColor)
{
    return float4(straightColor.rgb * straightColor.a, straightColor.a);
}

// Porter-Duff "Source Over" 预乘色彩合成
float4 CompositePremultipliedOver(float4 bgPremul, float4 fgPremul)
{
    return fgPremul + bgPremul * (1.0 - fgPremul.a);
}
