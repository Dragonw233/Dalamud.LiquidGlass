#include "Graphics/FontAtlasManager.h"
#include "Graphics/ShaderCompiler.h"
#include "EmbeddedShaders.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace lg::gfx {

bool FontAtlasManager::DecodeNextUtf8(std::string_view text, size_t& cursor, uint32_t& outCodepoint) noexcept
{
    if (cursor >= text.size())
    {
        return false;
    }

    const uint8_t b0 = static_cast<uint8_t>(text[cursor]);
    if (b0 < 0x80u)
    {
        outCodepoint = b0;
        ++cursor;
        return true;
    }

    if ((b0 & 0xE0u) == 0xC0u && cursor + 1 < text.size())
    {
        const uint8_t b1 = static_cast<uint8_t>(text[cursor + 1]);
        if ((b1 & 0xC0u) == 0x80u)
        {
            outCodepoint = ((static_cast<uint32_t>(b0 & 0x1Fu) << 6) | static_cast<uint32_t>(b1 & 0x3Fu));
            cursor += 2;
            return true;
        }
    }
    else if ((b0 & 0xF0u) == 0xE0u && cursor + 2 < text.size())
    {
        const uint8_t b1 = static_cast<uint8_t>(text[cursor + 1]);
        const uint8_t b2 = static_cast<uint8_t>(text[cursor + 2]);
        if (((b1 & 0xC0u) == 0x80u) && ((b2 & 0xC0u) == 0x80u))
        {
            outCodepoint = ((static_cast<uint32_t>(b0 & 0x0Fu) << 12) |
                            (static_cast<uint32_t>(b1 & 0x3Fu) << 6) |
                            static_cast<uint32_t>(b2 & 0x3Fu));
            cursor += 3;
            return true;
        }
    }
    else if ((b0 & 0xF8u) == 0xF0u && cursor + 3 < text.size())
    {
        const uint8_t b1 = static_cast<uint8_t>(text[cursor + 1]);
        const uint8_t b2 = static_cast<uint8_t>(text[cursor + 2]);
        const uint8_t b3 = static_cast<uint8_t>(text[cursor + 3]);
        if (((b1 & 0xC0u) == 0x80u) && ((b2 & 0xC0u) == 0x80u) && ((b3 & 0xC0u) == 0x80u))
        {
            outCodepoint = ((static_cast<uint32_t>(b0 & 0x07u) << 18) |
                            (static_cast<uint32_t>(b1 & 0x3Fu) << 12) |
                            (static_cast<uint32_t>(b2 & 0x3Fu) << 6) |
                            static_cast<uint32_t>(b3 & 0x3Fu));
            cursor += 4;
            return true;
        }
    }

    // 非法字节安全跳过并替换为 Unicode Replacement Character
    outCodepoint = 0xFFFDu;
    ++cursor;
    return true;
}

bool FontAtlasManager::TryResolveFamilyFace(
    const wchar_t* familyName,
    DWRITE_FONT_WEIGHT weight,
    ResolvedFace& outFace) noexcept
{
    if (!m_fontCollection || !familyName || familyName[0] == L'\0')
    {
        return false;
    }

    UINT32 familyIndex = 0;
    BOOL exists        = FALSE;
    if (FAILED(m_fontCollection->FindFamilyName(familyName, &familyIndex, &exists)) || !exists)
    {
        return false;
    }

    ComPtr<IDWriteFontFamily> family;
    if (FAILED(m_fontCollection->GetFontFamily(familyIndex, family.ReleaseAndGetAddressOf())) || !family)
    {
        return false;
    }

    ComPtr<IDWriteFont> font;
    if (FAILED(family->GetFirstMatchingFont(weight, DWRITE_FONT_STRETCH_NORMAL, DWRITE_FONT_STYLE_NORMAL, font.ReleaseAndGetAddressOf())) || !font)
    {
        return false;
    }

    ComPtr<IDWriteFontFace> face;
    if (FAILED(font->CreateFontFace(face.ReleaseAndGetAddressOf())) || !face)
    {
        return false;
    }

    outFace.face = std::move(face);
    outFace.face->GetMetrics(&outFace.metrics);
    return true;
}

