#include "Core/D3D11StateGuard.h"

namespace lg::core {

D3D11StateGuard::D3D11StateGuard(ID3D11DeviceContext* context) noexcept
    : m_ctx(context)
{
    if (!m_ctx)
    {
        return;
    }

    // 1. Output Merger
    ID3D11RenderTargetView* rawRtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11DepthStencilView* rawDsv = nullptr;
    m_ctx->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rawRtvs, &rawDsv);
    for (UINT i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
    {
        m_rtvs[i].Attach(rawRtvs[i]);
    }
    m_dsv.Attach(rawDsv);

    m_ctx->OMGetBlendState(m_blendState.ReleaseAndGetAddressOf(), m_blendFactor, &m_sampleMask);
    m_ctx->OMGetDepthStencilState(m_depthStencilState.ReleaseAndGetAddressOf(), &m_stencilRef);

    // 2. Rasterizer
    m_ctx->RSGetState(m_rasterizerState.ReleaseAndGetAddressOf());
    m_ctx->RSGetViewports(&m_numViewports, m_viewports);
    m_ctx->RSGetScissorRects(&m_numScissorRects, m_scissorRects);

    // 3. Input Assembler
    m_ctx->IAGetPrimitiveTopology(&m_topology);
    m_ctx->IAGetInputLayout(m_inputLayout.ReleaseAndGetAddressOf());

    ID3D11Buffer* rawVbs[2]{};
    m_ctx->IAGetVertexBuffers(0, 2, rawVbs, m_vbStrides, m_vbOffsets);
    m_vertexBuffers[0].Attach(rawVbs[0]);
    m_vertexBuffers[1].Attach(rawVbs[1]);

    m_ctx->IAGetIndexBuffer(m_indexBuffer.ReleaseAndGetAddressOf(), &m_ibFormat, &m_ibOffset);

    // 4. Shaders (VS / PS / GS / HS / DS)
    ID3D11ClassInstance* rawVsInst[256]{};
    m_ctx->VSGetShader(m_vs.ReleaseAndGetAddressOf(), rawVsInst, &m_vsInstancesCount);
    for (UINT i = 0; i < m_vsInstancesCount; ++i)
    {
        m_vsInstances[i].Attach(rawVsInst[i]);
    }
    ID3D11Buffer* rawVsCbs[2]{};
    m_ctx->VSGetConstantBuffers(0, 2, rawVsCbs);
    m_vsConstantBuffers[0].Attach(rawVsCbs[0]);
    m_vsConstantBuffers[1].Attach(rawVsCbs[1]);

    ID3D11ClassInstance* rawPsInst[256]{};
    m_ctx->PSGetShader(m_ps.ReleaseAndGetAddressOf(), rawPsInst, &m_psInstancesCount);
    for (UINT i = 0; i < m_psInstancesCount; ++i)
    {
        m_psInstances[i].Attach(rawPsInst[i]);
    }
    ID3D11Buffer* rawPsCbs[2]{};
    m_ctx->PSGetConstantBuffers(0, 2, rawPsCbs);
    m_psConstantBuffers[0].Attach(rawPsCbs[0]);
    m_psConstantBuffers[1].Attach(rawPsCbs[1]);

    ID3D11ShaderResourceView* rawPsSrvs[4]{};
    m_ctx->PSGetShaderResources(0, 4, rawPsSrvs);
    for (UINT i = 0; i < 4; ++i)
    {
        m_psSrvs[i].Attach(rawPsSrvs[i]);
    }

    ID3D11SamplerState* rawPsSamplers[2]{};
    m_ctx->PSGetSamplers(0, 2, rawPsSamplers);
    m_psSamplers[0].Attach(rawPsSamplers[0]);
    m_psSamplers[1].Attach(rawPsSamplers[1]);

    ID3D11ClassInstance* rawGsInst[256]{};
    m_ctx->GSGetShader(m_gs.ReleaseAndGetAddressOf(), rawGsInst, &m_gsInstancesCount);
    for (UINT i = 0; i < m_gsInstancesCount; ++i)
    {
        m_gsInstances[i].Attach(rawGsInst[i]);
    }

    ID3D11ClassInstance* rawHsInst[256]{};
    m_ctx->HSGetShader(m_hs.ReleaseAndGetAddressOf(), rawHsInst, &m_hsInstancesCount);
    for (UINT i = 0; i < m_hsInstancesCount; ++i)
    {
        m_hsInstances[i].Attach(rawHsInst[i]);
    }

    ID3D11ClassInstance* rawDsInst[256]{};
    m_ctx->DSGetShader(m_ds.ReleaseAndGetAddressOf(), rawDsInst, &m_dsInstancesCount);
    for (UINT i = 0; i < m_dsInstancesCount; ++i)
    {
        m_dsInstances[i].Attach(rawDsInst[i]);
    }
}

D3D11StateGuard::~D3D11StateGuard() noexcept
{
    if (!m_ctx)
    {
        return;
    }

    // 还原 Shaders
    ID3D11ClassInstance* rawDsInst[256]{};
    for (UINT i = 0; i < m_dsInstancesCount; ++i) rawDsInst[i] = m_dsInstances[i].Get();
    m_ctx->DSSetShader(m_ds.Get(), rawDsInst, m_dsInstancesCount);

    ID3D11ClassInstance* rawHsInst[256]{};
    for (UINT i = 0; i < m_hsInstancesCount; ++i) rawHsInst[i] = m_hsInstances[i].Get();
    m_ctx->HSSetShader(m_hs.Get(), rawHsInst, m_hsInstancesCount);

    ID3D11ClassInstance* rawGsInst[256]{};
    for (UINT i = 0; i < m_gsInstancesCount; ++i) rawGsInst[i] = m_gsInstances[i].Get();
    m_ctx->GSSetShader(m_gs.Get(), rawGsInst, m_gsInstancesCount);

    ID3D11ClassInstance* rawPsInst[256]{};
    for (UINT i = 0; i < m_psInstancesCount; ++i) rawPsInst[i] = m_psInstances[i].Get();
    m_ctx->PSSetShader(m_ps.Get(), rawPsInst, m_psInstancesCount);

    ID3D11Buffer* rawPsCbs[2] = { m_psConstantBuffers[0].Get(), m_psConstantBuffers[1].Get() };
    m_ctx->PSSetConstantBuffers(0, 2, rawPsCbs);

    ID3D11ShaderResourceView* rawPsSrvs[4] = {
        m_psSrvs[0].Get(), m_psSrvs[1].Get(), m_psSrvs[2].Get(), m_psSrvs[3].Get()
    };
    m_ctx->PSSetShaderResources(0, 4, rawPsSrvs);

    ID3D11SamplerState* rawPsSamplers[2] = { m_psSamplers[0].Get(), m_psSamplers[1].Get() };
    m_ctx->PSSetSamplers(0, 2, rawPsSamplers);

    ID3D11ClassInstance* rawVsInst[256]{};
    for (UINT i = 0; i < m_vsInstancesCount; ++i) rawVsInst[i] = m_vsInstances[i].Get();
    m_ctx->VSSetShader(m_vs.Get(), rawVsInst, m_vsInstancesCount);

    ID3D11Buffer* rawVsCbs[2] = { m_vsConstantBuffers[0].Get(), m_vsConstantBuffers[1].Get() };
    m_ctx->VSSetConstantBuffers(0, 2, rawVsCbs);

    // 还原 Input Assembler
    m_ctx->IASetPrimitiveTopology(m_topology);
    m_ctx->IASetInputLayout(m_inputLayout.Get());

    ID3D11Buffer* rawVbs[2] = { m_vertexBuffers[0].Get(), m_vertexBuffers[1].Get() };
    m_ctx->IASetVertexBuffers(0, 2, rawVbs, m_vbStrides, m_vbOffsets);
    m_ctx->IASetIndexBuffer(m_indexBuffer.Get(), m_ibFormat, m_ibOffset);

    // 还原 Rasterizer
    m_ctx->RSSetState(m_rasterizerState.Get());
    m_ctx->RSSetViewports(m_numViewports, m_viewports);
    m_ctx->RSSetScissorRects(m_numScissorRects, m_scissorRects);

    // 还原 Output Merger
    ID3D11RenderTargetView* rawRtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    for (UINT i = 0; i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i)
    {
        rawRtvs[i] = m_rtvs[i].Get();
    }
    m_ctx->OMSetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rawRtvs, m_dsv.Get());
    m_ctx->OMSetBlendState(m_blendState.Get(), m_blendFactor, m_sampleMask);
    m_ctx->OMSetDepthStencilState(m_depthStencilState.Get(), m_stencilRef);
}

} // namespace lg::core
