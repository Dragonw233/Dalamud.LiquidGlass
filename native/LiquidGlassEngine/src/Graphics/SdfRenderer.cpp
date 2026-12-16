#include "Graphics/SdfRenderer.h"
#include "Graphics/ShaderCompiler.h"
#include "EmbeddedShaders.h"

#include <cstdio>
#include <cstring>

namespace lg::gfx {

bool SdfRenderer::Initialize(ID3D11Device* device, std::string& outError) noexcept
{
    if (!device)
    {
        outError = "SdfRenderer::Initialize received null ID3D11Device.";
        return false;
    }

    Shutdown();
    m_cpuInstances.reserve(kMaxInstances);

    ComPtr<ID3DBlob> vsBlob;
    if (!ShaderCompiler::CompileFromMemory(
            lg::shaders::GetLiquidGlassHlsl(),
            "LiquidGlass.hlsl",
            "VSMain",
            "vs_5_0",
            vsBlob,
            outError))
    {
        return false;
    }

    ComPtr<ID3DBlob> psBlob;
    if (!ShaderCompiler::CompileFromMemory(
            lg::shaders::GetLiquidGlassHlsl(),
            "LiquidGlass.hlsl",
            "PSMain",
            "ps_5_0",
            psBlob,
            outError))
    {
        return false;
    }

    HRESULT hr = device->CreateVertexShader(
        vsBlob->GetBufferPointer(),
        vsBlob->GetBufferSize(),
        nullptr,
        m_vs.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "CreateVertexShader(LiquidGlass) failed (0x%08X).", static_cast<unsigned>(hr));
        outError = buf;
        return false;
    }

    hr = device->CreatePixelShader(
        psBlob->GetBufferPointer(),
        psBlob->GetBufferSize(),
        nullptr,
        m_ps.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "CreatePixelShader(LiquidGlass) failed (0x%08X).", static_cast<unsigned>(hr));
        outError = buf;
        return false;
    }

    static constexpr D3D11_INPUT_ELEMENT_DESC kInputDesc[] = {
        { "INST_RECT",     0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,   0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INST_RADII",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INST_FILL_TOP", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  32, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INST_FILL_BOT", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  48, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INST_BORDER",   0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  64, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INST_SHADOW",   0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  80, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INST_METRICS",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  96, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INST_GLASS_A",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 112, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INST_GLASS_B",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 128, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "INST_CLIP",     0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 144, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
    };

    hr = device->CreateInputLayout(
        kInputDesc,
        static_cast<UINT>(std::size(kInputDesc)),
        vsBlob->GetBufferPointer(),
        vsBlob->GetBufferSize(),
        m_inputLayout.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "CreateInputLayout(LiquidGlass) failed (0x%08X).", static_cast<unsigned>(hr));
        outError = buf;
        return false;
    }

    D3D11_BUFFER_DESC ibDesc{};
    ibDesc.ByteWidth      = static_cast<UINT>(sizeof(SdfGpuInstance) * kMaxInstances);
    ibDesc.Usage          = D3D11_USAGE_DYNAMIC;
    ibDesc.BindFlags      = D3D11_BIND_VERTEX_BUFFER;
    ibDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    hr = device->CreateBuffer(&ibDesc, nullptr, m_instanceBuffer.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "CreateBuffer(InstanceBuffer) failed.";
        return false;
    }

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth      = sizeof(SdfFrameConstants);
    cbDesc.Usage          = D3D11_USAGE_DYNAMIC;
    cbDesc.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
    cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    hr = device->CreateBuffer(&cbDesc, nullptr, m_frameConstantBuffer.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "CreateBuffer(FrameConstants) failed.";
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
        outError = "CreateSamplerState(LiquidGlass) failed.";
        return false;
    }

    D3D11_BLEND_DESC blendDesc{};
    auto& rtBlend                 = blendDesc.RenderTarget[0];
    rtBlend.BlendEnable           = TRUE;
    rtBlend.SrcBlend              = D3D11_BLEND_ONE;
    rtBlend.DestBlend             = D3D11_BLEND_INV_SRC_ALPHA;
    rtBlend.BlendOp               = D3D11_BLEND_OP_ADD;
    rtBlend.SrcBlendAlpha         = D3D11_BLEND_ONE;
    rtBlend.DestBlendAlpha        = D3D11_BLEND_INV_SRC_ALPHA;
    rtBlend.BlendOpAlpha          = D3D11_BLEND_OP_ADD;
    rtBlend.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;

    hr = device->CreateBlendState(&blendDesc, m_premultipliedBlendState.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "CreateBlendState failed.";
        return false;
    }

    D3D11_RASTERIZER_DESC rsDesc{};
    rsDesc.FillMode        = D3D11_FILL_SOLID;
    rsDesc.CullMode        = D3D11_CULL_NONE;
    rsDesc.DepthClipEnable = TRUE;

    hr = device->CreateRasterizerState(&rsDesc, m_rasterizerState.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "CreateRasterizerState failed.";
        return false;
    }

    D3D11_DEPTH_STENCIL_DESC dsDesc{};
    dsDesc.DepthEnable   = FALSE;
    dsDesc.StencilEnable = FALSE;

    hr = device->CreateDepthStencilState(&dsDesc, m_depthDisabledState.ReleaseAndGetAddressOf());
    if (FAILED(hr))
    {
        outError = "CreateDepthStencilState failed.";
        return false;
    }

    return true;
}