bool FontAtlasManager::LoadSystemFontChain(const wchar_t* preferredFamily) noexcept
{
    m_primaryRegular = ResolvedFace{};
    m_primaryBold    = ResolvedFace{};
    m_symbolFallback = ResolvedFace{};
    m_emojiFallback  = ResolvedFace{};

    const wchar_t* candidates[] = {
        preferredFamily,
        L"Microsoft YaHei UI",
        L"Microsoft YaHei",
        L"Source Han Sans SC",
        L"Noto Sans CJK SC",
        L"DengXian",
        L"SimHei",
        L"Segoe UI"
    };

    for (const wchar_t* name : candidates)
    {
        if (name && name[0] != L'\0' && TryResolveFamilyFace(name, DWRITE_FONT_WEIGHT_REGULAR, m_primaryRegular))
        {
            TryResolveFamilyFace(name, DWRITE_FONT_WEIGHT_SEMI_BOLD, m_primaryBold);
            break;
        }
    }

    if (!m_primaryRegular.face)
    {
        return false;
    }

    if (!m_primaryBold.face)
    {
        m_primaryBold = m_primaryRegular;
    }

    // 符号与 Emoji 多级回退字体（支持 ● ○ ↑ ✋ · 等几何符号无方块乱码）
    if (!TryResolveFamilyFace(L"Segoe UI Symbol", DWRITE_FONT_WEIGHT_REGULAR, m_symbolFallback))
    {
        TryResolveFamilyFace(L"Arial Unicode MS", DWRITE_FONT_WEIGHT_REGULAR, m_symbolFallback);
    }
    TryResolveFamilyFace(L"Segoe UI Emoji", DWRITE_FONT_WEIGHT_REGULAR, m_emojiFallback);

    m_glyphCache.clear();
    m_shelfX     = kGlyphPad;
    m_shelfY     = kGlyphPad;
    m_shelfRowH  = 0;
    m_needClear  = true;
    return true;
}

bool FontAtlasManager::SetFontFamily(const wchar_t* preferredFamily) noexcept
{
    if (!m_fontCollection)
    {
        return false;
    }
    return LoadSystemFontChain(preferredFamily);
}

