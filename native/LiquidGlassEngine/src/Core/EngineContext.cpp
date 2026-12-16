#include "Core/EngineContext.h"
#include "Core/D3D11StateGuard.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lg::core {

int32_t EngineContext::Initialize(const LGInitDesc& desc) noexcept
{
    if (desc.abiVersion != LG_ABI_VERSION)
    {
        char buf[128]{};
        std::snprintf(
            buf,
            sizeof(buf),
            "ABI version mismatch: expected 0x%08X, got 0x%08X.",
            LG_ABI_VERSION,
            desc.abiVersion);
        m_lastError = buf;
        return LG_ERR_ABI_MISMATCH;
    }

    if (!desc.d3d11Device)
    {
        m_lastError = "LGInitDesc.d3d11Device is null.";
        return LG_ERR_INVALID_ARG;
    }

    Shutdown();

    m_hwnd = static_cast<HWND>(desc.gameWindowHwnd);

    auto* rawUnknown = static_cast<IUnknown*>(desc.d3d11Device);
    HRESULT hr       = rawUnknown->QueryInterface(IID_PPV_ARGS(m_device.ReleaseAndGetAddressOf()));
    if (FAILED(hr) || !m_device)
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "QueryInterface(ID3D11Device) failed (0x%08X).", static_cast<unsigned>(hr));
        m_lastError = buf;
        Shutdown();
        return LG_ERR_DEVICE_QUERY;
    }

    m_device->GetImmediateContext(m_context.ReleaseAndGetAddressOf());
    if (!m_context)
    {
        m_lastError = "ID3D11Device::GetImmediateContext returned null.";
        Shutdown();
        return LG_ERR_DEVICE_QUERY;
    }

    if (desc.dxgiSwapChain)
    {
        auto* rawSwapChainUnknown = static_cast<IUnknown*>(desc.dxgiSwapChain);
        hr                        = rawSwapChainUnknown->QueryInterface(IID_PPV_ARGS(m_swapChain.ReleaseAndGetAddressOf()));
        if (FAILED(hr))
        {
            m_swapChain.Reset();
        }
    }

    std::string gfxError;
    if (!m_kawaseBlur.Initialize(m_device.Get(), gfxError))
    {
        m_lastError = std::move(gfxError);
        Shutdown();
        return LG_ERR_SHADER_COMPILE;
    }

    if (!m_sdfRenderer.Initialize(m_device.Get(), gfxError))
    {
        m_lastError = std::move(gfxError);
        Shutdown();
        return LG_ERR_SHADER_COMPILE;
    }

    if (!m_fontAtlas.Initialize(m_device.Get(), L"Microsoft YaHei UI", gfxError))
    {
        m_lastError = std::move(gfxError);
        Shutdown();
        return LG_ERR_RESOURCE_CREATION;
    }

    m_hitRegions.reserve(lg::gfx::SdfRenderer::kMaxInstances);

    if (m_swapChain)
    {
        if (!EnsureBackBufferRtv())
        {
            Shutdown();
            return LG_ERR_RESOURCE_CREATION;
        }
    }

    m_initialized = true;
    m_lastError.clear();
    return LG_OK;
}

void EngineContext::Shutdown() noexcept
{
    m_initialized = false;
    m_hitRegions.clear();
    m_router.Reset();
    m_springSystem.Reset();

    m_fontAtlas.Shutdown();
    m_sdfRenderer.Shutdown();
    m_kawaseBlur.Shutdown();
    m_backBufferCapture.ReleaseResources();

    m_backBufferRtv.Reset();
    m_backBufferTex.Reset();
    m_swapChain.Reset();
    m_context.Reset();
    m_device.Reset();

    m_backBufferWidth    = 0;
    m_backBufferHeight   = 0;
    m_hoveredElementId   = 0;
    m_activeElementId    = 0;
    m_activeElementFlags = 0;
}

