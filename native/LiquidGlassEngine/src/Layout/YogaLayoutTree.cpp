#include "Layout/YogaLayoutTree.h"
#include "Layout/CommandBuffer.h"
#include "Graphics/FontAtlasManager.h"

#include <yoga/Yoga.h>

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace lg::layout {

namespace {

YGFlexDirection MapDirection(uint8_t v) noexcept
{
    switch (v)
    {
    case LG_FLEX_DIR_COLUMN_REVERSE: return YGFlexDirectionColumnReverse;
    case LG_FLEX_DIR_ROW:            return YGFlexDirectionRow;
    case LG_FLEX_DIR_ROW_REVERSE:    return YGFlexDirectionRowReverse;
    default:                         return YGFlexDirectionColumn;
    }
}

YGJustify MapJustify(uint8_t v) noexcept
{
    switch (v)
    {
    case LG_JUSTIFY_CENTER:        return YGJustifyCenter;
    case LG_JUSTIFY_FLEX_END:      return YGJustifyFlexEnd;
    case LG_JUSTIFY_SPACE_BETWEEN: return YGJustifySpaceBetween;
    case LG_JUSTIFY_SPACE_AROUND:  return YGJustifySpaceAround;
    case LG_JUSTIFY_SPACE_EVENLY:  return YGJustifySpaceEvenly;
    default:                       return YGJustifyFlexStart;
    }
}

YGAlign MapAlign(uint8_t v, YGAlign fallback) noexcept
{
    switch (v)
    {
    case LG_ALIGN_AUTO:          return YGAlignAuto;
    case LG_ALIGN_FLEX_START:    return YGAlignFlexStart;
    case LG_ALIGN_CENTER:        return YGAlignCenter;
    case LG_ALIGN_FLEX_END:      return YGAlignFlexEnd;
    case LG_ALIGN_STRETCH:       return YGAlignStretch;
    case LG_ALIGN_BASELINE:      return YGAlignBaseline;
    case LG_ALIGN_SPACE_BETWEEN: return YGAlignSpaceBetween;
    case LG_ALIGN_SPACE_AROUND:  return YGAlignSpaceAround;
    default:                     return fallback;
    }
}

YGWrap MapWrap(uint8_t v) noexcept
{
    switch (v)
    {
    case LG_WRAP_WRAP:         return YGWrapWrap;
    case LG_WRAP_WRAP_REVERSE: return YGWrapWrapReverse;
    default:                   return YGWrapNoWrap;
    }
}

template <typename FnPoint, typename FnPercent, typename FnAuto>
void ApplySize(uint8_t unit, float value, FnPoint setPoint, FnPercent setPercent, FnAuto setAuto) noexcept
{
    switch (unit)
    {
    case LG_UNIT_POINT:   setPoint(value);   break;
    case LG_UNIT_PERCENT: setPercent(value); break;
    default:              setAuto();         break;
    }
}

inline bool IsFiniteValue(float v) noexcept
{
    return std::isfinite(v);
}

// Meta Yoga 原生文本测量回调：在 Flexbox 排版过程中直接调用 DirectWrite 纯 CPU 字形度量
YGSize MeasureDirectWriteTextNode(
    YGNodeConstRef ygNode,
    float width,
    YGMeasureMode widthMode,
    float height,
    YGMeasureMode heightMode) noexcept
{
    const auto* ln = static_cast<const LayoutNode*>(YGNodeGetContext(ygNode));
    if (!ln || !ln->fontAtlasRef)
    {
        return YGSize{ 0.0f, 0.0f };
    }

    float maxConstraint = 1e6f;
    if (ln->wrapText && widthMode != YGMeasureModeUndefined)
    {
        maxConstraint = std::max(width, 4.0f);
    }

    float measuredW = 0.0f;
    float measuredH = 0.0f;
    ln->fontAtlasRef->MeasureUtf8(
        ln->utf8Text,
        ln->fontSizePx,
        ln->fontWeight != 0,
        maxConstraint,
        measuredW,
        measuredH);

    if (widthMode == YGMeasureModeExactly)
        measuredW = width;
    else if (widthMode == YGMeasureModeAtMost)
        measuredW = std::min(measuredW, width);

    if (heightMode == YGMeasureModeExactly)
        measuredH = height;
    else if (heightMode == YGMeasureModeAtMost)
        measuredH = std::min(measuredH, height);

    return YGSize{ measuredW, measuredH };
}

} // namespace

YogaLayoutTree::YogaLayoutTree()
{
    m_config = YGConfigNew();
    YGConfigSetPointScaleFactor(m_config, 1.0f);

    m_pool.reserve(512);
    m_nodes.reserve(kMaxNodes);
    m_roots.reserve(16);
    m_stack.reserve(kMaxDepth);
}

YogaLayoutTree::~YogaLayoutTree() noexcept
{
    ReleaseFrameNodes();
    for (YGNode* node : m_pool)
    {
        YGNodeFree(node);
    }
    m_pool.clear();

    if (m_config)
    {
        YGConfigFree(m_config);
        m_config = nullptr;
    }
}

YGNode* YogaLayoutTree::AcquirePooledNode() noexcept
{
    if (m_poolUsed < m_pool.size())
    {
        return m_pool[m_poolUsed++];
    }

    YGNode* node = YGNodeNewWithConfig(m_config);
    m_pool.push_back(node);
    ++m_poolUsed;
    return node;
}

void YogaLayoutTree::ReleaseFrameNodes() noexcept
{
    for (uint32_t i = 0; i < m_poolUsed; ++i)
    {
        YGNodeSetMeasureFunc(m_pool[i], nullptr);
        YGNodeSetContext(m_pool[i], nullptr);
        YGNodeRemoveAllChildren(m_pool[i]);
    }
    for (uint32_t i = 0; i < m_poolUsed; ++i)
    {
        YGNodeReset(m_pool[i]);
    }
    m_poolUsed = 0;
}

void YogaLayoutTree::ApplyFlexStyle(YGNode* n, const LGFlexStyle& s) noexcept
{
    YGNodeStyleSetFlexDirection(n, MapDirection(s.flexDirection));
    YGNodeStyleSetJustifyContent(n, MapJustify(s.justifyContent));
    YGNodeStyleSetAlignItems(n, s.alignItems == LG_ALIGN_AUTO ? YGAlignStretch : MapAlign(s.alignItems, YGAlignStretch));
    YGNodeStyleSetAlignSelf(n, MapAlign(s.alignSelf, YGAlignAuto));
    YGNodeStyleSetAlignContent(n, s.alignContent == LG_ALIGN_AUTO ? YGAlignFlexStart : MapAlign(s.alignContent, YGAlignFlexStart));
    YGNodeStyleSetFlexWrap(n, MapWrap(s.flexWrap));
    YGNodeStyleSetPositionType(n, s.positionType == LG_POSITION_ABSOLUTE ? YGPositionTypeAbsolute : YGPositionTypeRelative);

    ApplySize(s.widthUnit, s.width,
        [n](float v) { YGNodeStyleSetWidth(n, v); },
        [n](float v) { YGNodeStyleSetWidthPercent(n, v); },
        [n]() { YGNodeStyleSetWidthAuto(n); });
    ApplySize(s.heightUnit, s.height,
        [n](float v) { YGNodeStyleSetHeight(n, v); },
        [n](float v) { YGNodeStyleSetHeightPercent(n, v); },
        [n]() { YGNodeStyleSetHeightAuto(n); });

    if (s.minWidthUnit == LG_UNIT_POINT)         YGNodeStyleSetMinWidth(n, s.minWidth);
    else if (s.minWidthUnit == LG_UNIT_PERCENT)  YGNodeStyleSetMinWidthPercent(n, s.minWidth);
    if (s.minHeightUnit == LG_UNIT_POINT)        YGNodeStyleSetMinHeight(n, s.minHeight);
    else if (s.minHeightUnit == LG_UNIT_PERCENT) YGNodeStyleSetMinHeightPercent(n, s.minHeight);
    if (s.maxWidthUnit == LG_UNIT_POINT)         YGNodeStyleSetMaxWidth(n, s.maxWidth);
    else if (s.maxWidthUnit == LG_UNIT_PERCENT)  YGNodeStyleSetMaxWidthPercent(n, s.maxWidth);
    if (s.maxHeightUnit == LG_UNIT_POINT)        YGNodeStyleSetMaxHeight(n, s.maxHeight);
    else if (s.maxHeightUnit == LG_UNIT_PERCENT) YGNodeStyleSetMaxHeightPercent(n, s.maxHeight);

    YGNodeStyleSetFlexGrow(n, std::max(0.0f, s.flexGrow));
    YGNodeStyleSetFlexShrink(n, std::max(0.0f, s.flexShrink));
    if (s.flexBasis >= 0.0f && IsFiniteValue(s.flexBasis))
        YGNodeStyleSetFlexBasis(n, s.flexBasis);
    else
        YGNodeStyleSetFlexBasisAuto(n);

    if (s.aspectRatio > 0.0f && IsFiniteValue(s.aspectRatio))
        YGNodeStyleSetAspectRatio(n, s.aspectRatio);

    YGNodeStyleSetGap(n, YGGutterColumn, std::max(0.0f, s.gapColumn));
    YGNodeStyleSetGap(n, YGGutterRow, std::max(0.0f, s.gapRow));

    YGNodeStyleSetPadding(n, YGEdgeLeft, s.paddingLeft);
    YGNodeStyleSetPadding(n, YGEdgeTop, s.paddingTop);
    YGNodeStyleSetPadding(n, YGEdgeRight, s.paddingRight);
    YGNodeStyleSetPadding(n, YGEdgeBottom, s.paddingBottom);

    YGNodeStyleSetMargin(n, YGEdgeLeft, s.marginLeft);
    YGNodeStyleSetMargin(n, YGEdgeTop, s.marginTop);
    YGNodeStyleSetMargin(n, YGEdgeRight, s.marginRight);
    YGNodeStyleSetMargin(n, YGEdgeBottom, s.marginBottom);

    if (s.posEdgeMask & LG_POS_EDGE_LEFT)   YGNodeStyleSetPosition(n, YGEdgeLeft, s.posLeft);
    if (s.posEdgeMask & LG_POS_EDGE_TOP)    YGNodeStyleSetPosition(n, YGEdgeTop, s.posTop);
    if (s.posEdgeMask & LG_POS_EDGE_RIGHT)  YGNodeStyleSetPosition(n, YGEdgeRight, s.posRight);
    if (s.posEdgeMask & LG_POS_EDGE_BOTTOM) YGNodeStyleSetPosition(n, YGEdgeBottom, s.posBottom);
}

bool YogaLayoutTree::Build(
    const uint8_t* data,
    uint32_t byteSize,
    TreeBuildOptions& outOptions,
    std::string& outError) noexcept
{
    ReleaseFrameNodes();
    m_nodes.clear();
    m_roots.clear();
    m_stack.clear();
    outOptions = TreeBuildOptions{};

    CommandBufferReader reader(data, byteSize);
    if (!reader.Validate(outError))
    {
        return false;
    }

    bool insideRoot       = false;
    const LGCmdHeader* cmd = nullptr;

    while (reader.Next(cmd))
    {
        switch (cmd->opcode)
        {
        case LG_OP_NOP:
            break;

        case LG_OP_SET_GLOBAL_BLUR:
        {
            const auto* c = CommandBufferReader::As<LGCmdSetGlobalBlur>(cmd);
            if (!c) { outError = "SET_GLOBAL_BLUR payload too small."; return false; }
            outOptions.globalBlur = c->radiusMultiplier;
            break;
        }

        case LG_OP_SET_SPRING_CONFIG:
        {
            const auto* c = CommandBufferReader::As<LGCmdSetSpringConfig>(cmd);
            if (!c) { outError = "SET_SPRING_CONFIG payload too small."; return false; }
            outOptions.hasSpringConfig              = true;
            outOptions.springConfig.windowDragOmega = c->windowDragOmega;
            outOptions.springConfig.windowDragZeta  = c->windowDragZeta;
            outOptions.springConfig.scaleOmega      = c->scaleOmega;
            outOptions.springConfig.scaleZeta       = c->scaleZeta;
            outOptions.springConfig.layoutOmega     = c->layoutOmega;
            outOptions.springConfig.layoutZeta      = c->layoutZeta;
            break;
        }

        case LG_OP_BEGIN_ROOT:
        {
            const auto* c = CommandBufferReader::As<LGCmdBeginRoot>(cmd);
            if (!c) { outError = "BEGIN_ROOT payload too small."; return false; }
            if (insideRoot) { outError = "Nested BEGIN_ROOT is not allowed."; return false; }

            LayoutRoot root{};
            root.rootId           = c->rootId;
            root.useViewportSize  = c->useViewportSize != 0;
            root.enableSpringDrag = (c->header.flags & LG_ROOT_FLAG_SPRING_DRAG) != 0;
            root.originX          = c->originX;
            root.originY          = c->originY;
            root.springX          = c->originX;
            root.springY          = c->originY;
            root.availWidth       = c->availWidth;
            root.availHeight      = c->availHeight;
            m_roots.push_back(root);
            insideRoot = true;
            break;
        }

        case LG_OP_END_ROOT:
            if (!insideRoot || !m_stack.empty()) { outError = "Unbalanced END_ROOT."; return false; }
            insideRoot = false;
            break;

        case LG_OP_BEGIN_NODE:
        {
            const auto* c = CommandBufferReader::As<LGCmdBeginNode>(cmd);
            if (!c) { outError = "BEGIN_NODE payload too small."; return false; }
            if (!insideRoot) { outError = "BEGIN_NODE outside of BEGIN_ROOT."; return false; }
            if (m_nodes.size() >= kMaxNodes) { outError = "Layout node limit (4096) exceeded."; return false; }
            if (m_stack.size() >= kMaxDepth) { outError = "Layout nesting depth (64) exceeded."; return false; }

            LayoutNode node{};
            node.nodeId           = c->nodeId;
            node.interactiveFlags = c->interactiveFlags;
            node.animFlags        = c->header.flags;
            node.parentIndex      = m_stack.empty() ? -1 : m_stack.back();
            node.rootIndex        = static_cast<uint32_t>(m_roots.size() - 1);
            node.visual           = c->visual;
            node.ygNode           = AcquirePooledNode();

            if (node.parentIndex >= 0 && m_nodes[static_cast<size_t>(node.parentIndex)].isTextNode)
            {
                outError = "Cannot insert child nodes inside an LG_OP_TEXT leaf node.";
                return false;
            }

            ApplyFlexStyle(node.ygNode, c->layout);

            if (node.parentIndex >= 0)
            {
                YGNode* parent = m_nodes[static_cast<size_t>(node.parentIndex)].ygNode;
                YGNodeInsertChild(parent, node.ygNode, YGNodeGetChildCount(parent));
            }

            m_nodes.push_back(node);
            m_stack.push_back(static_cast<int32_t>(m_nodes.size() - 1));
            break;
        }

        case LG_OP_END_NODE:
            if (m_stack.empty()) { outError = "Unbalanced END_NODE."; return false; }
            m_stack.pop_back();
            break;

        case LG_OP_TEXT:
        {
            const auto* c = CommandBufferReader::As<LGCmdText>(cmd);
            if (!c) { outError = "LG_OP_TEXT payload too small."; return false; }
            if (!insideRoot || m_stack.empty()) { outError = "LG_OP_TEXT must be inside a parent container node."; return false; }
            if (m_nodes.size() >= kMaxNodes) { outError = "Layout node limit (4096) exceeded."; return false; }

            const uint64_t requiredBytes = static_cast<uint64_t>(sizeof(LGCmdText)) + c->utf8ByteLength;
            if (cmd->byteSize < requiredBytes)
            {
                outError = "LG_OP_TEXT utf8ByteLength exceeds command packet byteSize.";
                return false;
            }

            const char* utf8Ptr = reinterpret_cast<const char*>(c) + sizeof(LGCmdText);

            LayoutNode node{};
            node.nodeId      = c->nodeId;
            node.animFlags   = c->header.flags;
            node.parentIndex = m_stack.back();
            node.rootIndex   = static_cast<uint32_t>(m_roots.size() - 1);
            node.ygNode      = AcquirePooledNode();
            node.isTextNode  = true;
            node.utf8Text    = std::string_view(utf8Ptr, c->utf8ByteLength);
            node.fontSizePx  = c->fontSizePx;
            node.fontWeight  = c->fontWeight;
            node.textAlign   = c->textAlign;
            node.wrapText    = c->wrapText != 0;
            node.textColor   = c->color;

            YGNodeStyleSetFlexShrink(node.ygNode, node.wrapText ? 1.0f : 0.0f);

            YGNode* parent = m_nodes[static_cast<size_t>(node.parentIndex)].ygNode;
            YGNodeInsertChild(parent, node.ygNode, YGNodeGetChildCount(parent));

            m_nodes.push_back(node);
            break;
        }

        default:
            break;
        }
    }

    if (reader.HasError())
    {
        outError = reader.GetError();
        return false;
    }

    if (insideRoot || !m_stack.empty())
    {
        outError = "Command buffer ended with unclosed ROOT/NODE scopes.";
        return false;
    }

    return true;
}

void YogaLayoutTree::Compute(
    float viewportWidth,
    float viewportHeight,
    lg::gfx::FontAtlasManager* fontAtlas) noexcept
{
    // 1. 为所有文本叶子节点绑定上下文与 DirectWrite MeasureFunc (此时 m_nodes 已定长不再移动地址)
    for (LayoutNode& node : m_nodes)
    {
        if (node.isTextNode)
        {
            node.fontAtlasRef = fontAtlas;
            YGNodeSetContext(node.ygNode, &node);
            YGNodeSetMeasureFunc(node.ygNode, &MeasureDirectWriteTextNode);
        }
    }

    // 2. 对每个顶层根节点执行 Yoga Flexbox 排版
    for (const LayoutNode& node : m_nodes)
    {
        if (node.parentIndex >= 0)
        {
            continue;
        }

        const LayoutRoot& root = m_roots[node.rootIndex];
        const float availW     = root.useViewportSize ? viewportWidth : root.availWidth;
        const float availH     = root.useViewportSize ? viewportHeight : root.availHeight;

        YGNodeCalculateLayout(
            node.ygNode,
            availW > 0.0f ? availW : YGUndefined,
            availH > 0.0f ? availH : YGUndefined,
            YGDirectionLTR);
    }

    // 3. 先序遍历提取 Yoga 局部与屏幕初始绝对坐标（结合根窗口 Q 弹弹簧坐标 springX/springY）
    for (LayoutNode& node : m_nodes)
    {
        node.localLeft = YGNodeLayoutGetLeft(node.ygNode);
        node.localTop  = YGNodeLayoutGetTop(node.ygNode);
        node.yogaW     = YGNodeLayoutGetWidth(node.ygNode);
        node.yogaH     = YGNodeLayoutGetHeight(node.ygNode);

        node.width  = node.yogaW;
        node.height = node.yogaH;

        if (node.parentIndex < 0)
        {
            const LayoutRoot& root = m_roots[node.rootIndex];
            node.absX = std::round(root.springX) + node.localLeft;
            node.absY = std::round(root.springY) + node.localTop;
            node.clip = ClipRect{ -1e6f, -1e6f, 1e6f, 1e6f };
        }
        else
        {
            const LayoutNode& parent = m_nodes[static_cast<size_t>(node.parentIndex)];
            node.absX = parent.absX + node.localLeft;
            node.absY = parent.absY + node.localTop;

            node.clip = parent.clip;
            if (parent.interactiveFlags & LG_INTERACTIVE_CLIP_CHILDREN)
            {
                node.clip.minX = std::max(node.clip.minX, parent.absX);
                node.clip.minY = std::max(node.clip.minY, parent.absY);
                node.clip.maxX = std::min(node.clip.maxX, parent.absX + parent.width);
                node.clip.maxY = std::min(node.clip.maxY, parent.absY + parent.height);
            }
        }
    }
}

} // namespace lg::layout