bool FontAtlasManager::Initialize(ID3D11Device* device, const wchar_t* preferredFamily, std::string& outError) noexcept
{
    if (!device)
    {
        outError = "FontAtlasManager::Initialize received null ID3D11Device.";
        return false;
    }

    Shutdown();
    m_glyphCache.reserve(2048);
    m_instances.reserve(kMaxGlyphBatch);
    m_clearTypeScratch.reserve(128 * 128 * 3);
    m_paddedTileScratch.reserve(136 * 136);

    // 1. 初始化 DirectWrite 工厂与本地系统字体库
    HRESULT hr = DWriteCreateFactory(
        DWRITE_FACTORY_TYPE_SHARED,
        __uuidof(IDWriteFactory),
        reinterpret_cast<IUnknown**>(m_dwriteFactory.ReleaseAndGetAddressOf()));
    if (FAILED(hr) || !m_dwriteFactory)
    {
        char buf[128]{};
        std::snprintf(buf, sizeof(buf), "DWriteCreateFactory failed (0x%08X).", static_cast<unsigned>(hr));
        outError = buf;
        return false;
    }

    hr = m_dwriteFactory->GetSystemFontCollection(m_fontCollection.ReleaseAndGetAddressOf(), FALSE);
    if (FAILED(hr) || !m_fontCollection)
    {
        outError = "IDWriteFactory::GetSystemFontCollection failed.";
        Shutdown();
        return false;
    }

    if (!LoadSystemFontChain(preferredFamily))
    {
        outError = "Failed to load any usable CJK/UI system font via DirectWrite.";
        Shutdown();
        return false;
    }

    // 2. 一次性预分配常驻 2048x2048 R8_UNORM 字体纹理图集 (4 MB，运行期绝不二次创建纹理！)
    std::vector<uint8_t> initialZero(static_cast<size_t>(kAtlasSize) * kAtlasSize, 0u);
    D3D11_SUBRESOURCE_DATA initData{};
    initData.pSysMem     = initialZero.data();
    initData.SysMemPitch = kAtlasSize;

    D3D11_TEXTURE2D_DESC texDesc{};
    texDesc.Width            = kAtlasSize;
    texDesc.Height           = kAtlasSize;
    texDesc.MipLevels        = 1;
    texDesc.ArraySize        = 1;
    texDesc.Format           = DXGI_FORMAT_R8_UNORM;
    texDesc.SampleDesc.Count = 1;
    texDesc.Usage            = D3D11_USAGE_DEFAULT;
    texDesc.BindFlags        = D3D11_BIND_SHADER_RESOURCE;

    hr = device->CreateTexture2D(&texDesc, &initData, m_atlasTexture.ReleaseAndGetAddressOf());
    if (FAILED(hr) || !m_atlasTexture)
    {
        outError = "FontAtlasManager CreateTexture2D(2048x2048 R8_UNORM) failed.";
        Shutdown();
        return false;
    }
    m_needClear = false;

    hr = device->CreateShaderResourceView(m_atlasTexture.Get(), nullptr, m_atlasSrv.ReleaseAndGetAddressOf());
    if (FAILED(hr) || !m_atlasSrv)
    {
        outError = "FontAtlasManager CreateShaderResourceView failed.";
        Shutdown();
        return false;
    }

    // 3. 编译内嵌 TextAtlas.hlsl 并预分配 GPU 管线资源
    ComPtr<ID3DBlob> vsBlob;
    if (!ShaderCompiler::CompileFromMemory(
            lg::shaders::GetTextAtlasHlsl(),
            "TextAtlas.hlsl",
            "VSMain",
            "vs_5_0",
            vsBlob,
            outError))
    {
        Shutdown();
        return false;
    }

    ComPtr<ID3DBlob> psBlob;
    if (!ShaderCompiler::CompileFromMemory(
            lg::shaders::GetTextAtlasHlsl(),
            "TextAtlas.hlsl",
            "PSMain",
            "ps_5_0",
            psBlob,
            outError))
    {
        Shutdown();
        return false;
    }

    if (FAILED(device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, m_vs.ReleaseAndGetAddressOf())) ||
        FAILED(device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, m_ps.ReleaseAndGetAddressOf())))
    {
        outError = "FontAtlasManager CreateVertexShader/CreatePixelShader failed.";
        Shutdown();
        return false;
    }

    static constexpr D3D11_INPUT_ELEMENT_DESC kInputDesc[] = {
        { "GLYPH_RECT",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0,  0, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "GLYPH_UV",    0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 16, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "GLYPH_COLOR", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 32, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
        { "GLYPH_CLIP",  0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, 48, D3D11_INPUT_PER_INSTANCE_DATA, 1 },
    };

    if (FAILED(device->CreateInputLayout(
            kInputDesc,
            static_cast<UINT>(std::size(kInputDesc)),
            vsBlob->GetBufferPointer(),
            vsBlob->GetBufferSize(),
            m_inputLayout.ReleaseAndGetAddressOf())))
    {
        outError = "FontAtlasManager CreateInputLayout failed.";
        Shutdown();
        return false;
    }

    D3D11_BUFFER_DESC ibDesc{};
    ibDesc.ByteWidth      = static_cast<UINT>(sizeof(TextGpuInstance) * kMaxGlyphBatch);
    ibDesc.Usage          = D3D11_USAGE_DYNAMIC;
    ibDesc.BindFlags      = D3D11_BIND_VERTEX_BUFFER;
    ibDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device->CreateBuffer(&ibDesc, nullptr, m_instanceBuffer.ReleaseAndGetAddressOf())))
    {
        outError = "FontAtlasManager CreateBuffer(InstanceBuffer) failed.";
        Shutdown();
        return false;
    }

    D3D11_BUFFER_DESC cbDesc{};
    cbDesc.ByteWidth      = sizeof(TextFrameConstants);
    cbDesc.Usage          = D3D11_USAGE_DYNAMIC;
    cbDesc.BindFlags      = D3D11_BIND_CONSTANT_BUFFER;
    cbDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(device->CreateBuffer(&cbDesc, nullptr, m_constantBuffer.ReleaseAndGetAddressOf())))
    {
        outError = "FontAtlasManager CreateBuffer(CB) failed.";
        Shutdown();
        return false;
    }

    D3D11_SAMPLER_DESC sampDesc{};
    sampDesc.Filter         = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sampDesc.AddressU       = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressV       = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.AddressW       = D3D11_TEXTURE_ADDRESS_CLAMP;
    sampDesc.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sampDesc.MaxLOD         = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&sampDesc, m_linearSampler.ReleaseAndGetAddressOf())))
    {
        outError = "FontAtlasManager CreateSamplerState failed.";
        Shutdown();
        return false;
    }

    D3D11_BLEND_DESC blendDesc{};
    auto& rt                 = blendDesc.RenderTarget[0];
    rt.BlendEnable           = TRUE;
    rt.SrcBlend              = D3D11_BLEND_ONE;
    rt.DestBlend             = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOp               = D3D11_BLEND_OP_ADD;
    rt.SrcBlendAlpha         = D3D11_BLEND_ONE;
    rt.DestBlendAlpha        = D3D11_BLEND_INV_SRC_ALPHA;
    rt.BlendOpAlpha          = D3D11_BLEND_OP_ADD;
    rt.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(device->CreateBlendState(&blendDesc, m_premulBlendState.ReleaseAndGetAddressOf())))
    {
        outError = "FontAtlasManager CreateBlendState failed.";
        Shutdown();
        return false;
    }

    D3D11_RASTERIZER_DESC rsDesc{};
    rsDesc.FillMode        = D3D11_FILL_SOLID;
    rsDesc.CullMode        = D3D11_CULL_NONE;
    rsDesc.DepthClipEnable = TRUE;
    if (FAILED(device->CreateRasterizerState(&rsDesc, m_rasterizerState.ReleaseAndGetAddressOf())))
    {
        outError = "FontAtlasManager CreateRasterizerState failed.";
        Shutdown();
        return false;
    }

    D3D11_DEPTH_STENCIL_DESC dsDesc{};
    dsDesc.DepthEnable   = FALSE;
    dsDesc.StencilEnable = FALSE;
    if (FAILED(device->CreateDepthStencilState(&dsDesc, m_depthDisabledState.ReleaseAndGetAddressOf())))
    {
        outError = "FontAtlasManager CreateDepthStencilState failed.";
        Shutdown();
        return false;
    }

    return true;
}