void EngineContext::OnBeforeResize() noexcept
{
    m_backBufferRtv.Reset();
    m_backBufferTex.Reset();
    m_backBufferWidth  = 0;
    m_backBufferHeight = 0;
}

int32_t EngineContext::SetFontFamily(const wchar_t* familyNameUtf16) noexcept
{
    if (!m_initialized)
    {
        return LG_ERR_NOT_INITIALIZED;
    }
    return m_fontAtlas.SetFontFamily(familyNameUtf16) ? LG_OK : LG_ERR_INVALID_ARG;
}

void EngineContext::SetGlobalBlurRadius(float radiusMultiplier) noexcept
{
    m_globalBlurRadius = std::clamp(radiusMultiplier, 0.5f, 2.5f);
}

DXGI_FORMAT EngineContext::ResolveRtvFormat(DXGI_FORMAT textureFormat) noexcept
{
    switch (textureFormat)
    {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS:
        return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS:
        return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS:
        return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS:
        return DXGI_FORMAT_R16G16B16A16_FLOAT;
    default:
        return textureFormat;
    }
}

bool EngineContext::EnsureBackBufferRtv() noexcept
{
    if (m_backBufferRtv && m_backBufferTex)
    {
        return true;
    }

    if (!m_device || !m_swapChain)
    {
        return false;
    }

    m_backBufferRtv.Reset();
    m_backBufferTex.Reset();

    HRESULT hr = m_swapChain->GetBuffer(0, IID_PPV_ARGS(m_backBufferTex.ReleaseAndGetAddressOf()));
    if (FAILED(hr) || !m_backBufferTex)
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "IDXGISwapChain::GetBuffer(0) failed (0x%08X).", static_cast<unsigned>(hr));
        m_lastError = buf;
        return false;
    }

    D3D11_TEXTURE2D_DESC texDesc{};
    m_backBufferTex->GetDesc(&texDesc);

    D3D11_RENDER_TARGET_VIEW_DESC rtvDesc{};
    rtvDesc.Format        = ResolveRtvFormat(texDesc.Format);
    rtvDesc.ViewDimension = (texDesc.SampleDesc.Count > 1)
        ? D3D11_RTV_DIMENSION_TEXTURE2DMS
        : D3D11_RTV_DIMENSION_TEXTURE2D;

    hr = m_device->CreateRenderTargetView(
        m_backBufferTex.Get(),
        &rtvDesc,
        m_backBufferRtv.ReleaseAndGetAddressOf());
    if (FAILED(hr) || !m_backBufferRtv)
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "CreateRenderTargetView(BackBuffer) failed (0x%08X).", static_cast<unsigned>(hr));
        m_lastError = buf;
        m_backBufferTex.Reset();
        return false;
    }

    m_backBufferWidth  = texDesc.Width;
    m_backBufferHeight = texDesc.Height;
    return true;
}

float EngineContext::EvalRoundedBoxSdf(
    float px,
    float py,
    float halfW,
    float halfH,
    const LGVec4& radii) noexcept
{
    const float maxR = std::min(halfW, halfH);
    const float tl   = std::clamp(radii.x, 0.0f, maxR);
    const float tr   = std::clamp(radii.y, 0.0f, maxR);
    const float br   = std::clamp(radii.z, 0.0f, maxR);
    const float bl   = std::clamp(radii.w, 0.0f, maxR);

    const float rTop = (px > 0.0f) ? tr : tl;
    const float rBot = (px > 0.0f) ? br : bl;
    const float r    = (py < 0.0f) ? rTop : rBot;

    const float qx = std::abs(px) - halfW + r;
    const float qy = std::abs(py) - halfH + r;

    const float outsideX    = std::max(qx, 0.0f);
    const float outsideY    = std::max(qy, 0.0f);
    const float outsideDist = std::sqrt(outsideX * outsideX + outsideY * outsideY);
    const float insideDist  = std::min(std::max(qx, qy), 0.0f);

    return insideDist + outsideDist - r;
}