void SdfRenderer::Shutdown() noexcept
{
    m_cpuInstances.clear();
    m_batchHasGlass = false;
    m_depthDisabledState.Reset();
    m_rasterizerState.Reset();
    m_premultipliedBlendState.Reset();
    m_linearClampSampler.Reset();
    m_frameConstantBuffer.Reset();
    m_instanceBuffer.Reset();
    m_inputLayout.Reset();
    m_ps.Reset();
    m_vs.Reset();
}

void SdfRenderer::BeginBatch() noexcept
{
    m_cpuInstances.clear();
    m_batchHasGlass = false;
}

void SdfRenderer::PushSdfPrimitive(const LGSdfRectPrimitive& prim) noexcept
{
    LGGlassRectPrimitive wrapped{};
    wrapped.sdf = prim;
    PushGlassPrimitive(wrapped);
}

void SdfRenderer::PushGlassPrimitive(
    const LGGlassRectPrimitive& prim,
    float clipMinX,
    float clipMinY,
    float clipMaxX,
    float clipMaxY) noexcept
{
    if (m_cpuInstances.size() >= kMaxInstances || prim.sdf.width <= 0.0f || prim.sdf.height <= 0.0f)
    {
        return;
    }

    SdfGpuInstance inst{};
    inst.rectBounds[0] = prim.sdf.x;
    inst.rectBounds[1] = prim.sdf.y;
    inst.rectBounds[2] = prim.sdf.width;
    inst.rectBounds[3] = prim.sdf.height;

    inst.cornerRadii[0] = prim.sdf.cornerRadii.x;
    inst.cornerRadii[1] = prim.sdf.cornerRadii.y;
    inst.cornerRadii[2] = prim.sdf.cornerRadii.z;
    inst.cornerRadii[3] = prim.sdf.cornerRadii.w;

    inst.fillColorTop[0] = prim.sdf.fillColorTop.r;
    inst.fillColorTop[1] = prim.sdf.fillColorTop.g;
    inst.fillColorTop[2] = prim.sdf.fillColorTop.b;
    inst.fillColorTop[3] = prim.sdf.fillColorTop.a;

    inst.fillColorBottom[0] = prim.sdf.fillColorBottom.r;
    inst.fillColorBottom[1] = prim.sdf.fillColorBottom.g;
    inst.fillColorBottom[2] = prim.sdf.fillColorBottom.b;
    inst.fillColorBottom[3] = prim.sdf.fillColorBottom.a;

    inst.borderColor[0] = prim.sdf.borderColor.r;
    inst.borderColor[1] = prim.sdf.borderColor.g;
    inst.borderColor[2] = prim.sdf.borderColor.b;
    inst.borderColor[3] = prim.sdf.borderColor.a;

    inst.shadowColor[0] = prim.sdf.shadowColor.r;
    inst.shadowColor[1] = prim.sdf.shadowColor.g;
    inst.shadowColor[2] = prim.sdf.shadowColor.b;
    inst.shadowColor[3] = prim.sdf.shadowColor.a;

    inst.metrics[0] = prim.sdf.borderThickness;
    inst.metrics[1] = prim.sdf.shadowSoftness;
    inst.metrics[2] = prim.sdf.shadowOffsetX;
    inst.metrics[3] = prim.sdf.shadowOffsetY;

    inst.glassOpticsA[0] = prim.optics.glassOpacity;
    inst.glassOpticsA[1] = prim.optics.blurAmount;
    inst.glassOpticsA[2] = prim.optics.refractionStrength;
    inst.glassOpticsA[3] = prim.optics.bevelWidth;

    inst.glassOpticsB[0] = prim.optics.chromaticDispersion;
    inst.glassOpticsB[1] = prim.optics.specularIntensity;
    inst.glassOpticsB[2] = (prim.optics.vibrancy <= 0.001f) ? 1.0f : prim.optics.vibrancy;
    inst.glassOpticsB[3] = prim.optics.noiseIntensity;

    inst.clipRect[0] = clipMinX;
    inst.clipRect[1] = clipMinY;
    inst.clipRect[2] = clipMaxX;
    inst.clipRect[3] = clipMaxY;

    if (prim.optics.glassOpacity > 0.001f)
    {
        m_batchHasGlass = true;
    }

    m_cpuInstances.push_back(inst);
}