void FontAtlasManager::Shutdown() noexcept
{
    m_instances.clear();
    m_glyphCache.clear();

    m_depthDisabledState.Reset();
    m_rasterizerState.Reset();
    m_premulBlendState.Reset();
    m_linearSampler.Reset();
    m_constantBuffer.Reset();
    m_instanceBuffer.Reset();
    m_inputLayout.Reset();
    m_ps.Reset();
    m_vs.Reset();
    m_atlasSrv.Reset();
    m_atlasTexture.Reset();

    m_emojiFallback  = ResolvedFace{};
    m_symbolFallback = ResolvedFace{};
    m_primaryBold    = ResolvedFace{};
    m_primaryRegular = ResolvedFace{};
    m_fontCollection.Reset();
    m_dwriteFactory.Reset();
}

void FontAtlasManager::SelectFaceAndGlyph(
    uint32_t codepoint,
    bool bold,
    const ResolvedFace*& outFace,
    uint16_t& outGlyphIndex) const noexcept
{
    const ResolvedFace& primary = bold ? m_primaryBold : m_primaryRegular;
    outFace       = &primary;
    outGlyphIndex = 0;

    if (!primary.face)
    {
        return;
    }

    UINT16 idx = 0;
    if (SUCCEEDED(primary.face->GetGlyphIndices(&codepoint, 1, &idx)) && idx != 0)
    {
        outGlyphIndex = idx;
        return;
    }

    if (m_symbolFallback.face &&
        SUCCEEDED(m_symbolFallback.face->GetGlyphIndices(&codepoint, 1, &idx)) &&
        idx != 0)
    {
        outFace       = &m_symbolFallback;
        outGlyphIndex = idx;
        return;
    }

    if (m_emojiFallback.face &&
        SUCCEEDED(m_emojiFallback.face->GetGlyphIndices(&codepoint, 1, &idx)) &&
        idx != 0)
    {
        outFace       = &m_emojiFallback;
        outGlyphIndex = idx;
        return;
    }
}

float FontAtlasManager::MeasureCodepointAdvance(uint32_t codepoint, float fontSizePx, bool bold) const noexcept
{
    if (codepoint == '\r' || codepoint == '\n')
    {
        return 0.0f;
    }
    if (codepoint == '\t')
    {
        return MeasureCodepointAdvance(' ', fontSizePx, bold) * 4.0f;
    }

    const ResolvedFace* face = nullptr;
    uint16_t glyphIndex      = 0;
    SelectFaceAndGlyph(codepoint, bold, face, glyphIndex);
    if (!face || !face->face || face->metrics.designUnitsPerEm == 0)
    {
        return fontSizePx * 0.5f;
    }

    DWRITE_GLYPH_METRICS gm{};
    if (FAILED(face->face->GetDesignGlyphMetrics(&glyphIndex, 1, &gm, FALSE)))
    {
        return fontSizePx * 0.5f;
    }

    const float scale = fontSizePx / static_cast<float>(face->metrics.designUnitsPerEm);
    return static_cast<float>(gm.advanceWidth) * scale;
}