void EngineContext::BeginFrame(const LGInputState& input) noexcept
{
    if (!m_initialized)
    {
        return;
    }

    m_input = input;
    if (input.deltaTime > 0.0f && input.deltaTime < 1.0f)
    {
        m_elapsedSeconds += static_cast<double>(input.deltaTime);
    }

    m_hitRegions.clear();
    m_sdfRenderer.BeginBatch();
    m_fontAtlas.BeginBatch();
}

void EngineContext::RecordHitRegion(const LGSdfRectPrimitive& sdf) noexcept
{
    if (sdf.elementId != 0 &&
        sdf.interactiveFlags != LG_INTERACTIVE_NONE &&
        m_hitRegions.size() < lg::gfx::SdfRenderer::kMaxInstances)
    {
        HitTestRegion region{};
        region.elementId        = sdf.elementId;
        region.interactiveFlags = sdf.interactiveFlags;
        region.halfWidth        = sdf.width * 0.5f;
        region.halfHeight       = sdf.height * 0.5f;
        region.centerX          = sdf.x + region.halfWidth;
        region.centerY          = sdf.y + region.halfHeight;
        region.cornerRadii      = sdf.cornerRadii;
        m_hitRegions.push_back(region);
    }
}

void EngineContext::SubmitSdfRect(const LGSdfRectPrimitive& prim) noexcept
{
    if (!m_initialized || prim.width <= 0.0f || prim.height <= 0.0f)
    {
        return;
    }

    m_sdfRenderer.PushSdfPrimitive(prim);
    RecordHitRegion(prim);
}

void EngineContext::SubmitGlassRect(const LGGlassRectPrimitive& prim) noexcept
{
    if (!m_initialized || prim.sdf.width <= 0.0f || prim.sdf.height <= 0.0f)
    {
        return;
    }

    m_sdfRenderer.PushGlassPrimitive(prim);
    RecordHitRegion(prim.sdf);
}

int32_t EngineContext::EndFrame(LGFrameResult& outResult) noexcept
{
    outResult = LGFrameResult{};

    if (!m_initialized || !m_context)
    {
        return LG_ERR_NOT_INITIALIZED;
    }

    uint32_t topHitId    = 0;
    uint32_t topHitFlags = 0;

    if (m_input.externalMouseCaptured == 0)
    {
        for (auto it = m_hitRegions.rbegin(); it != m_hitRegions.rend(); ++it)
        {
            const float localX = m_input.mouseX - it->centerX;
            const float localY = m_input.mouseY - it->centerY;
            const float sdf    = EvalRoundedBoxSdf(localX, localY, it->halfWidth, it->halfHeight, it->cornerRadii);
            if (sdf <= 0.0f)
            {
                topHitId    = it->elementId;
                topHitFlags = it->interactiveFlags;
                break;
            }
        }
    }

    m_hoveredElementId = topHitId;
    uint32_t clickedId = 0;
    float dragDx       = 0.0f;
    float dragDy       = 0.0f;

    if (m_input.mouseClicked[0] != 0 && topHitId != 0)
    {
        m_activeElementId    = topHitId;
        m_activeElementFlags = topHitFlags;
        m_lastMouseX         = m_input.mouseX;
        m_lastMouseY         = m_input.mouseY;
    }

    if (m_activeElementId != 0)
    {
        if (m_input.mouseDown[0] != 0)
        {
            if ((m_activeElementFlags & LG_INTERACTIVE_DRAGGABLE) != 0)
            {
                dragDx = m_input.mouseX - m_lastMouseX;
                dragDy = m_input.mouseY - m_lastMouseY;
            }
            m_lastMouseX = m_input.mouseX;
            m_lastMouseY = m_input.mouseY;
        }

        if (m_input.mouseReleased[0] != 0 || m_input.mouseDown[0] == 0)
        {
            if (m_input.mouseReleased[0] != 0 &&
                m_activeElementId == m_hoveredElementId &&
                (m_activeElementFlags & LG_INTERACTIVE_CLICKABLE) != 0)
            {
                clickedId = m_activeElementId;
            }
            m_activeElementId    = 0;
            m_activeElementFlags = 0;
        }
    }

    const bool shouldBlockMouse    = (m_hoveredElementId != 0) || (m_activeElementId != 0);
    outResult.wantsCaptureMouse    = shouldBlockMouse ? 1u : 0u;
    outResult.wantsCaptureKeyboard = 0u;
    outResult.hoveredElementId     = m_hoveredElementId;
    outResult.activeElementId      = m_activeElementId;
    outResult.clickedElementId     = clickedId;
    outResult.dragDeltaX           = dragDx;
    outResult.dragDeltaY           = dragDy;

    return RenderQueuedPrimitives(outResult);
}

