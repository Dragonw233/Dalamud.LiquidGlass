#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>

namespace lg::gfx {

struct alignas(16) KawaseBlurConstants
{
    float sourceTexelSize[2];
    float blurOffset;
    float _pad;
};
static_assert(sizeof(KawaseBlurConstants) == 16, "KawaseBlurConstants must be 16 bytes.");

// Dual-Kawase 多级金字塔实时背景模糊管线：
// 预分配 4 级降采样链 (1/2 -> 1/4 -> 1/8 -> 1/16) 与双路帐篷核升采样输出：
// 1. MediumBlurSrv (1/2 分辨率，细腻轻磨砂，用于边缘清透折射过渡与高透水晶)
// 2. DeepBlurSrv   (1/2 分辨率重建的 4 级深散景，等效 ~64px 高斯核，无低分网格伪影)
class KawaseBlurPass final
{
public:
    static constexpr uint32_t kMipCount = 4;

    KawaseBlurPass() = default;
    ~KawaseBlurPass() noexcept { Shutdown(); }

    KawaseBlurPass(const KawaseBlurPass&)            = delete;
    KawaseBlurPass& operator=(const KawaseBlurPass&) = delete;

    bool Initialize(ID3D11Device* device, std::string& outError) noexcept;
    void Shutdown() noexcept;
    void ReleaseRenderTargets() noexcept;

    uint32_t Execute(
        ID3D11Device* device,
        ID3D11DeviceContext* context,
        ID3D11ShaderResourceView* sceneSharpSrv,
        uint32_t sceneWidth,
        uint32_t sceneHeight,
        DXGI_FORMAT sceneFormat,
        float radiusMultiplier,
        std::string& outError) noexcept;

    ID3D11ShaderResourceView* GetMediumBlurSrv() const noexcept { return m_mediumOut.srv.Get(); }
    ID3D11ShaderResourceView* GetDeepBlurSrv() const noexcept { return m_mips[0].srv.Get(); }

private:
    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    struct BlurSurface
    {
        ComPtr<ID3D11Texture2D>          tex;
        ComPtr<ID3D11RenderTargetView>   rtv;
        ComPtr<ID3D11ShaderResourceView> srv;
        uint32_t                         width  = 0;
        uint32_t                         height = 0;

        void Reset() noexcept
        {
            srv.Reset();
            rtv.Reset();
            tex.Reset();
            width  = 0;
            height = 0;
        }
    };

    bool EnsurePyramidAllocated(
        ID3D11Device* device,
        uint32_t sceneWidth,
        uint32_t sceneHeight,
        DXGI_FORMAT rtFormat,
        std::string& outError) noexcept;

    static bool CreateBlurSurface(
        ID3D11Device* device,
        uint32_t width,
        uint32_t height,
        DXGI_FORMAT format,
        BlurSurface& outSurface,
        std::string& outError) noexcept;

    void DispatchPass(
        ID3D11DeviceContext* context,
        ID3D11ShaderResourceView* inputSrv,
        uint32_t srcWidth,
        uint32_t srcHeight,
        const BlurSurface& dest,
        ID3D11PixelShader* pixelShader,
        float blurOffset) noexcept;

    ComPtr<ID3D11VertexShader>      m_fullscreenVs;
    ComPtr<ID3D11PixelShader>       m_downsamplePs;
    ComPtr<ID3D11PixelShader>       m_upsamplePs;
    ComPtr<ID3D11Buffer>            m_constantBuffer;
    ComPtr<ID3D11SamplerState>      m_linearClampSampler;
    ComPtr<ID3D11BlendState>        m_opaqueBlendState;
    ComPtr<ID3D11RasterizerState>   m_rasterizerState;
    ComPtr<ID3D11DepthStencilState> m_depthDisabledState;

    BlurSurface m_mips[kMipCount]{};
    BlurSurface m_mediumOut{};

    uint32_t    m_cachedSceneWidth  = 0;
    uint32_t    m_cachedSceneHeight = 0;
    DXGI_FORMAT m_cachedFormat      = DXGI_FORMAT_UNKNOWN;
};

} // namespace lg::gfx