void FontAtlasManager::GetVerticalMetrics(float fontSizePx, bool bold, float& outAscent, float& outLineHeight) const noexcept
{
    const ResolvedFace& primary = bold ? m_primaryBold : m_primaryRegular;
    if (!primary.face || primary.metrics.designUnitsPerEm == 0)
    {
        outAscent     = fontSizePx * 0.82f;
        outLineHeight = std::ceil(fontSizePx * 1.28f);
        return;
    }

    const float scale = fontSizePx / static_cast<float>(primary.metrics.designUnitsPerEm);
    outAscent         = std::round(static_cast<float>(primary.metrics.ascent) * scale);
    const float rawLh = static_cast<float>(primary.metrics.ascent + primary.metrics.descent + primary.metrics.lineGap) * scale;
    outLineHeight     = std::ceil(std::max(rawLh, fontSizePx * 1.22f));
}

void FontAtlasManager::MeasureUtf8(
    std::string_view utf8Text,
    float fontSizePx,
    bool bold,
    float maxWidthConstraint,
    float& outWidth,
    float& outHeight) noexcept
{
    const float sizePx = std::clamp(std::round(fontSizePx), 10.0f, 64.0f);
    float ascent = 0.0f, lineHeight = 0.0f;
    GetVerticalMetrics(sizePx, bold, ascent, lineHeight);

    if (utf8Text.empty())
    {
        outWidth  = 0.0f;
        outHeight = lineHeight;
        return;
    }

    const bool canWrap = std::isfinite(maxWidthConstraint) && maxWidthConstraint > 4.0f;
    float maxLineW     = 0.0f;
    float curLineW     = 0.0f;
    uint32_t lineCount = 1;

    size_t cursor = 0;
    uint32_t cp   = 0;
    while (DecodeNextUtf8(utf8Text, cursor, cp))
    {
        if (cp == '\r')
        {
            continue;
        }
        if (cp == '\n')
        {
            maxLineW = std::max(maxLineW, curLineW);
            curLineW = 0.0f;
            ++lineCount;
            continue;
        }

        const float adv = MeasureCodepointAdvance(cp, sizePx, bold);
        if (canWrap && curLineW > 0.0f && (curLineW + adv) > maxWidthConstraint)
        {
            maxLineW = std::max(maxLineW, curLineW);
            curLineW = adv;
            ++lineCount;
        }
        else
        {
            curLineW += adv;
        }
    }

    maxLineW  = std::max(maxLineW, curLineW);
    outWidth  = std::ceil(maxLineW);
    outHeight = std::ceil(static_cast<float>(lineCount) * lineHeight);
}