int32_t EngineContext::ExecuteCommandBuffer(
    const LGInputState& input,
    const uint8_t* commandBuffer,
    uint32_t commandBufferBytes,
    LGEventRecord* outEvents,
    uint32_t maxEvents,
    LGComputedNodeLayout* outLayouts,
    uint32_t maxLayouts,
    LGFrameResult& outResult) noexcept
{
    outResult = LGFrameResult{};

    if (!m_initialized || !m_context)
    {
        return LG_ERR_NOT_INITIALIZED;
    }

    BeginFrame(input);
    m_springSystem.BeginFrame(input.deltaTime);

    // 1. 解析扁平指令流 (含全局模糊、物理弹簧参数、Flexbox 节点与 DirectWrite 原生 UTF-8 文本)
    lg::layout::TreeBuildOptions buildOpts{};
    std::string err;
    if (!m_layoutTree.Build(commandBuffer, commandBufferBytes, buildOpts, err))
    {
        m_lastError = std::move(err);
        m_router.Reset();
        return LG_ERR_MALFORMED_CMD_BUF;
    }
    if (buildOpts.globalBlur > 0.0f)
    {
        SetGlobalBlurRadius(buildOpts.globalBlur);
    }
    if (buildOpts.hasSpringConfig)
    {
        m_springSystem.SetConfig(buildOpts.springConfig);
    }

    // 2. 求解根窗口 Q 弹拖拽弹簧位置 (欠阻尼弹性跟随 + 急停果冻回弹！)
    auto& roots = m_layoutTree.MutableRoots();
    for (auto& root : roots)
    {
        m_springSystem.EvaluateRoot(
            root.rootId,
            root.enableSpringDrag,
            root.originX,
            root.originY,
            root.springX,
            root.springY,
            root.velX,
            root.velY);
    }

    // 3. 执行 Meta Yoga Flexbox 排版（DirectWrite 自动为所有中英文文本节点做 CPU 字形度量与折行）
    const float vpW = input.displayWidth > 1.0f ? input.displayWidth : static_cast<float>(m_backBufferWidth);
    const float vpH = input.displayHeight > 1.0f ? input.displayHeight : static_cast<float>(m_backBufferHeight);
    m_layoutTree.Compute(vpW, vpH, &m_fontAtlas);

    auto& nodes = m_layoutTree.MutableNodes();

    // 4. 基于精确 SDF 与容器裁剪框进行命中检测及 DOM 父链事件冒泡
    lg::layout::RouterFrameOutput routed{};
    m_router.Process(nodes, input, outEvents, maxEvents, routed);
    const auto& states = m_router.StateFlags();

    // 5. 先序遍历求解每节点物理弹簧（悬停/按压 Q 弹缩放、局部布局重排过渡、渐显透明度）并合成至 GPU 批次
    uint32_t layoutWritten = 0;
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        auto& n                  = nodes[i];
        const auto& root         = roots[n.rootIndex];
        const uint32_t nodeState = states[i];

        float spLocalX = n.localLeft;
        float spLocalY = n.localTop;
        float spW      = n.yogaW;
        float spH      = n.yogaH;
        float spScale  = 1.0f;
        float spAlpha  = 1.0f;
        float spHover  = 0.0f;

        m_springSystem.EvaluateNode(
            n.nodeId,
            n.animFlags,
            nodeState,
            n.localLeft,
            n.localTop,
            n.yogaW,
            n.yogaH,
            spLocalX,
            spLocalY,
            spW,
            spH,
            spScale,
            spAlpha,
            spHover);

        // 根窗口高速拖拽运动时的微果冻拉伸张力 (面积守恒微形变 ±2.2%，静止时精确还原为 1.0)
        const bool rootMoving = (std::abs(root.velX) > 0.35f) || (std::abs(root.velY) > 0.35f);
        const float rootBaseX = rootMoving ? root.springX : std::round(root.springX);
        const float rootBaseY = rootMoving ? root.springY : std::round(root.springY);

        if (n.parentIndex < 0)
        {
            float stretchX = 1.0f;
            float stretchY = 1.0f;
            if (root.enableSpringDrag && rootMoving)
            {
                const float diff = std::clamp((std::abs(root.velX) - std::abs(root.velY)) * 0.000022f, -0.022f, 0.022f);
                stretchX         = 1.0f + diff;
                stretchY         = 1.0f / stretchX;
            }

            const float baseW = spW * stretchX * spScale;
            const float baseH = spH * stretchY * spScale;
            const float cx    = rootBaseX + spLocalX + spW * 0.5f;
            const float cy    = rootBaseY + spLocalY + spH * 0.5f;

            n.width        = baseW;
            n.height       = baseH;
            n.absX         = cx - baseW * 0.5f;
            n.absY         = cy - baseH * 0.5f;
            n.accumScale   = spScale;
            n.accumOpacity = spAlpha;
            n.clip         = lg::layout::ClipRect{ -1e6f, -1e6f, 1e6f, 1e6f };
        }
        else
        {
            const auto& parent = nodes[static_cast<size_t>(n.parentIndex)];
            const float pScale = parent.accumScale;

            // 父容器（如 SpringButton）发生按压/悬停缩放时，内部子元素与中文标题同步以父中心联动缩放！
            const float unscaledX = parent.absX + spLocalX * pScale;
            const float unscaledY = parent.absY + spLocalY * pScale;
            const float scaledW   = spW * pScale * spScale;
            const float scaledH   = spH * pScale * spScale;
            const float cx        = unscaledX + (spW * pScale) * 0.5f;
            const float cy        = unscaledY + (spH * pScale) * 0.5f;

            n.width        = scaledW;
            n.height       = scaledH;
            n.absX         = cx - scaledW * 0.5f;
            n.absY         = cy - scaledH * 0.5f;
            n.accumScale   = pScale * spScale;
            n.accumOpacity = parent.accumOpacity * spAlpha;

            n.clip = parent.clip;
            if (parent.interactiveFlags & LG_INTERACTIVE_CLIP_CHILDREN)
            {
                n.clip.minX = std::max(n.clip.minX, parent.absX);
                n.clip.minY = std::max(n.clip.minY, parent.absY);
                n.clip.maxX = std::min(n.clip.maxX, parent.absX + parent.width);
                n.clip.maxY = std::min(n.clip.maxY, parent.absY + parent.height);
            }
        }

        if (outLayouts && layoutWritten < maxLayouts && n.nodeId != 0)
        {
            LGComputedNodeLayout& l = outLayouts[layoutWritten++];
            l.nodeId                = n.nodeId;
            l.stateFlags            = nodeState;
            l.x                     = n.absX;
            l.y                     = n.absY;
            l.width                 = n.width;
            l.height                = n.height;
        }

        // 6A. 入队液态玻璃 / SDF 图元
        if (!n.isTextNode && n.visual.drawSurface != 0 && n.width > 0.0f && n.height > 0.0f && n.accumOpacity > 0.002f)
        {
            LGGlassRectPrimitive prim{};
            prim.sdf.elementId       = n.nodeId;
            prim.sdf.x               = n.absX;
            prim.sdf.y               = n.absY;
            prim.sdf.width           = n.width;
            prim.sdf.height          = n.height;
            prim.sdf.borderThickness = n.visual.borderThickness + spHover * 0.35f;
            prim.sdf.shadowSoftness  = n.visual.shadowSoftness;
            prim.sdf.shadowOffsetX   = n.visual.shadowOffsetX;
            prim.sdf.shadowOffsetY   = n.visual.shadowOffsetY;
            prim.sdf.cornerRadii     = LGVec4{
                n.visual.cornerRadii.x * n.accumScale,
                n.visual.cornerRadii.y * n.accumScale,
                n.visual.cornerRadii.z * n.accumScale,
                n.visual.cornerRadii.w * n.accumScale
            };

            prim.sdf.fillColorTop    = n.visual.fillColorTop;
            prim.sdf.fillColorBottom = n.visual.fillColorBottom;
            prim.sdf.borderColor     = n.visual.borderColor;
            prim.sdf.shadowColor     = n.visual.shadowColor;
            prim.optics              = n.visual.optics;

            prim.sdf.fillColorTop.a    *= n.accumOpacity;
            prim.sdf.fillColorBottom.a *= n.accumOpacity;
            prim.sdf.borderColor.a     = std::clamp(prim.sdf.borderColor.a + spHover * 0.18f, 0.0f, 1.0f) * n.accumOpacity;
            prim.sdf.shadowColor.a     *= n.accumOpacity;
            prim.optics.glassOpacity   *= n.accumOpacity;

            m_sdfRenderer.PushGlassPrimitive(
                prim,
                n.clip.minX,
                n.clip.minY,
                n.clip.maxX,
                n.clip.maxY);
        }

        // 6B. 入队 DirectWrite 原生中文图集字形
        if (n.isTextNode && !n.utf8Text.empty() && n.accumOpacity > 0.002f)
        {
            m_fontAtlas.EnqueueText(
                m_context.Get(),
                n.utf8Text,
                n.absX,
                n.absY,
                n.width,
                n.height,
                n.fontSizePx * n.accumScale,
                n.fontWeight != 0,
                n.textAlign,
                n.wrapText,
                n.textColor,
                n.accumOpacity,
                n.clip.minX,
                n.clip.minY,
                n.clip.maxX,
                n.clip.maxY);
        }
    }

    m_springSystem.EndFrameCleanup();

    outResult.wantsCaptureMouse   = routed.wantsCaptureMouse ? 1u : 0u;
    outResult.hoveredElementId    = routed.hoveredId;
    outResult.activeElementId     = routed.activeId;
    outResult.clickedElementId    = routed.clickedId;
    outResult.dragDeltaX          = routed.dragDeltaX;
    outResult.dragDeltaY          = routed.dragDeltaY;
    outResult.layoutNodeCount     = static_cast<uint32_t>(nodes.size());
    outResult.eventCount          = routed.eventCount;
    outResult.computedLayoutCount = layoutWritten;
    outResult.glyphCount          = m_fontAtlas.GetQueuedGlyphCount();
    outResult.activeSpringCount   = m_springSystem.GetActiveSpringCount();

    return RenderQueuedPrimitives(outResult);
}