uint32_t SdfRenderer::Flush(
    ID3D11DeviceContext* context,
    ID3D11RenderTargetView* targetRtv,
    const SceneBackdropViews& backdrop,
    float viewportWidth,
    float viewportHeight,
    float timeSeconds) noexcept
{
    if (!context || !targetRtv || m_cpuInstances.empty() || viewportWidth <= 1.0f || viewportHeight <= 1.0f)
    {
        return 0;
    }

    const bool hasBackdrop =
        backdrop.sharpSceneSrv != nullptr &&
        backdrop.mediumBlurSrv != nullptr &&
        backdrop.deepBlurSrv   != nullptr;

    D3D11_MAPPED_SUBRESOURCE mappedCb{};
    if (FAILED(context->Map(m_frameConstantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedCb)))
    {
        return 0;
    }
    SdfFrameConstants cbData{};
    cbData.viewportSize[0]    = viewportWidth;
    cbData.viewportSize[1]    = viewportHeight;
    cbData.invViewportSize[0] = 1.0f / viewportWidth;
    cbData.invViewportSize[1] = 1.0f / viewportHeight;
    cbData.timeSeconds        = timeSeconds;
    cbData.hasSceneTextures   = hasBackdrop ? 1u : 0u;
    std::memcpy(mappedCb.pData, &cbData, sizeof(cbData));
    context->Unmap(m_frameConstantBuffer.Get(), 0);

    D3D11_MAPPED_SUBRESOURCE mappedIb{};
    if (FAILED(context->Map(m_instanceBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedIb)))
    {
        return 0;
    }
    std::memcpy(mappedIb.pData, m_cpuInstances.data(), m_cpuInstances.size() * sizeof(SdfGpuInstance));
    context->Unmap(m_instanceBuffer.Get(), 0);

    context->GSSetShader(nullptr, nullptr, 0);
    context->HSSetShader(nullptr, nullptr, 0);
    context->DSSetShader(nullptr, nullptr, 0);

    ID3D11RenderTargetView* rtvs[1] = { targetRtv };
    context->OMSetRenderTargets(1, rtvs, nullptr);

    static constexpr FLOAT kBlendFactor[4] = { 0.f, 0.f, 0.f, 0.f };
    context->OMSetBlendState(m_premultipliedBlendState.Get(), kBlendFactor, 0xFFFFFFFFu);
    context->OMSetDepthStencilState(m_depthDisabledState.Get(), 0);

    D3D11_VIEWPORT vp{};
    vp.Width    = viewportWidth;
    vp.Height   = viewportHeight;
    vp.MinDepth = 0.0f;
    vp.MaxDepth = 1.0f;
    context->RSSetViewports(1, &vp);
    context->RSSetState(m_rasterizerState.Get());

    context->IASetInputLayout(m_inputLayout.Get());
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

    ID3D11Buffer* vbs[1] = { m_instanceBuffer.Get() };
    const UINT strides[1] = { sizeof(SdfGpuInstance) };
    const UINT offsets[1] = { 0 };
    context->IASetVertexBuffers(0, 1, vbs, strides, offsets);

    ID3D11Buffer* cbs[1] = { m_frameConstantBuffer.Get() };
    context->VSSetShader(m_vs.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, cbs);
    context->PSSetShader(m_ps.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, cbs);

    ID3D11ShaderResourceView* srvs[3] = {
        backdrop.sharpSceneSrv,
        backdrop.mediumBlurSrv,
        backdrop.deepBlurSrv
    };
    context->PSSetShaderResources(0, 3, srvs);

    ID3D11SamplerState* samplers[1] = { m_linearClampSampler.Get() };
    context->PSSetSamplers(0, 1, samplers);

    context->DrawInstanced(6, static_cast<UINT>(m_cpuInstances.size()), 0, 0);

    // 解除纹理绑定，养成零残留状态好习惯
    ID3D11ShaderResourceView* nullSrvs[3] = { nullptr, nullptr, nullptr };
    context->PSSetShaderResources(0, 3, nullSrvs);

    return 1;
}

} // namespace lg::gfx
