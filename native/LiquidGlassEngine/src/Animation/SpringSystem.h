#pragma once

#include "LiquidGlassAPI.h"
#include <cstdint>
#include <unordered_map>

namespace lg::anim {

// 精确解析解二阶阻尼弹簧振子 (Exact Analytical Damped Harmonic Oscillator)
// 对任意帧率 (30Hz / 60Hz / 144Hz / 240Hz) 及卡顿大 dt 均无条件数值稳定、轨迹严格一致。
struct Spring1D
{
    float value       = 0.0f;
    float velocity    = 0.0f;
    bool  initialized = false;

    void Snap(float v) noexcept
    {
        value       = v;
        velocity    = 0.0f;
        initialized = true;
    }

    // omega0: 固有角频率 rad/s (越大响应越快，推荐 22 ~ 34)
    // zeta:   阻尼比 (0.50 ~ 0.68 呈现 Q 弹过冲回弹感；1.0 为临界阻尼无过冲)
    float Step(float target, float dt, float omega0, float zeta) noexcept;
};

struct RootSpringState
{
    Spring1D posX;
    Spring1D posY;
    uint64_t lastSeenFrame = 0;
};

struct NodeSpringState
{
    Spring1D localX;
    Spring1D localY;
    Spring1D width;
    Spring1D height;
    Spring1D scale;
    Spring1D opacity;
    Spring1D hoverGlow;
    uint64_t lastSeenFrame = 0;
};

struct SpringConfig
{
    // 窗口拖拽 Q 弹参数：适度欠阻尼 (zeta = 0.58) 营造灵动果冻跟随与急停微回弹手感
    float windowDragOmega = 26.0f;
    float windowDragZeta  = 0.58f;

    // 按钮悬停/按压缩放弹簧：清脆高回弹 (zeta = 0.48)
    float scaleOmega      = 32.0f;
    float scaleZeta       = 0.48f;

    // Flexbox 自动重排位置与尺寸过渡弹簧
    float layoutOmega     = 24.0f;
    float layoutZeta      = 0.66f;
};

class SpringSystem final
{
public:
    SpringSystem();

    void Reset() noexcept;
    void SetConfig(const SpringConfig& cfg) noexcept { m_cfg = cfg; }
    const SpringConfig& GetConfig() const noexcept { return m_cfg; }

    void BeginFrame(float dt) noexcept;
    void EndFrameCleanup() noexcept;

    // 计算根窗口的 Q 弹物理坐标及运动惯性微形变比例 (outScaleX, outScaleY)
    void EvaluateRoot(
        uint32_t rootId,
        bool enableSpringDrag,
        float targetX,
        float targetY,
        float& outX,
        float& outY,
        float& outVelX,
        float& outVelY) noexcept;

    // 计算节点局部弹簧布局、悬停按压 Q 弹缩放与渐显透明度
    void EvaluateNode(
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
        float& outHoverGlow) noexcept;

    uint32_t GetActiveSpringCount() const noexcept
    {
        return static_cast<uint32_t>(m_rootStates.size() + m_nodeStates.size());
    }

private:
    SpringConfig m_cfg{};
    float        m_dt           = 1.0f / 60.0f;
    uint64_t     m_frameCounter = 0;

    std::unordered_map<uint32_t, RootSpringState> m_rootStates;
    std::unordered_map<uint32_t, NodeSpringState> m_nodeStates;
};

} // namespace lg::anim