int32_t EngineContext::RenderQueuedPrimitives(LGFrameResult& outResult) noexcept
{
    outResult.primitiveCount = m_sdfRenderer.GetQueuedCount();
    const uint32_t glyphs    = m_fontAtlas.GetQueuedGlyphCount();

    if (outResult.primitiveCount == 0 && glyphs == 0)
    {
        return LG_OK;
    }

    D3D11StateGuard stateGuard(m_context.Get());

    ID3D11RenderTargetView* targetRtv   = nullptr;
    ID3D11Texture2D*        sourceTex2D = nullptr;

    if (m_swapChain)
    {
        if (!EnsureBackBufferRtv())
        {
            return LG_ERR_RESOURCE_CREATION;
        }
        targetRtv   = m_backBufferRtv.Get();
        sourceTex2D = m_backBufferTex.Get();
    }

    ComPtr<ID3D11RenderTargetView> fallbackRtv;
    ComPtr<ID3D11Texture2D>        fallbackTex;
    if (!targetRtv)
    {
        m_context->OMGetRenderTargets(1, fallbackRtv.ReleaseAndGetAddressOf(), nullptr);
        targetRtv = fallbackRtv.Get();
        if (targetRtv)
        {
            ComPtr<ID3D11Resource> res;
            targetRtv->GetResource(res.ReleaseAndGetAddressOf());
            if (res)
            {
                res.As(&fallbackTex);
                sourceTex2D = fallbackTex.Get();
            }
        }
    }

    if (!targetRtv)
    {
        m_lastError = "No valid ID3D11RenderTargetView available for frame rendering.";
        return LG_ERR_RESOURCE_CREATION;
    }

    lg::gfx::SceneBackdropViews backdropViews{};
    if (m_sdfRenderer.HasGlassPrimitives() && sourceTex2D)
    {
        std::string blurErr;
        if (m_backBufferCapture.Capture(m_device.Get(), m_context.Get(), sourceTex2D, blurErr))
        {
            const uint32_t blurPasses = m_kawaseBlur.Execute(
                m_device.Get(),
                m_context.Get(),
                m_backBufferCapture.GetCapturedSrv(),
                m_backBufferCapture.GetWidth(),
                m_backBufferCapture.GetHeight(),
                m_backBufferCapture.GetFormat(),
                m_globalBlurRadius,
                blurErr);

            if (blurPasses > 0)
            {
                outResult.blurPassCount     = blurPasses;
                backdropViews.sharpSceneSrv = m_backBufferCapture.GetCapturedSrv();
                backdropViews.mediumBlurSrv = m_kawaseBlur.GetMediumBlurSrv();
                backdropViews.deepBlurSrv   = m_kawaseBlur.GetDeepBlurSrv();
            }
            else if (!blurErr.empty())
            {
                m_lastError = std::move(blurErr);
            }
        }
        else if (!blurErr.empty())
        {
            m_lastError = std::move(blurErr);
        }
    }

    const float vpWidth = (m_input.displayWidth > 1.0f)
        ? m_input.displayWidth
        : static_cast<float>(m_backBufferWidth > 0 ? m_backBufferWidth : m_backBufferCapture.GetWidth());
    const float vpHeight = (m_input.displayHeight > 1.0f)
        ? m_input.displayHeight
        : static_cast<float>(m_backBufferHeight > 0 ? m_backBufferHeight : m_backBufferCapture.GetHeight());

    // Pass 1: 单次 DrawInstanced 合批绘制全部液态玻璃与 SDF 表面
    uint32_t totalDrawCalls = 0;
    if (outResult.primitiveCount > 0)
    {
        totalDrawCalls += m_sdfRenderer.Flush(
            m_context.Get(),
            targetRtv,
            backdropViews,
            vpWidth,
            vpHeight,
            static_cast<float>(m_elapsedSeconds));
    }

    // Pass 2: 单次 DrawInstanced 合批绘制全部 DirectWrite 中英文字形图集
    if (glyphs > 0)
    {
        totalDrawCalls += m_fontAtlas.Flush(
            m_context.Get(),
            targetRtv,
            vpWidth,
            vpHeight);
    }

    outResult.drawCallCount = totalDrawCalls;
    return LG_OK;
}

} // namespace lg::core
