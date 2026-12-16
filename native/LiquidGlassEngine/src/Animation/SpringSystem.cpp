#include "Animation/SpringSystem.h"

#include <algorithm>
#include <cmath>

namespace lg::anim {

float Spring1D::Step(float target, float dt, float omega0, float zeta) noexcept
{
    if (!initialized || !std::isfinite(value) || !std::isfinite(velocity))
    {
        Snap(target);
        return value;
    }

    if (dt <= 1e-6f)
    {
        return value;
    }

    // 限制单步最大积分时长，避免游戏切后台恢复时大 dt 产生跳变
    const float clampedDt = std::min(dt, 0.08f);
    const float w0        = std::max(omega0, 0.5f);
    const float z         = std::clamp(zeta, 0.05f, 4.0f);

    const float dx = value - target;
    if (std::abs(dx) < 0.01f && std::abs(velocity) < 0.05f)
    {
        value    = target;
        velocity = 0.0f;
        return value;
    }

    if (z < 0.999f)
    {
        // 欠阻尼解析解 (0 < zeta < 1)：产生真实物理胡克弹簧 Q 弹回弹过冲曲线
        const float wd      = w0 * std::sqrt(1.0f - z * z);
        const float decay   = std::exp(-z * w0 * clampedDt);
        const float cosTerm = std::cos(wd * clampedDt);
        const float sinTerm = std::sin(wd * clampedDt);

        const float c1 = dx;
        const float c2 = (velocity + z * w0 * dx) / wd;

        value    = target + decay * (c1 * cosTerm + c2 * sinTerm);
        velocity = decay * ((c2 * wd - c1 * z * w0) * cosTerm - (c1 * wd + c2 * z * w0) * sinTerm);
    }
    else
    {
        // 临界阻尼近似解析解 (zeta >= 1)：快速收敛无过冲
        const float decay = std::exp(-w0 * clampedDt);
        const float c1    = dx;
        const float c2    = velocity + w0 * dx;

        value    = target + decay * (c1 + c2 * clampedDt);
        velocity = decay * (velocity - c2 * w0 * clampedDt);
    }

    return value;
}

SpringSystem::SpringSystem()
{
    m_rootStates.reserve(16);
    m_nodeStates.reserve(512);
}

void SpringSystem::Reset() noexcept
{
    m_rootStates.clear();
    m_nodeStates.clear();
    m_frameCounter = 0;
}

void SpringSystem::BeginFrame(float dt) noexcept
{
    m_dt = (dt > 0.00005f && dt < 0.5f) ? dt : (1.0f / 60.0f);
    ++m_frameCounter;
}

void SpringSystem::EndFrameCleanup() noexcept
{
    // 定期淘汰超过 120 帧未出现的动态销毁节点，防止哈希表无限增长
    if ((m_frameCounter & 63ull) != 0ull)
    {
        return;
    }

    for (auto it = m_rootStates.begin(); it != m_rootStates.end();)
    {
        if (m_frameCounter - it->second.lastSeenFrame > 120ull)
            it = m_rootStates.erase(it);
        else
            ++it;
    }

    for (auto it = m_nodeStates.begin(); it != m_nodeStates.end();)
    {
        if (m_frameCounter - it->second.lastSeenFrame > 120ull)
            it = m_nodeStates.erase(it);
        else
            ++it;
    }
}

void SpringSystem::EvaluateRoot(
    uint32_t rootId,
    bool enableSpringDrag,
    float targetX,
    float targetY,
    float& outX,
    float& outY,
    float& outVelX,
    float& outVelY) noexcept
{
    if (rootId == 0 || !enableSpringDrag)
    {
        outX    = targetX;
        outY    = targetY;
        outVelX = 0.0f;
        outVelY = 0.0f;
        return;
    }

    auto& st         = m_rootStates[rootId];
    st.lastSeenFrame = m_frameCounter;

    outX    = st.posX.Step(targetX, m_dt, m_cfg.windowDragOmega, m_cfg.windowDragZeta);
    outY    = st.posY.Step(targetY, m_dt, m_cfg.windowDragOmega, m_cfg.windowDragZeta);
    outVelX = st.posX.velocity;
    outVelY = st.posY.velocity;
}

void SpringSystem::EvaluateNode(
    uint32_t nodeId,
    uint32_t animFlags,
    uint32_t stateFlags,
    float targetLocalX,
    float targetLocalY,
    float targetW,
    float targetH,
    float& outLocalX,
    float& outLocalY,
    float& outW,
    float& outH,
    float& outScale,
    float& outOpacity,
    float& outHoverGlow) noexcept
{
    outLocalX    = targetLocalX;
    outLocalY    = targetLocalY;
    outW         = targetW;
    outH         = targetH;
    outScale     = 1.0f;
    outOpacity   = 1.0f;
    outHoverGlow = 0.0f;

    if (nodeId == 0 || animFlags == 0u)
    {
        return;
    }

    auto [it, inserted] = m_nodeStates.try_emplace(nodeId);
    auto& st            = it->second;
    st.lastSeenFrame    = m_frameCounter;

    if (animFlags & (1u << 0)) // LG_ANIM_SPRING_SCALE
    {
        float targetScale = 1.0f;
        if (stateFlags & LG_NODE_STATE_ACTIVE)
            targetScale = 0.94f; // 按下蓄力微缩
        else if (stateFlags & LG_NODE_STATE_DIRECT_HOVER)
            targetScale = 1.045f; // 悬停轻盈浮起

        if (inserted)
            st.scale.Snap(1.0f);

        outScale = st.scale.Step(targetScale, m_dt, m_cfg.scaleOmega, m_cfg.scaleZeta);
    }

    if (animFlags & (1u << 1)) // LG_ANIM_SPRING_LAYOUT
    {
        outLocalX = st.localX.Step(targetLocalX, m_dt, m_cfg.layoutOmega, m_cfg.layoutZeta);
        outLocalY = st.localY.Step(targetLocalY, m_dt, m_cfg.layoutOmega, m_cfg.layoutZeta);
        outW      = std::max(0.0f, st.width.Step(targetW, m_dt, m_cfg.layoutOmega, m_cfg.layoutZeta));
        outH      = std::max(0.0f, st.height.Step(targetH, m_dt, m_cfg.layoutOmega, m_cfg.layoutZeta));
    }

    if (animFlags & (1u << 2)) // LG_ANIM_SPRING_OPACITY
    {
        if (inserted)
        {
            st.opacity.value       = 0.0f;
            st.opacity.velocity    = 0.0f;
            st.opacity.initialized = true;
        }
        outOpacity = std::clamp(st.opacity.Step(1.0f, m_dt, 20.0f, 0.85f), 0.0f, 1.0f);
    }

    const float targetHover = (stateFlags & (LG_NODE_STATE_DIRECT_HOVER | LG_NODE_STATE_SUBTREE_HOVER)) ? 1.0f : 0.0f;
    outHoverGlow            = std::clamp(st.hoverGlow.Step(targetHover, m_dt, 24.0f, 0.90f), 0.0f, 1.0f);
}

} // namespace lg::anim
