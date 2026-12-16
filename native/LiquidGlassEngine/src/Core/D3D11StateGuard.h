#pragma once

#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>

namespace lg::core {

// 严格零泄漏 RAII 渲染状态守护器：
// 在共享游戏主渲染线程 ID3D11DeviceContext 上绘制自定义 UI 前完整快照管线状态，
// 析构时精确还原所有绑定槽位并通过 ComPtr 自动释放全部 Get* 增加的 COM 引用计数。
class D3D11StateGuard final
{
public:
    explicit D3D11StateGuard(ID3D11DeviceContext* context) noexcept;
    ~D3D11StateGuard() noexcept;

    D3D11StateGuard(const D3D11StateGuard&)            = delete;
    D3D11StateGuard& operator=(const D3D11StateGuard&) = delete;
    D3D11StateGuard(D3D11StateGuard&&)                 = delete;
    D3D11StateGuard& operator=(D3D11StateGuard&&)      = delete;

private:
    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    ID3D11DeviceContext* m_ctx = nullptr;

    // Output Merger
    ComPtr<ID3D11RenderTargetView> m_rtvs[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ComPtr<ID3D11DepthStencilView> m_dsv;
    ComPtr<ID3D11BlendState>       m_blendState;
    FLOAT                          m_blendFactor[4]{};
    UINT                           m_sampleMask = 0xFFFFFFFFu;
    ComPtr<ID3D11DepthStencilState> m_depthStencilState;
    UINT                           m_stencilRef = 0;

    // Rasterizer
    ComPtr<ID3D11RasterizerState> m_rasterizerState;
    UINT                          m_numViewports = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_VIEWPORT                m_viewports[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT                          m_numScissorRects = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_RECT                    m_scissorRects[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};

    // Input Assembler
    D3D11_PRIMITIVE_TOPOLOGY m_topology = D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    ComPtr<ID3D11InputLayout> m_inputLayout;
    ComPtr<ID3D11Buffer>      m_vertexBuffers[2]{};
    UINT                      m_vbStrides[2]{};
    UINT                      m_vbOffsets[2]{};
    ComPtr<ID3D11Buffer>      m_indexBuffer;
    DXGI_FORMAT               m_ibFormat = DXGI_FORMAT_UNKNOWN;
    UINT                      m_ibOffset = 0;

    // Shaders & Resources (VS / PS / GS / HS / DS)
    ComPtr<ID3D11VertexShader>   m_vs;
    ComPtr<ID3D11ClassInstance>  m_vsInstances[256]{};
    UINT                         m_vsInstancesCount = 256;
    ComPtr<ID3D11Buffer>         m_vsConstantBuffers[2]{};

    ComPtr<ID3D11PixelShader>    m_ps;
    ComPtr<ID3D11ClassInstance>  m_psInstances[256]{};
    UINT                         m_psInstancesCount = 256;
    ComPtr<ID3D11Buffer>         m_psConstantBuffers[2]{};
    ComPtr<ID3D11ShaderResourceView> m_psSrvs[4]{};
    ComPtr<ID3D11SamplerState>   m_psSamplers[2]{};

    ComPtr<ID3D11GeometryShader> m_gs;
    ComPtr<ID3D11ClassInstance>  m_gsInstances[256]{};
    UINT                         m_gsInstancesCount = 256;

    ComPtr<ID3D11HullShader>     m_hs;
    ComPtr<ID3D11ClassInstance>  m_hsInstances[256]{};
    UINT                         m_hsInstancesCount = 256;

    ComPtr<ID3D11DomainShader>   m_ds;
    ComPtr<ID3D11ClassInstance>  m_dsInstances[256]{};
    UINT                         m_dsInstancesCount = 256;
};

} // namespace lg::core
