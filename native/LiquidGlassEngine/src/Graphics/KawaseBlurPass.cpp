#include "Graphics/KawaseBlurPass.h"
#include "Graphics/ShaderCompiler.h"
#include "EmbeddedShaders.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace lg::gfx {

bool KawaseBlurPass::Initialize(ID3D11Device* device, std::string& outError) noexcept
{
    if (!device)
    {
        outError = "KawaseBlurPass::Initialize received null ID3D11Device.";
        return false;
    }

    Shutdown();

    ComPtr<ID3DBlob> vsBlob;
    if (!ShaderCompiler::CompileFromMemory(
            lg::shaders::GetKawaseBlurHlsl(),
            "KawaseBlur.hlsl",
            "VSMain",
            "vs_5_0",
            vsBlob,
            outError))
    {
        return false;
    }

    ComPtr<ID3DBlob> downBlob;
    if (!ShaderCompiler::CompileFromMemory(
            lg::shaders::GetKawaseBlurHlsl(),
            "KawaseBlur.hlsl",
            "PSDownsample",
            "ps_5_0",
            downBlob,
            outError))
    {
        return false;
    }

    ComPtr<ID3DBlob> upBlob;
    if (!ShaderCompiler::CompileFromMemory(
            lg::shaders::GetKawaseBlurHlsl(),
            "KawaseBlur.hlsl",
            "PSUpsample",
            "ps_5_0",
            upBlob,
            outError))
    {
        return false;
    }

    HRESULT hr = device->CreateVertexShader(
        vsBlob->GetBufferPointer(),
        vsBlob->GetBufferSize(),
        nullptr,
        m_fullscreenVs.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "KawaseBlurPass CreateVertexShader failed.";
        return false;
    }

    hr = device->CreatePixelShader(
        downBlob->GetBufferPointer(),
        downBlob->GetBufferSize(),
        nullptr,
        m_downsamplePs.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "KawaseBlurPass CreatePixelShader(Downsample) failed.";
        return false;
    }

    hr = device->CreatePixelShader(
        upBlob->GetBufferPointer(),
        upBlob->GetBufferSize(),
        nullptr,
        m_upsamplePs.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "KawaseBlurPass CreatePixelShader(Upsample) failed.";
        return false;
    }

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth      = sizeof(KawaseBlurConstants);
    cbDesc.Usage          = D3D11_USAGE_DYNAMIC;
    cbDesc.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
    cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    hr = device->CreateBuffer(&cbDesc, nullptr, m_constantBuffer.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "KawaseBlurPass CreateBuffer(CB) failed.";
        return false;
    }

    D3D11_SAMPLER_DESC sampDesc{};
    sampDesc.Filter         = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampDesc.AddressU       = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressV       = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW       = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampDesc.MinLOD         = 0.0f;
    sampDesc.MaxLOD         = D3D11_FLOAT32_MAX;

    hr = device->CreateSamplerState(&sampDesc, m_linearClampSampler.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "KawaseBlurPass CreateSamplerState failed.";
        return false;
    }

    D3D11_BLEND_DESC blendDesc{};
    blendDesc.RenderTarget[0].BlendEnable           = FALSE;
    blendDesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    hr = device->CreateBlendState(&blendDesc, m_opaqueBlendState.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "KawaseBlurPass CreateBlendState failed.";
        return false;
    }

    D3D11_RASTERIZER_DESC rsDesc{};
    rsDesc.FillMode        = D3D11_FILL_SOLID;
    rsDesc.CullMode        = D3D11_CULL_NONE;
    rsDesc.DepthClipEnable = TRUE;
    hr = device->CreateRasterizerState(&rsDesc, m_rasterizerState.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "KawaseBlurPass CreateRasterizerState failed.";
        return false;
    }

    D3D11_DEPTH_STENCIL_DESC dsDesc{};
    dsDesc.DepthEnable   = FALSE;
    dsDesc.StencilEnable = FALSE;
    hr = device->CreateDepthStencilState(&dsDesc, m_depthDisabledState.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "KawaseBlurPass CreateDepthStencilState failed.";
        return false;
    }

    return true;
}

void KawaseBlurPass::ReleaseRenderTargets() noexcept
{
    for (auto& mip : m_mips)
    {
        mip.Reset();
    }
    m_mediumOut.Reset();
    m_cachedSceneWidth  = 0;
    m_cachedSceneHeight = 0;
    m_cachedFormat      = DXGI_FORMAT_UNKNOWN;
}

void KawaseBlurPass::Shutdown() noexcept
{
    ReleaseRenderTargets();
    m_depthDisabledState.Reset();
    m_rasterizerState.Reset();
    m_opaqueBlendState.Reset();
    m_linearClampSampler.Reset();
    m_constantBuffer.Reset();
    m_upsamplePs.Reset();
    m_downsamplePs.Reset();
    m_fullscreenVs.Reset();
}