const GlyphEntry& FontAtlasManager::GetOrRasterizeGlyph(
    ID3D11DeviceContext* context,
    uint32_t codepoint,
    uint16_t quantizedSizePx,
    bool bold) noexcept
{
    const uint64_t key = (static_cast<uint64_t>(codepoint) << 16) |
                         (static_cast<uint64_t>(quantizedSizePx) << 1) |
                         (bold ? 1ull : 0ull);

    if (auto it = m_glyphCache.find(key); it != m_glyphCache.end())
    {
        return it->second;
    }

    // 若刚热切换了新字体，一次性清零已有预分配图集内容 (UpdateSubresource，零新纹理创建)
    if (m_needClear && context && m_atlasTexture)
    {
        std::vector<uint8_t> zeros(static_cast<size_t>(kAtlasSize) * kAtlasSize, 0u);
        context->UpdateSubresource(m_atlasTexture.Get(), 0, nullptr, zeros.data(), kAtlasSize, 0);
        m_needClear = false;
    }

    GlyphEntry entry{};
    const float fontSize = static_cast<float>(quantizedSizePx);
    entry.advanceX       = MeasureCodepointAdvance(codepoint, fontSize, bold);

    if (codepoint == ' ' || codepoint == '\t' || codepoint < 0x20u || !context || !m_dwriteFactory || !m_atlasTexture)
    {
        auto [insIt, _] = m_glyphCache.emplace(key, entry);
        return insIt->second;
    }

    const ResolvedFace* resolved = nullptr;
    uint16_t glyphIndex          = 0;
    SelectFaceAndGlyph(codepoint, bold, resolved, glyphIndex);
    if (!resolved || !resolved->face || glyphIndex == 0)
    {
        auto [insIt, _] = m_glyphCache.emplace(key, entry);
        return insIt->second;
    }

    FLOAT zeroAdvance             = 0.0f;
    DWRITE_GLYPH_OFFSET zeroOff{};
    DWRITE_GLYPH_RUN run{};
    run.fontFace      = resolved->face.Get();
    run.fontEmSize    = fontSize;
    run.glyphCount    = 1;
    run.glyphIndices  = &glyphIndex;
    run.glyphAdvances = &zeroAdvance;
    run.glyphOffsets  = &zeroOff;

    ComPtr<IDWriteGlyphRunAnalysis> analysis;
    HRESULT hr = m_dwriteFactory->CreateGlyphRunAnalysis(
        &run,
        1.0f,
        nullptr,
        DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC,
        DWRITE_MEASURING_MODE_NATURAL,
        0.0f,
        0.0f,
        analysis.ReleaseAndGetAddressOf());

    if (FAILED(hr) || !analysis)
    {
        auto [insIt, _] = m_glyphCache.emplace(key, entry);
        return insIt->second;
    }

    RECT bounds{};
    if (FAILED(analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_CLEARTYPE_3x1, &bounds)) ||
        bounds.right <= bounds.left || bounds.bottom <= bounds.top)
    {
        auto [insIt, _] = m_glyphCache.emplace(key, entry);
        return insIt->second;
    }

    const uint32_t glyphW = static_cast<uint32_t>(bounds.right - bounds.left);
    const uint32_t glyphH = static_cast<uint32_t>(bounds.bottom - bounds.top);
    if (glyphW > 256 || glyphH > 256)
    {
        auto [insIt, _] = m_glyphCache.emplace(key, entry);
        return insIt->second;
    }

    const uint32_t tileW = glyphW + kGlyphPad * 2;
    const uint32_t tileH = glyphH + kGlyphPad * 2;

    // Shelf 换行与满图集循环复位保护
    if (m_shelfX + tileW + 1 >= kAtlasSize)
    {
        m_shelfX    = kGlyphPad;
        m_shelfY   += m_shelfRowH + 1;
        m_shelfRowH = 0;
    }
    if (m_shelfY + tileH + 1 >= kAtlasSize)
    {
        m_glyphCache.clear();
        m_shelfX    = kGlyphPad;
        m_shelfY    = kGlyphPad;
        m_shelfRowH = 0;
    }

    const size_t ctBytes = static_cast<size_t>(glyphW) * 3u * glyphH;
    m_clearTypeScratch.assign(ctBytes, 0u);
    if (FAILED(analysis->CreateAlphaTexture(
            DWRITE_TEXTURE_CLEARTYPE_3x1,
            &bounds,
            m_clearTypeScratch.data(),
            static_cast<UINT32>(ctBytes))))
    {
        auto [insIt, _] = m_glyphCache.emplace(key, entry);
        return insIt->second;
    }

    // 将 3x1 子像素超采样覆盖率合成为带光学对比度校正的单通道 Alpha，并包裹 2px 零值安全边
    m_paddedTileScratch.assign(static_cast<size_t>(tileW) * tileH, 0u);
    for (uint32_t row = 0; row < glyphH; ++row)
    {
        const uint8_t* srcRow = m_clearTypeScratch.data() + static_cast<size_t>(row) * glyphW * 3u;
        uint8_t* dstRow       = m_paddedTileScratch.data() + static_cast<size_t>(row + kGlyphPad) * tileW + kGlyphPad;
        for (uint32_t col = 0; col < glyphW; ++col)
        {
            const uint32_t sum = static_cast<uint32_t>(srcRow[col * 3u + 0]) +
                                 static_cast<uint32_t>(srcRow[col * 3u + 1]) +
                                 static_cast<uint32_t>(srcRow[col * 3u + 2]);
            if (sum > 0)
            {
                const float norm     = static_cast<float>(sum) / (255.0f * 3.0f);
                const float enhanced = std::pow(norm, 0.78f);
                dstRow[col]          = static_cast<uint8_t>(std::clamp(enhanced * 255.0f + 0.5f, 0.0f, 255.0f));
            }
        }
    }

    D3D11_BOX destBox{};
    destBox.left   = m_shelfX;
    destBox.top    = m_shelfY;
    destBox.front  = 0;
    destBox.right  = m_shelfX + tileW;
    destBox.bottom = m_shelfY + tileH;
    destBox.back   = 1;

    context->UpdateSubresource(
        m_atlasTexture.Get(),
        0,
        &destBox,
        m_paddedTileScratch.data(),
        tileW,
        0);

    const float invAtlas = 1.0f / static_cast<float>(kAtlasSize);
    entry.uvMinX         = static_cast<float>(destBox.left) * invAtlas;
    entry.uvMinY         = static_cast<float>(destBox.top) * invAtlas;
    entry.uvMaxX         = static_cast<float>(destBox.right) * invAtlas;
    entry.uvMaxY         = static_cast<float>(destBox.bottom) * invAtlas;
    entry.offsetX        = static_cast<float>(bounds.left) - static_cast<float>(kGlyphPad);
    entry.offsetY        = static_cast<float>(bounds.top) - static_cast<float>(kGlyphPad);
    entry.quadW          = static_cast<float>(tileW);
    entry.quadH          = static_cast<float>(tileH);
    entry.hasQuad        = true;

    m_shelfX   += tileW + 1;
    m_shelfRowH = std::max(m_shelfRowH, tileH);

    auto [insIt, _] = m_glyphCache.emplace(key, entry);
    return insIt->second;
}

