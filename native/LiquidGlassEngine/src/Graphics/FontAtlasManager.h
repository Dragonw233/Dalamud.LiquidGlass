#pragma once

#include "LiquidGlassAPI.h"
#include <d3d11.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace lg::gfx {

struct GlyphEntry
{
    float    uvMinX   = 0.0f;
    float    uvMinY   = 0.0f;
    float    uvMaxX   = 0.0f;
    float    uvMaxY   = 0.0f;
    float    offsetX  = 0.0f; // 含 2px 光晕外扩边的左上角偏移 (相对字形原点 X)
    float    offsetY  = 0.0f; // 含 2px 光晕外扩边的左上角偏移 (相对基线 Y)
    float    quadW    = 0.0f; // 含两侧各 2px 安全边的 Quad 像素宽
    float    quadH    = 0.0f; // 含上下各 2px 安全边的 Quad 像素高
    float    advanceX = 0.0f;
    bool     hasQuad  = false;
};

struct alignas(16) TextGpuInstance
{
    float screenRect[4]; // x, y, w, h
    float atlasUv[4];    // u0, v0, u1, v1
    float textColor[4];  // r, g, b, a (Straight RGBA)
    float clipRect[4];   // minX, minY, maxX, maxY
};
static_assert(sizeof(TextGpuInstance) == 64, "TextGpuInstance must be 64 bytes.");

struct alignas(16) TextFrameConstants
{
    float viewportSize[2];
    float invViewportSize[2];
    float invAtlasSize[2];
    float _pad[2];
};
static_assert(sizeof(TextFrameConstants) == 32, "TextFrameConstants must be 32 bytes.");

// DirectWrite 本地系统中文动态字形光栅化 + 常驻预分配 2048x2048 R8_UNORM 纹理图集 + 单批次实例化文字渲染器：
// - 初始化时一次性预分配 2048x2048 GPU 图集纹理与动态实例缓冲，渲染帧内 0 纹理/SRV 创建；
// - 自动检索系统「微软雅黑 UI / 微软雅黑 / 思源黑体 / Segoe UI Symbol」多级字体回退链，中文与特殊符号 0 乱码；
// - 纯 CPU 度量函数 MeasureUtf8 可直接挂载至 Meta Yoga YGMeasureFunc 实现文本节点精确自适应宽高与换行。
class FontAtlasManager final
{
public:
    static constexpr uint32_t kAtlasSize     = 2048;
    static constexpr uint32_t kGlyphPad      = 2; // 四周各预留 2px 透明边供 TextAtlas.hlsl 柔光暗晕采样
    static constexpr uint32_t kMaxGlyphBatch = 12288;

    FontAtlasManager() = default;
    ~FontAtlasManager() noexcept { Shutdown(); }

    FontAtlasManager(const FontAtlasManager&)            = delete;
    FontAtlasManager& operator=(const FontAtlasManager&) = delete;

    bool Initialize(ID3D11Device* device, const wchar_t* preferredFamily, std::string& outError) noexcept;
    void Shutdown() noexcept;

    // 切换系统首选字体族（如通过 JSON 主题热重载切换微软雅黑 / 等线 / 思源黑体）
    bool SetFontFamily(const wchar_t* preferredFamily) noexcept;

    // 纯 CPU 测量 UTF-8 字符串像素宽高（支持 maxWidth 自动按字符/词折行），供 Yoga YGMeasureFunc 实时调用
    void MeasureUtf8(
        std::string_view utf8Text,
        float fontSizePx,
        bool bold,
        float maxWidthConstraint,
        float& outWidth,
        float& outHeight) noexcept;

    void BeginBatch() noexcept;

