#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>

namespace lg::gfx {

// 负责截取当前帧游戏 BackBuffer 到常驻预分配 ShaderResource 纹理：
// 仅在首次启用或游戏窗口分辨率改变时分配一次纹理，每帧仅执行纯 GPU DMA CopyResource / ResolveSubresource。
class BackBufferCapture final
{
public:
    BackBufferCapture() = default;
    ~BackBufferCapture() noexcept { ReleaseResources(); }

    BackBufferCapture(const BackBufferCapture&)            = delete;
    BackBufferCapture& operator=(const BackBufferCapture&) = delete;

    void ReleaseResources() noexcept;

    bool Capture(
        ID3D11Device* device,
        ID3D11DeviceContext* context,
        ID3D11Texture2D* backBufferTex,
        std::string& outError) noexcept;

    ID3D11ShaderResourceView* GetCapturedSrv() const noexcept { return m_capturedSrv.Get(); }
    uint32_t                  GetWidth() const noexcept { return m_width; }
    uint32_t                  GetHeight() const noexcept { return m_height; }
    DXGI_FORMAT               GetFormat() const noexcept { return m_srvFormat; }

    static DXGI_FORMAT ResolveColorFormat(DXGI_FORMAT rawFormat) noexcept;

private:
    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    bool EnsureAllocated(
        ID3D11Device* device,
        uint32_t width,
        uint32_t height,
        DXGI_FORMAT srvFormat,
        std::string& outError) noexcept;

    ComPtr<ID3D11Texture2D>          m_capturedTex;
    ComPtr<ID3D11ShaderResourceView> m_capturedSrv;
    uint32_t                         m_width     = 0;
    uint32_t                         m_height    = 0;
    DXGI_FORMAT                      m_srvFormat = DXGI_FORMAT_UNKNOWN;
};

} // namespace lg::gfx