void FontAtlasManager::BeginBatch() noexcept
{
    m_instances.clear();
}

void FontAtlasManager::EnqueueText(
    ID3D11DeviceContext* context,
    std::string_view utf8Text,
    float boxX,
    float boxY,
    float boxW,
    float boxH,
    float fontSizePx,
    bool bold,
    uint8_t textAlign,
    bool wrap,
    const LGColor& color,
    float opacityMultiplier,
    float clipMinX,
    float clipMinY,
    float clipMaxX,
    float clipMaxY) noexcept
{
    if (!context || utf8Text.empty() || color.a * opacityMultiplier <= 0.002f)
    {
        return;
    }

    const uint16_t qSize = static_cast<uint16_t>(std::clamp(std::round(fontSizePx), 10.0f, 64.0f));
    const float sizePx   = static_cast<float>(qSize);
    float ascent = 0.0f, lineHeight = 0.0f;
    GetVerticalMetrics(sizePx, bold, ascent, lineHeight);

    struct LineSpan
    {
        size_t startOffset;
        size_t endOffset;
        float  lineWidth;
    };

    // 第一遍扫描切分行（支持显式 \n 与 Flexbox 约束自动折行）
    LineSpan lines[32]{};
    uint32_t lineCount = 0;

    size_t cursor      = 0;
    size_t lineStart   = 0;
    float  curLineW    = 0.0f;
    const float maxW   = (wrap && boxW > 4.0f) ? (boxW + 1.0f) : 1e6f;

    while (cursor < utf8Text.size() && lineCount < 32)
    {
        const size_t charStart = cursor;
        uint32_t cp            = 0;
        if (!DecodeNextUtf8(utf8Text, cursor, cp))
        {
            break;
        }

        if (cp == '\r')
        {
            continue;
        }
        if (cp == '\n')
        {
            lines[lineCount++] = LineSpan{ lineStart, charStart, curLineW };
            lineStart          = cursor;
            curLineW           = 0.0f;
            continue;
        }

        const float adv = MeasureCodepointAdvance(cp, sizePx, bold);
        if (wrap && curLineW > 0.0f && (curLineW + adv) > maxW)
        {
            lines[lineCount++] = LineSpan{ lineStart, charStart, curLineW };
            lineStart          = charStart;
            curLineW           = adv;
        }
        else
        {
            curLineW += adv;
        }
    }
    if (lineCount < 32 && lineStart <= utf8Text.size())
    {
        lines[lineCount++] = LineSpan{ lineStart, utf8Text.size(), curLineW };
    }

    const float totalTextH = static_cast<float>(lineCount) * lineHeight;
    const float startTopY  = std::round(boxY + std::max(0.0f, (boxH - totalTextH) * 0.5f));
    const float finalAlpha = std::clamp(color.a * opacityMultiplier, 0.0f, 1.0f);

    for (uint32_t lineIdx = 0; lineIdx < lineCount; ++lineIdx)
    {
        const LineSpan& ln = lines[lineIdx];
        float penX         = boxX;
        if (textAlign == 1) // Center
            penX = boxX + (boxW - ln.lineWidth) * 0.5f;
        else if (textAlign == 2) // Right
            penX = boxX + (boxW - ln.lineWidth);

        penX                 = std::round(penX);
        const float baseline = std::round(startTopY + static_cast<float>(lineIdx) * lineHeight + ascent);

        size_t lineCursor = ln.startOffset;
        while (lineCursor < ln.endOffset && m_instances.size() < kMaxGlyphBatch)
        {
            uint32_t cp = 0;
            if (!DecodeNextUtf8(utf8Text, lineCursor, cp))
            {
                break;
            }
            if (cp == '\r' || cp == '\n')
            {
                continue;
            }

            const GlyphEntry& g = GetOrRasterizeGlyph(context, cp, qSize, bold);
            if (g.hasQuad)
            {
                TextGpuInstance inst{};
                inst.screenRect[0] = std::round(penX) + g.offsetX;
                inst.screenRect[1] = baseline + g.offsetY;
                inst.screenRect[2] = g.quadW;
                inst.screenRect[3] = g.quadH;

                inst.atlasUv[0] = g.uvMinX;
                inst.atlasUv[1] = g.uvMinY;
                inst.atlasUv[2] = g.uvMaxX;
                inst.atlasUv[3] = g.uvMaxY;

                inst.textColor[0] = color.r;
                inst.textColor[1] = color.g;
                inst.textColor[2] = color.b;
                inst.textColor[3] = finalAlpha;

                inst.clipRect[0] = clipMinX;
                inst.clipRect[1] = clipMinY;
                inst.clipRect[2] = clipMaxX;
                inst.clipRect[3] = clipMaxY;

                m_instances.push_back(inst);
            }

            penX += g.advanceX;
        }
    }
}