bool KawaseBlurPass::CreateBlurSurface(
    ID3D11Device* device,
    uint32_t width,
    uint32_t height,
    DXGI_FORMAT format,
    BlurSurface& outSurface,
    std::string& outError) noexcept
{
    outSurface.Reset();

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width            = width;
    desc.Height           = height;
    desc.MipLevels        = 1;
    desc.ArraySize        = 1;
    desc.Format           = format;
    desc.SampleDesc.Count = 1;
    desc.Usage            = D3D11_USAGE_DEFAULT;
    desc.BindFlags        = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;

    HRESULT hr = device->CreateTexture2D(&desc, nullptr, outSurface.tex.ReleaseAndGetAddressOf());
    if (FAILED(hr) || !outSurface.tex)
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "Kawase CreateTexture2D(%ux%u) failed (0x%08X).", width, height, static_cast<unsigned>(hr));
        outError = buf;
        return false;
    }

    hr = device->CreateRenderTargetView(outSurface.tex.Get(), nullptr, outSurface.rtv.ReleaseAndGetAddressOf());
    if (FAILED(hr) || !outSurface.rtv)
    {
        outError = "Kawase CreateRenderTargetView failed.";
        outSurface.Reset();
        return false;
    }

    hr = device->CreateShaderResourceView(outSurface.tex.Get(), nullptr, outSurface.srv.ReleaseAndGetAddressOf());
    if (FAILED(hr) || !outSurface.srv)
    {
        outError = "Kawase CreateShaderResourceView failed.";
        outSurface.Reset();
        return false;
    }

    outSurface.width  = width;
    outSurface.height = height;
    return true;
}

bool KawaseBlurPass::EnsurePyramidAllocated(
    ID3D11Device* device,
    uint32_t sceneWidth,
    uint32_t sceneHeight,
    DXGI_FORMAT rtFormat,
    std::string& outError) noexcept
{
    if (m_mips[0].srv && m_mediumOut.srv &&
        m_cachedSceneWidth == sceneWidth &&
        m_cachedSceneHeight == sceneHeight &&
        m_cachedFormat == rtFormat)
    {
        return true;
    }

    ReleaseRenderTargets();

    uint32_t w = sceneWidth;
    uint32_t h = sceneHeight;
    for (uint32_t i = 0; i < kMipCount; ++i)
    {
        w = std::max(1u, w >> 1);
        h = std::max(1u, h >> 1);
        if (!CreateBlurSurface(device, w, h, rtFormat, m_mips[i], outError))
        {
            ReleaseRenderTargets();
            return false;
        }
    }

    // 额外分配一张与 Mip[0] 同尺寸 (1/2 分辨率) 的轻磨砂缓冲，消除多材质同屏时的 SRV/RTV 冲突
    if (!CreateBlurSurface(device, m_mips[0].width, m_mips[0].height, rtFormat, m_mediumOut, outError))
    {
        ReleaseRenderTargets();
        return false;
    }

    m_cachedSceneWidth  = sceneWidth;
    m_cachedSceneHeight = sceneHeight;
    m_cachedFormat      = rtFormat;
    return true;
}

