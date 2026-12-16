#include "Layout/HitTestRouter.h"

#include <algorithm>
#include <cmath>

namespace lg::layout {

HitTestRouter::HitTestRouter()
{
    m_stateFlags.reserve(256);
}

void HitTestRouter::Reset() noexcept
{
    m_prevHoverId   = 0;
    m_pressTargetId = 0;
    m_captureId     = 0;
    m_stateFlags.clear();
}

float HitTestRouter::EvalRoundedBoxSdf(float px, float py, float halfW, float halfH, const LGVec4& radii) noexcept
{
    const float maxR = std::min(halfW, halfH);
    const float tl   = std::clamp(radii.x, 0.0f, maxR);
    const float tr   = std::clamp(radii.y, 0.0f, maxR);
    const float br   = std::clamp(radii.z, 0.0f, maxR);
    const float bl   = std::clamp(radii.w, 0.0f, maxR);

    const float r = (py < 0.0f) ? ((px > 0.0f) ? tr : tl) : ((px > 0.0f) ? br : bl);

    const float qx = std::abs(px) - halfW + r;
    const float qy = std::abs(py) - halfH + r;
    const float ox = std::max(qx, 0.0f);
    const float oy = std::max(qy, 0.0f);
    return std::min(std::max(qx, qy), 0.0f) + std::sqrt(ox * ox + oy * oy) - r;
}

int32_t HitTestRouter::FindIndexById(const std::vector<LayoutNode>& nodes, uint32_t id) noexcept
{
    if (id == 0)
    {
        return -1;
    }
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        if (nodes[i].nodeId == id)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

int32_t HitTestRouter::HitTest(const std::vector<LayoutNode>& nodes, float mx, float my) const noexcept
{
    // 逆先序遍历：后绘制的节点（子节点 / 后提交的根）位于更上层，优先命中
    for (size_t i = nodes.size(); i-- > 0;)
    {
        const LayoutNode& n = nodes[i];
        if (n.interactiveFlags == LG_INTERACTIVE_NONE || n.width <= 0.0f || n.height <= 0.0f)
        {
            continue;
        }
        if (!n.clip.Contains(mx, my))
        {
            continue;
        }

        const float halfW = n.width * 0.5f;
        const float halfH = n.height * 0.5f;
        const float sdf   = EvalRoundedBoxSdf(mx - (n.absX + halfW), my - (n.absY + halfH), halfW, halfH, n.visual.cornerRadii);
        if (sdf <= 0.0f)
        {
            return static_cast<int32_t>(i);
        }
    }
    return -1;
}

int32_t HitTestRouter::FindNearestWithFlag(const std::vector<LayoutNode>& nodes, int32_t start, uint32_t flag) const noexcept
{
    for (int32_t i = start; i >= 0; i = nodes[static_cast<size_t>(i)].parentIndex)
    {
        if (nodes[static_cast<size_t>(i)].interactiveFlags & flag)
        {
            return i;
        }
    }
    return -1;
}

bool HitTestRouter::IsAncestorOrSelf(const std::vector<LayoutNode>& nodes, int32_t ancestor, int32_t node) const noexcept
{
    if (ancestor < 0)
    {
        return false;
    }
    for (int32_t i = node; i >= 0; i = nodes[static_cast<size_t>(i)].parentIndex)
    {
        if (i == ancestor)
        {
            return true;
        }
    }
    return false;
}

void HitTestRouter::Emit(
    const std::vector<LayoutNode>& nodes,
    uint32_t eventType,
    int32_t targetIndex,
    float mouseX,
    float mouseY,
    float deltaX,
    float deltaY) noexcept
{
    if (targetIndex < 0)
    {
        return;
    }

    const uint32_t targetId = nodes[static_cast<size_t>(targetIndex)].nodeId;
    bool isTarget = true;

    for (int32_t i = targetIndex; i >= 0; i = nodes[static_cast<size_t>(i)].parentIndex)
    {
        const LayoutNode& n = nodes[static_cast<size_t>(i)];

        // 纯布局容器 (interactiveFlags == 0) 对事件透明，不接收也不截断冒泡
        if (n.interactiveFlags == LG_INTERACTIVE_NONE && !isTarget)
        {
            continue;
        }

        if (m_eventCount < m_maxEvents && m_outEvents)
        {
            LGEventRecord& rec = m_outEvents[m_eventCount];
            rec.eventType      = eventType;
            rec.targetNodeId   = targetId;
            rec.currentNodeId  = n.nodeId;
            rec.bubblingPhase  = isTarget ? LG_PHASE_TARGET : LG_PHASE_BUBBLING;
            rec.localX         = mouseX - n.absX;
            rec.localY         = mouseY - n.absY;
            rec.deltaX         = deltaX;
            rec.deltaY         = deltaY;
        }
        ++m_eventCount;
        isTarget = false;

        if (n.interactiveFlags & LG_INTERACTIVE_STOP_PROPAGATION)
        {
            break;
        }
    }
}

void HitTestRouter::Process(
    const std::vector<LayoutNode>& nodes,
    const LGInputState& input,
    LGEventRecord* outEvents,
    uint32_t maxEvents,
    RouterFrameOutput& out) noexcept
{
    out          = RouterFrameOutput{};
    m_outEvents  = outEvents;
    m_maxEvents  = maxEvents;
    m_eventCount = 0;

    m_stateFlags.assign(nodes.size(), LG_NODE_STATE_NONE);

    const float mx = input.mouseX;
    const float my = input.mouseY;

    // 1. 精确 SDF 命中 (其他原生 ImGui 窗口捕获鼠标时不参与悬停)
    const int32_t hitIndex = (input.externalMouseCaptured == 0) ? HitTest(nodes, mx, my) : -1;
    const uint32_t hitId   = (hitIndex >= 0) ? nodes[static_cast<size_t>(hitIndex)].nodeId : 0;

    // 2. 悬停进入事件 (仅在目标变化时触发，并沿父链冒泡)
    if (hitId != 0 && hitId != m_prevHoverId)
    {
        Emit(nodes, LG_EVENT_HOVER, hitIndex, mx, my, 0.0f, 0.0f);
    }
    m_prevHoverId = hitId;

    // 3. 指针按下：锁定按下目标与捕获节点 (最近的 DRAGGABLE，其次 CLICKABLE)
    if (input.mouseClicked[0] != 0 && hitIndex >= 0)
    {
        Emit(nodes, LG_EVENT_POINTER_DOWN, hitIndex, mx, my, 0.0f, 0.0f);

        // 捕获节点 = 命中链上第一个可交互 (CLICKABLE / DRAGGABLE) 的节点：
        // 标题栏内的按钮自行捕获点击，不会误触发外层可拖拽标题栏的窗口移动
        const int32_t capture = FindNearestWithFlag(nodes, hitIndex, LG_INTERACTIVE_DRAGGABLE | LG_INTERACTIVE_CLICKABLE);

        m_pressTargetId = hitId;
        m_captureId     = (capture >= 0) ? nodes[static_cast<size_t>(capture)].nodeId : 0;
        m_lastMouseX    = mx;
        m_lastMouseY    = my;
    }

    int32_t captureIndex = FindIndexById(nodes, m_captureId);
    if (m_captureId != 0 && captureIndex < 0)
    {
        // 被捕获节点已从 UI 树中移除 (例如切换页签)，安全释放捕获
        m_captureId     = 0;
        m_pressTargetId = 0;
    }

    // 4. 拖拽：捕获期间即使光标滑出节点边界也持续回传增量，杜绝误转游戏镜头
    if (captureIndex >= 0 && input.mouseDown[0] != 0)
    {
        const float dx = mx - m_lastMouseX;
        const float dy = my - m_lastMouseY;
        if ((nodes[static_cast<size_t>(captureIndex)].interactiveFlags & LG_INTERACTIVE_DRAGGABLE) &&
            (dx != 0.0f || dy != 0.0f))
        {
            Emit(nodes, LG_EVENT_DRAG, captureIndex, mx, my, dx, dy);
            out.dragDeltaX = dx;
            out.dragDeltaY = dy;
        }
        m_lastMouseX = mx;
        m_lastMouseY = my;
    }

    // 5. 抬起 + 点击判定 (抬起时光标仍位于按下目标或捕获节点子树内才视为点击)
    if (m_pressTargetId != 0 && (input.mouseReleased[0] != 0 || input.mouseDown[0] == 0))
    {
        const int32_t pressIndex = FindIndexById(nodes, m_pressTargetId);

        if (input.mouseReleased[0] != 0 && pressIndex >= 0)
        {
            Emit(nodes, LG_EVENT_POINTER_UP, pressIndex, mx, my, 0.0f, 0.0f);

            int32_t clickTarget = -1;
            if (hitIndex >= 0 && hitIndex == pressIndex)
            {
                clickTarget = pressIndex;
            }
            else if (hitIndex >= 0 && captureIndex >= 0 && IsAncestorOrSelf(nodes, captureIndex, hitIndex))
            {
                clickTarget = captureIndex;
            }

            if (clickTarget >= 0)
            {
                Emit(nodes, LG_EVENT_CLICK, clickTarget, mx, my, 0.0f, 0.0f);
                const int32_t clickable = FindNearestWithFlag(nodes, clickTarget, LG_INTERACTIVE_CLICKABLE);
                out.clickedId = (clickable >= 0) ? nodes[static_cast<size_t>(clickable)].nodeId : 0;
            }
        }

        m_pressTargetId = 0;
        m_captureId     = 0;
        captureIndex    = -1;
    }

    // 6. 滚轮事件冒泡 (便于外层滚动容器接收内层未消费的滚动)
    if (hitIndex >= 0 && (input.mouseWheel != 0.0f || input.mouseWheelH != 0.0f))
    {
        Emit(nodes, LG_EVENT_WHEEL, hitIndex, mx, my, input.mouseWheelH, input.mouseWheel);
    }

    // 7. 计算每节点视觉状态位：直接悬停 / 子树悬停冒泡 / 激活捕获
    if (hitIndex >= 0)
    {
        m_stateFlags[static_cast<size_t>(hitIndex)] |= LG_NODE_STATE_DIRECT_HOVER;
        for (int32_t i = nodes[static_cast<size_t>(hitIndex)].parentIndex; i >= 0; i = nodes[static_cast<size_t>(i)].parentIndex)
        {
            m_stateFlags[static_cast<size_t>(i)] |= LG_NODE_STATE_SUBTREE_HOVER;
        }
    }
    if (captureIndex >= 0)
    {
        m_stateFlags[static_cast<size_t>(captureIndex)] |= LG_NODE_STATE_ACTIVE;
    }

    // 8. 输入穿透仲裁：命中链上存在 BLOCK_MOUSE 节点，或正处于指针捕获状态时拦截游戏鼠标
    bool block = (captureIndex >= 0);
    if (!block && hitIndex >= 0)
    {
        block = FindNearestWithFlag(nodes, hitIndex, LG_INTERACTIVE_BLOCK_MOUSE) >= 0;
    }

    out.hoveredId         = hitId;
    out.activeId          = m_captureId;
    out.wantsCaptureMouse = block;
    out.eventCount        = m_eventCount;

    m_outEvents = nullptr;
    m_maxEvents = 0;
}

} // namespace lg::layout
