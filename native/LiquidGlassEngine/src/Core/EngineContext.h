#pragma once

#include "LiquidGlassAPI.h"
#include "Animation/SpringSystem.h"
#include "Graphics/BackBufferCapture.h"
#include "Graphics/FontAtlasManager.h"
#include "Graphics/KawaseBlurPass.h"
#include "Graphics/SdfRenderer.h"
#include "Layout/HitTestRouter.h"
#include "Layout/YogaLayoutTree.h"

#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>
#include <vector>

namespace lg::core {

struct HitTestRegion
{
    uint32_t elementId;
    uint32_t interactiveFlags;
    float    centerX;
    float    centerY;
    float    halfWidth;
    float    halfHeight;
    LGVec4   cornerRadii;
};

class EngineContext final
{
public:
    EngineContext() = default;
    ~EngineContext() noexcept { Shutdown(); }

    EngineContext(const EngineContext&)            = delete;
    EngineContext& operator=(const EngineContext&) = delete;

    int32_t Initialize(const LGInitDesc& desc) noexcept;
    void    Shutdown() noexcept;
    void    OnBeforeResize() noexcept;

    int32_t SetFontFamily(const wchar_t* familyNameUtf16) noexcept;

    void    SetGlobalBlurRadius(float radiusMultiplier) noexcept;
    void    BeginFrame(const LGInputState& input) noexcept;
    void    SubmitSdfRect(const LGSdfRectPrimitive& prim) noexcept;
    void    SubmitGlassRect(const LGGlassRectPrimitive& prim) noexcept;
    int32_t EndFrame(LGFrameResult& outResult) noexcept;

    int32_t ExecuteCommandBuffer(
        const LGInputState& input,
        const uint8_t* commandBuffer,
        uint32_t commandBufferBytes,
        LGEventRecord* outEvents,
        uint32_t maxEvents,
        LGComputedNodeLayout* outLayouts,
        uint32_t maxLayouts,
        LGFrameResult& outResult) noexcept;

    bool        IsInitialized() const noexcept { return m_initialized; }
    const char* GetLastError() const noexcept { return m_lastError.c_str(); }
    void        SetLastError(std::string msg) noexcept { m_lastError = std::move(msg); }

private:
    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    bool               EnsureBackBufferRtv() noexcept;
    int32_t            RenderQueuedPrimitives(LGFrameResult& outResult) noexcept;
    void               RecordHitRegion(const LGSdfRectPrimitive& sdf) noexcept;
    static DXGI_FORMAT ResolveRtvFormat(DXGI_FORMAT textureFormat) noexcept;
    static float       EvalRoundedBoxSdf(float px, float py, float halfW, float halfH, const LGVec4& radii) noexcept;

    bool m_initialized = false;
    HWND m_hwnd        = nullptr;

    ComPtr<ID3D11Device>           m_device;
    ComPtr<ID3D11DeviceContext>    m_context;
    ComPtr<IDXGISwapChain>         m_swapChain;
    ComPtr<ID3D11Texture2D>        m_backBufferTex;
    ComPtr<ID3D11RenderTargetView> m_backBufferRtv;

    uint32_t m_backBufferWidth  = 0;
    uint32_t m_backBufferHeight = 0;

    lg::gfx::BackBufferCapture m_backBufferCapture;
    lg::gfx::KawaseBlurPass    m_kawaseBlur;
    lg::gfx::SdfRenderer       m_sdfRenderer;
    lg::gfx::FontAtlasManager  m_fontAtlas;
    lg::layout::YogaLayoutTree m_layoutTree;
    lg::layout::HitTestRouter  m_router;
    lg::anim::SpringSystem     m_springSystem;

    float        m_globalBlurRadius = 1.15f;
    LGInputState m_input{};
    double       m_elapsedSeconds   = 0.0;

    std::vector<HitTestRegion> m_hitRegions;

    uint32_t m_hoveredElementId   = 0;
    uint32_t m_activeElementId    = 0;
    uint32_t m_activeElementFlags = 0;
    float    m_lastMouseX         = 0.0f;
    float    m_lastMouseY         = 0.0f;

    std::string m_lastError;
};

} // namespace lg::core
