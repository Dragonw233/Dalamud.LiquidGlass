#pragma once

#include "LiquidGlassAPI.h"
#include "Layout/YogaLayoutTree.h"

#include <cstdint>
#include <vector>

namespace lg::layout {

struct RouterFrameOutput
{
    uint32_t hoveredId         = 0; // 最深层命中节点 (e.target)
    uint32_t activeId          = 0; // 当前指针捕获节点 (按下锁定，直至抬起)
    uint32_t clickedId         = 0; // 本帧完成点击的最近 CLICKABLE 节点
    float    dragDeltaX        = 0.0f;
    float    dragDeltaY        = 0.0f;
    bool     wantsCaptureMouse = false;
    uint32_t eventCount        = 0; // 本帧产生的事件总数 (可能大于写入缓冲区的数量)
};

// 基于 Flexbox 计算结果的精确 SDF 命中测试 + DOM 风格事件冒泡路由器：
// target 阶段 -> 沿 Yoga 父节点链 bubbling 阶段 -> 遇 STOP_PROPAGATION 截断。
class HitTestRouter final
{
public:
    HitTestRouter();

    void Reset() noexcept;

    void Process(
        const std::vector<LayoutNode>& nodes,
        const LGInputState& input,
        LGEventRecord* outEvents,
        uint32_t maxEvents,
        RouterFrameOutput& out) noexcept;

    // 与 nodes 同索引的本帧交互状态位 (LGComputedNodeStateFlags)
    const std::vector<uint32_t>& StateFlags() const noexcept { return m_stateFlags; }

private:
    static float EvalRoundedBoxSdf(float px, float py, float halfW, float halfH, const LGVec4& radii) noexcept;
    static int32_t FindIndexById(const std::vector<LayoutNode>& nodes, uint32_t id) noexcept;

    int32_t HitTest(const std::vector<LayoutNode>& nodes, float mx, float my) const noexcept;
    int32_t FindNearestWithFlag(const std::vector<LayoutNode>& nodes, int32_t start, uint32_t flag) const noexcept;
    bool    IsAncestorOrSelf(const std::vector<LayoutNode>& nodes, int32_t ancestor, int32_t node) const noexcept;

    void Emit(
        const std::vector<LayoutNode>& nodes,
        uint32_t eventType,
        int32_t targetIndex,
        float mouseX,
        float mouseY,
        float deltaX,
        float deltaY) noexcept;

    // 跨帧持久状态 (以稳定的 nodeId 而非帧内索引保存)
    uint32_t m_prevHoverId = 0;
    uint32_t m_pressTargetId = 0;
    uint32_t m_captureId = 0;
    float    m_lastMouseX = 0.0f;
    float    m_lastMouseY = 0.0f;

    // 帧内暂存
    std::vector<uint32_t> m_stateFlags;
    LGEventRecord*        m_outEvents  = nullptr;
    uint32_t              m_maxEvents  = 0;
    uint32_t              m_eventCount = 0;
};

} // namespace lg::layout
