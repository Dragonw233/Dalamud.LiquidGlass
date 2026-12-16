#pragma once

#include "LiquidGlassAPI.h"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>
#include <vector>

namespace lg::gfx {

// 与 LiquidGlass.hlsl VSInstanceInput 严格 16 字节对齐的 GPU 实例数据 (160 Bytes)
struct SdfGpuInstance
{
    float rectBounds[4];      // x, y, width, height
    float cornerRadii[4];     // TL, TR, BR, BL
    float fillColorTop[4];    // Straight RGBA
    float fillColorBottom[4]; // Straight RGBA
    float borderColor[4];     // Straight RGBA
    float shadowColor[4];     // Straight RGBA
    float metrics[4];         // borderThickness, shadowSoftness, shadowOffsetX, shadowOffsetY
    float glassOpticsA[4];    // glassOpacity, blurAmount, refractionStrength, bevelWidth
    float glassOpticsB[4];    // chromaticDispersion, specularIntensity, vibrancy, noiseIntensity
    float clipRect[4];        // minX, minY, maxX, maxY
};
static_assert(sizeof(SdfGpuInstance) == 160, "SdfGpuInstance must be exactly 160 bytes.");

// 与 LiquidGlass.hlsl cbuffer FrameConstants : register(b0) 对齐 (32 Bytes)
struct alignas(16) SdfFrameConstants
{
    float    viewportSize[2];
    float    invViewportSize[2];
    float    timeSeconds;
    uint32_t hasSceneTextures;
    float    _pad[2];
};
static_assert(sizeof(SdfFrameConstants) == 32, "SdfFrameConstants must be 32 bytes.");

struct SceneBackdropViews
{
    ID3D11ShaderResourceView* sharpSceneSrv  = nullptr;
    ID3D11ShaderResourceView* mediumBlurSrv  = nullptr;
    ID3D11ShaderResourceView* deepBlurSrv    = nullptr;
};

class SdfRenderer final
{
public:
    static constexpr uint32_t kMaxInstances = 2048;

    SdfRenderer() = default;
    ~SdfRenderer() noexcept { Shutdown(); }

    SdfRenderer(const SdfRenderer&)            = delete;
    SdfRenderer& operator=(const SdfRenderer&) = delete;

    bool Initialize(ID3D11Device* device, std::string& outError) noexcept;
    void Shutdown() noexcept;

    void BeginBatch() noexcept;
    void PushSdfPrimitive(const LGSdfRectPrimitive& prim) noexcept;
    void PushGlassPrimitive(
        const LGGlassRectPrimitive& prim,
        float clipMinX = -1e6f,
        float clipMinY = -1e6f,
        float clipMaxX = 1e6f,
        float clipMaxY = 1e6f) noexcept;

    uint32_t Flush(
        ID3D11DeviceContext* context,
        ID3D11RenderTargetView* targetRtv,
        const SceneBackdropViews& backdrop,
        float viewportWidth,
        float viewportHeight,
        float timeSeconds) noexcept;

    uint32_t GetQueuedCount() const noexcept { return static_cast<uint32_t>(m_cpuInstances.size()); }
    bool     HasGlassPrimitives() const noexcept { return m_batchHasGlass; }

private:
    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    ComPtr<ID3D11VertexShader>      m_vs;
    ComPtr<ID3D11PixelShader>       m_ps;
    ComPtr<ID3D11InputLayout>       m_inputLayout;
    ComPtr<ID3D11Buffer>            m_instanceBuffer;
    ComPtr<ID3D11Buffer>            m_frameConstantBuffer;
    ComPtr<ID3D11SamplerState>      m_linearClampSampler;
    ComPtr<ID3D11BlendState>        m_premultipliedBlendState;
    ComPtr<ID3D11RasterizerState>   m_rasterizerState;
    ComPtr<ID3D11DepthStencilState> m_depthDisabledState;

    std::vector<SdfGpuInstance> m_cpuInstances;
    bool                        m_batchHasGlass = false;
};

} // namespace lg::gfx