uint32_t FontAtlasManager::Flush(
    ID3D11DeviceContext* context,
    ID3D11RenderTargetView* targetRtv,
    float viewportWidth,
    float viewportHeight) noexcept
{
    if (!context || !targetRtv || !m_atlasSrv || m_instances.empty() || viewportWidth <= 1.0f || viewportHeight <= 1.0f)
    {
        return 0;
    }

    D3D11_MAPPED_SUBRESOURCE mappedCb{};
    if (FAILED(context->Map(m_constantBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedCb)))
    {
        return 0;
    }
    TextFrameConstants cb{};
    cb.viewportSize[0]    = viewportWidth;
    cb.viewportSize[1]    = viewportHeight;
    cb.invViewportSize[0] = 1.0f / viewportWidth;
    cb.invViewportSize[1] = 1.0f / viewportHeight;
    cb.invAtlasSize[0]    = 1.0f / static_cast<float>(kAtlasSize);
    cb.invAtlasSize[1]    = 1.0f / static_cast<float>(kAtlasSize);
    std::memcpy(mappedCb.pData, &cb, sizeof(cb));
    context->Unmap(m_constantBuffer.Get(), 0);

    D3D11_MAPPED_SUBRESOURCE mappedIb{};
    if (FAILED(context->Map(m_instanceBuffer.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mappedIb)))
    {
        return 0;
    }
    std::memcpy(mappedIb.pData, m_instances.data(), m_instances.size() * sizeof(TextGpuInstance));
    context->Unmap(m_instanceBuffer.Get(), 0);

    context->GSSetShader(nullptr, nullptr, 0);
    context->HSSetShader(nullptr, nullptr, 0);
    context->DSSetShader(nullptr, nullptr, 0);

    ID3D11RenderTargetView* rtvs[1] = { targetRtv };
    context->OMSetRenderTargets(1, rtvs, nullptr);

    static constexpr FLOAT kBlendFactor[4] = { 0.f, 0.f, 0.f, 0.f };
    context->OMSetBlendState(m_premulBlendState.Get(), kBlendFactor, 0xFFFFFFFFu);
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
    const UINT strides[1] = { sizeof(TextGpuInstance) };
    const UINT offsets[1] = { 0 };
    context->IASetVertexBuffers(0, 1, vbs, strides, offsets);

    ID3D11Buffer* cbs[1] = { m_constantBuffer.Get() };
    context->VSSetShader(m_vs.Get(), nullptr, 0);
    context->VSSetConstantBuffers(0, 1, cbs);
    context->PSSetShader(m_ps.Get(), nullptr, 0);
    context->PSSetConstantBuffers(0, 1, cbs);

    ID3D11ShaderResourceView* srvs[1] = { m_atlasSrv.Get() };
    context->PSSetShaderResources(0, 1, srvs);

    ID3D11SamplerState* samplers[1] = { m_linearSampler.Get() };
    context->PSSetSamplers(0, 1, samplers);

    context->DrawInstanced(6, static_cast<UINT>(m_instances.size()), 0, 0);

    ID3D11ShaderResourceView* nullSrvs[1] = { nullptr };
    context->PSSetShaderResources(0, 1, nullSrvs);

    return 1;
}

} // namespace lg::gfx
