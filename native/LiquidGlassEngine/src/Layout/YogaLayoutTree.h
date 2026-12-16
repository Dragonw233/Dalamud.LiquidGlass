#pragma once

#include "LiquidGlassAPI.h"
#include "Animation/SpringSystem.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

struct YGNode;
struct YGConfig;

namespace lg::gfx {
class FontAtlasManager;
}

namespace lg::layout {

struct ClipRect
{
    float minX;
    float minY;
    float maxX;
    float maxY;

    bool Contains(float px, float py) const noexcept
    {
        return px >= minX && px < maxX && py >= minY && py < maxY;
    }
};

struct LayoutNode
{
    uint32_t      nodeId           = 0;
    uint32_t      interactiveFlags = 0;
    uint16_t      animFlags        = 0;
    int32_t       parentIndex      = -1;
    uint32_t      rootIndex        = 0;
    YGNode*       ygNode           = nullptr;
    LGVisualStyle visual{};

    // 原生 DirectWrite 文本叶子节点载荷 (utf8Text 直接零拷贝引用当前帧指令缓冲区)
    bool             isTextNode = false;
    std::string_view utf8Text{};
    float            fontSizePx = 14.0f;
    uint8_t          fontWeight = 0;
    uint8_t          textAlign  = 0;
    bool             wrapText   = false;
    LGColor          textColor{};
    lg::gfx::FontAtlasManager* fontAtlasRef = nullptr;

    // Yoga 原始局部计算结果
    float localLeft = 0.0f;
    float localTop  = 0.0f;
    float yogaW     = 0.0f;
    float yogaH     = 0.0f;

    // 合成根弹簧与节点弹簧后的最终屏幕坐标
    float absX         = 0.0f;
    float absY         = 0.0f;
    float width        = 0.0f;
    float height       = 0.0f;
    float accumScale   = 1.0f;
    float accumOpacity = 1.0f;

    ClipRect clip{ -1e6f, -1e6f, 1e6f, 1e6f };
};

struct LayoutRoot
{
    uint32_t rootId           = 0;
    bool     useViewportSize  = false;
    bool     enableSpringDrag = false;
    float    originX          = 0.0f;
    float    originY          = 0.0f;
    float    springX          = 0.0f;
    float    springY          = 0.0f;
    float    velX             = 0.0f;
    float    velY             = 0.0f;
    float    availWidth       = 0.0f;
    float    availHeight      = 0.0f;
};

struct TreeBuildOptions
{
    float                  globalBlur      = -1.0f;
    bool                   hasSpringConfig = false;
    lg::anim::SpringConfig springConfig{};
};

class YogaLayoutTree final
{
public:
    static constexpr uint32_t kMaxNodes = 4096;
    static constexpr uint32_t kMaxDepth = 64;

    YogaLayoutTree();
    ~YogaLayoutTree() noexcept;

    YogaLayoutTree(const YogaLayoutTree&)            = delete;
    YogaLayoutTree& operator=(const YogaLayoutTree&) = delete;

    bool Build(
        const uint8_t* data,
        uint32_t byteSize,
        TreeBuildOptions& outOptions,
        std::string& outError) noexcept;

    void Compute(
        float viewportWidth,
        float viewportHeight,
        lg::gfx::FontAtlasManager* fontAtlas) noexcept;

    std::vector<LayoutNode>&       MutableNodes() noexcept { return m_nodes; }
    const std::vector<LayoutNode>& Nodes() const noexcept { return m_nodes; }

    std::vector<LayoutRoot>&       MutableRoots() noexcept { return m_roots; }
    const std::vector<LayoutRoot>& Roots() const noexcept { return m_roots; }

private:
    YGNode*     AcquirePooledNode() noexcept;
    void        ReleaseFrameNodes() noexcept;
    static void ApplyFlexStyle(YGNode* node, const LGFlexStyle& s) noexcept;

    YGConfig*               m_config   = nullptr;
    std::vector<YGNode*>    m_pool;
    uint32_t                m_poolUsed = 0;

    std::vector<LayoutNode> m_nodes;
    std::vector<LayoutRoot> m_roots;
    std::vector<int32_t>    m_stack;
};

} // namespace lg::layout