void KawaseBlurPass::DispatchPass(
    ID3D11DeviceContext* context,
    ID3D11ShaderResourceView* inputSrv,
    uint32_t srcWidth,
    uint32_t srcHeight,
    const BlurSurface& dest,
    ID3D11PixelShader* pixelShader,
    float blurOffset) noexcept
{
    // 严格遵守 DX11 资源屏障规则：绑定新 RTV 前必须先解绑 PS SRV 槽位，避免读写冲突
    ID3D11ShaderResourceView* nullSrvs[1] = { nullptr };
    context->PSSetShaderResources(0, 1, nullSrvs);

    ID3D11RenderTargetView* rtvs[1] = { dest.rtv.Get() };
    context->OMSetRenderTargets(1, rtvs, nullptr);

    D3D11_VIEWPORT vp{};
    vp.Width    = static_cast<float>(dest.width);
    vp.Height   = static_cast<float>(dest.height);
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    context->RSSetViewports(1, &vp);

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (SUCCEEDED(context->Map(m_constantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        KawaseBlurConstants cb{};
        cb.sourceTexelSize[0] = 1.0f / static_cast<float>(std::max(1u, srcWidth));
        cb.sourceTexelSize[1] = 1.0f / static_cast<float>(std::max(1u, srcHeight));
        cb.blurOffset         = blurOffset;
        std::memcpy(mapped.pData, &cb, sizeof(cb));
        context->Unmap(m_constantBuffer.Get(), 0);
    }

    context->PSSetShader(pixelShader, nullptr, 0);
    ID3D11ShaderResourceView* srvs[1] = { inputSrv };
    context->PSSetShaderResources(0, 1, srvs);

    context->Draw(3, 0);
}

uint32_t KawaseBlurPass::Execute(
    ID3D11Device* device,
    ID3D11DeviceContext* context,
    ID3D11ShaderResourceView* sceneSharpSrv,
    uint32_t sceneWidth,
    uint32_t sceneHeight,
    DXGI_FORMAT sceneFormat,
    float radiusMultiplier,
    std::string& outError) noexcept
{
    if (!device || !context || !sceneSharpSrv || sceneWidth < 4 || sceneHeight < 4)
    {
        return 0;
    }

    // HDR SwapChain 使用 FP16 保持高动态范围高光散景，SDR 使用标准 RGBA8_UNORM
    const DXGI_FORMAT blurFmt = (sceneFormat == DXGI_FORMAT_R16G16B16A16_FLOAT ||
                                 sceneFormat == DXGI_FORMAT_R10G10B10A2_UNORM)
        ? DXGI_FORMAT_R16G16B16A16_FLOAT
        : DXGI_FORMAT_R8G8B8A8_UNORM;

    if (!EnsurePyramidAllocated(device, sceneWidth, sceneHeight, blurFmt, outError))
    {
        return 0;
    }

    const float step = std::clamp(radiusMultiplier, 0.5f, 2.5f);

    // 配置全屏无顶点缓冲管线
    context->GSSetShader(nullptr, nullptr, 0);
    context->HSSetShader(nullptr, nullptr, 0);
    context->DSSetShader(nullptr, nullptr, 0);
    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    static constexpr FLOAT kBlendFactor[4] = { 0.f, 0.f, 0.f, 0.f };
    context->OMSetBlendState(m_opaqueBlendState.Get(), kBlendFactor, 0xFFFFFFFFu);
    context->OMSetDepthStencilState(m_depthDisabledState.Get(), 0);
    context->RSSetState(m_rasterizerState.Get());

    context->VSSetShader(m_fullscreenVs.Get(), nullptr, 0);

    ID3D11Buffer* cbs[1] = { m_constantBuffer.Get() };
    context->PSSetConstantBuffers(0, 1, cbs);

    ID3D11SamplerState* samplers[1] = { m_linearClampSampler.Get() };
    context->PSSetSamplers(0, 1, samplers);

    // 1. 4 级连续 Dual-Kawase 降采样: Full -> 1/2 -> 1/4 -> 1/8 -> 1/16
    DispatchPass(context, sceneSharpSrv, sceneWidth, sceneHeight, m_mips[0], m_downsamplePs.Get(), 1.0f * step);
    DispatchPass(context, m_mips[0].srv.Get(), m_mips[0].width, m_mips[0].height, m_mips[1], m_downsamplePs.Get(), 1.15f * step);
    DispatchPass(context, m_mips[1].srv.Get(), m_mips[1].width, m_mips[1].height, m_mips[2], m_downsamplePs.Get(), 1.25f * step);
    DispatchPass(context, m_mips[2].srv.Get(), m_mips[2].width, m_mips[2].height, m_mips[3], m_downsamplePs.Get(), 1.35f * step);

    // 2. 分支 A: 1/4 -> 1/2 帐篷核升采样，生成细腻中度磨砂纹理 (MediumBlurSrv)
    DispatchPass(context, m_mips[1].srv.Get(), m_mips[1].width, m_mips[1].height, m_mediumOut, m_upsamplePs.Get(), 1.0f * step);

    // 3. 分支 B: 1/16 -> 1/8 -> 1/4 -> 1/2 全链路帐篷核升采样，生成深层丝滑毛玻璃纹理 (DeepBlurSrv)
    DispatchPass(context, m_mips[3].srv.Get(), m_mips[3].width, m_mips[3].height, m_mips[2], m_upsamplePs.Get(), 1.35f * step);
    DispatchPass(context, m_mips[2].srv.Get(), m_mips[2].width, m_mips[2].height, m_mips[1], m_upsamplePs.Get(), 1.20f * step);
    DispatchPass(context, m_mips[1].srv.Get(), m_mips[1].width, m_mips[1].height, m_mips[0], m_upsamplePs.Get(), 1.05f * step);

    // 清理绑定槽位，确保后续 LiquidGlass.hlsl 安全采样 m_mediumOut.srv 与 m_mips[0].srv
    ID3D11ShaderResourceView* nullSrvs[1] = { nullptr };
    context->PSSetShaderResources(0, 1, nullSrvs);
    context->OMSetRenderTargets(0, nullptr, nullptr);

    return 8;
}

} // namespace lg::gfx
