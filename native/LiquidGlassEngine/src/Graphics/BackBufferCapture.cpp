#include "Graphics/BackBufferCapture.h"
#include <cstdio>

namespace lg::gfx {

DXGI_FORMAT BackBufferCapture::ResolveColorFormat(DXGI_FORMAT rawFormat) noexcept
{
    switch (rawFormat)
    {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
    case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
    case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
        return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS:
        return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS:
        return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default:
        return rawFormat;
    }
}

void BackBufferCapture::ReleaseResources() noexcept
{
    m_capturedSrv.Reset();
    m_capturedTex.Reset();
    m_width     = 0;
    m_height    = 0;
    m_srvFormat = DXGI_FORMAT_UNKNOWN;
}

bool BackBufferCapture::EnsureAllocated(
    ID3D11Device* device,
    uint32_t width,
    uint32_t height,
    DXGI_FORMAT srvFormat,
    std::string& outError) noexcept
{
    if (m_capturedTex && m_capturedSrv &&
        m_width == width && m_height == height && m_srvFormat == srvFormat)
    {
        return true;
    }

    ReleaseResources();

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width            = width;
    desc.Height           = height;
    desc.MipLevels        = 1;
    desc.ArraySize        = 1;
    desc.Format           = srvFormat;
    desc.SampleDesc.Count = 1;
    desc.Usage            = D3D11_USAGE_DEFAULT;
    desc.BindFlags        = D3D11_BIND_SHADER_RESOURCE;

    HRESULT hr = device->CreateTexture2D(&desc, nullptr, m_capturedTex.ReleaseAndGetAddressOf());
    if (FAILED(hr) || !m_capturedTex)
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "BackBufferCapture CreateTexture2D failed (0x%08X).", static_cast<unsigned>(hr));
        outError = buf;
        return false;
    }

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
    srvDesc.Format                    = srvFormat;
    srvDesc.ViewDimension             = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MostDetailedMip = 0;
    srvDesc.Texture2D.MipLevels       = 1;

    hr = device->CreateShaderResourceView(m_capturedTex.Get(), &srvDesc, m_capturedSrv.ReleaseAndGetAddressOf());
    if (FAILED(hr) || !m_capturedSrv)
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "BackBufferCapture CreateShaderResourceView failed (0x%08X).", static_cast<unsigned>(hr));
        outError = buf;
        ReleaseResources();
        return false;
    }

    m_width     = width;
    m_height    = height;
    m_srvFormat = srvFormat;
    return true;
}

bool BackBufferCapture::Capture(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    ID3D11Texture2D* backBufferTex,
    std::string& outError) noexcept
{
    if (!device || !context || !backBufferTex)
    {
        outError = "BackBufferCapture::Capture received null DX11 handle.";
        return false;
    }

    D3D11_TEXTURE2D_DESC srcDesc{};
    backBufferTex->GetDesc(&srcDesc);
    if (srcDesc.Width == 0 || srcDesc.Height == 0)
    {
        outError = "BackBuffer texture has zero dimensions.";
        return false;
    }

    // 注意：CopyResource 要求源与目标纹理底层数据格式组兼容，使用 ResolveColorFormat 处理 Typeless/sRGB
    const DXGI_FORMAT targetFmt = ResolveColorFormat(srcDesc.Format);

    // 若源纹理本身带 _SRGB 或 _TYPELESS，CopyResource 支持相同位数格式家族间拷贝；
    // 为保证 100% 驱动兼容，当非 MSAA 且源格式非 Typeless 时直接采用同格式纹理 + UNORM SRV，或直接匹配颜色格式
    const DXGI_FORMAT allocTexFmt = (srcDesc.SampleDesc.Count == 1) ? srcDesc.Format : targetFmt;

    if (!m_capturedTex || m_width != srcDesc.Width || m_height != srcDesc.Height || m_srvFormat != targetFmt)
    {
        ReleaseResources();

        D3D11_TEXTURE2D_DESC texDesc{};
        texDesc.Width            = srcDesc.Width;
        texDesc.Height           = srcDesc.Height;
        texDesc.MipLevels        = 1;
        texDesc.ArraySize        = 1;
        texDesc.Format           = allocTexFmt;
        texDesc.SampleDesc.Count = 1;
        texDesc.Usage            = D3D11_USAGE_DEFAULT;
        texDesc.BindFlags        = D3D11_BIND_SHADER_RESOURCE;

        HRESULT hr = device->CreateTexture2D(&texDesc, nullptr, m_capturedTex.ReleaseAndGetAddressOf());
        if (FAILED(hr) || !m_capturedTex)
        {
            // 若源格式较特殊不支持直接绑定 SRV，则回退到标准 R8G8B8A8_UNORM / targetFmt
            if (!EnsureAllocated(device, srcDesc.Width, srcDesc.Height, targetFmt, outError))
            {
                return false;
            }
        }
        else
        {
            D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc{};
            srvDesc.Format                    = targetFmt;
            srvDesc.ViewDimension             = D3D11_SRV_DIMENSION_TEXTURE2D;
            srvDesc.Texture2D.MostDetailedMip = 0;
            srvDesc.Texture2D.MipLevels       = 1;

            hr = device->CreateShaderResourceView(m_capturedTex.Get(), &srvDesc, m_capturedSrv.ReleaseAndGetAddressOf());
            if (FAILED(hr) || !m_capturedSrv)
            {
                char buf[128]{};
                std::snprintf(buf, sizeof(buf), "BackBufferCapture CreateSRV failed (0x%08X).", static_cast<unsigned>(hr));
                outError = buf;
                ReleaseResources();
                return false;
            }

            m_width     = srcDesc.Width;
            m_height    = srcDesc.Height;
            m_srvFormat = targetFmt;
        }
    }

    if (srcDesc.SampleDesc.Count > 1)
    {
        context->ResolveSubresource(m_capturedTex.Get(), 0, backBufferTex, 0, m_srvFormat);
    }
    else
    {
        context->CopyResource(m_capturedTex.Get(), backBufferTex);
    }

    return true;
}

} // namespace lg::gfx