    // 将 UTF-8 字符串按 Yoga 计算完成的矩形排版入队（需要新字形时通过 UpdateSubresource 增量写入常驻图集）
    void EnqueueText(
        ID3D11DeviceContext* context,
        std::string_view utf8Text,
        float boxX,
        float boxY,
        float boxW,
        float boxH,
        float fontSizePx,
        bool bold,
        uint8_t textAlign, // 0=Left, 1=Center, 2=Right
        bool wrap,
        const LGColor& color,
        float opacityMultiplier,
        float clipMinX,
        float clipMinY,
        float clipMaxX,
        float clipMaxY) noexcept;

    // 执行单次 DrawInstanced 绘制本帧全部中英文字形，返回发起的 DrawCall 数 (0 或 1)
    uint32_t Flush(
        ID3D11DeviceContext* context,
        ID3D11RenderTargetView* targetRtv,
        float viewportWidth,
        float viewportHeight) noexcept;

    uint32_t GetCachedGlyphCount() const noexcept { return static_cast<uint32_t>(m_glyphCache.size()); }
    uint32_t GetQueuedGlyphCount() const noexcept { return static_cast<uint32_t>(m_instances.size()); }

private:
    template <typename T>
    using ComPtr = Microsoft::WRL::ComPtr<T>;

    struct ResolvedFace
    {
        ComPtr<IDWriteFontFace> face;
        DWRITE_FONT_METRICS     metrics{};
    };

    bool LoadSystemFontChain(const wchar_t* preferredFamily) noexcept;
    bool TryResolveFamilyFace(
        const wchar_t* familyName,
        DWRITE_FONT_WEIGHT weight,
        ResolvedFace& outFace) noexcept;

    void SelectFaceAndGlyph(
        uint32_t codepoint,
        bool bold,
        const ResolvedFace*& outFace,
        uint16_t& outGlyphIndex) const noexcept;

    float MeasureCodepointAdvance(uint32_t codepoint, float fontSizePx, bool bold) const noexcept;
    void  GetVerticalMetrics(float fontSizePx, bool bold, float& outAscent, float& outLineHeight) const noexcept;

    const GlyphEntry& GetOrRasterizeGlyph(
        ID3D11DeviceContext* context,
        uint32_t codepoint,
        uint16_t quantizedSizePx,
        bool bold) noexcept;

    static bool DecodeNextUtf8(std::string_view text, size_t& cursor, uint32_t& outCodepoint) noexcept;

    // DirectWrite 常驻对象
    ComPtr<IDWriteFactory>        m_dwriteFactory;
    ComPtr<IDWriteFontCollection> m_fontCollection;
    ResolvedFace                  m_primaryRegular;
    ResolvedFace                  m_primaryBold;
    ResolvedFace                  m_symbolFallback;
    ResolvedFace                  m_emojiFallback;

    // DX11 常驻预分配图集与渲染管线对象 (运行期绝不重新分配纹理)
    ComPtr<ID3D11Texture2D>          m_atlasTexture;
    ComPtr<ID3D11ShaderResourceView> m_atlasSrv;
    ComPtr<ID3D11VertexShader>       m_vs;
    ComPtr<ID3D11PixelShader>        m_ps;
    ComPtr<ID3D11InputLayout>        m_inputLayout;
    ComPtr<ID3D11Buffer>             m_instanceBuffer;
    ComPtr<ID3D11Buffer>             m_constantBuffer;
    ComPtr<ID3D11SamplerState>       m_linearSampler;
    ComPtr<ID3D11BlendState>         m_premulBlendState;
    ComPtr<ID3D11RasterizerState>    m_rasterizerState;
    ComPtr<ID3D11DepthStencilState>  m_depthDisabledState;

    // 图集 Shelf 打包游标
    uint32_t m_shelfX      = 2;
    uint32_t m_shelfY      = 2;
    uint32_t m_shelfRowH   = 0;
    bool     m_needClear   = false;

    std::unordered_map<uint64_t, GlyphEntry> m_glyphCache;
    std::vector<uint8_t>                     m_clearTypeScratch;
    std::vector<uint8_t>                     m_paddedTileScratch;
    std::vector<TextGpuInstance>             m_instances;
};

} // namespace lg::gfx
