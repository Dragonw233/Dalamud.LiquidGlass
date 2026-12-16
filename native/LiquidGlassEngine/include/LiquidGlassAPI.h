#pragma once

#include <stdint.h>

#if !defined(_WIN64)
    #error "LiquidGlassEngine strictly requires x64 (_WIN64) compilation."
#endif

#if defined(LIQUIDGLASS_EXPORTS)
    #define LG_API extern "C" __declspec(dllexport)
#else
    #define LG_API extern "C" __declspec(dllimport)
#endif

#define LG_ABI_VERSION      0x00040000u
#define LG_CMD_BUFFER_MAGIC 0x4C474342u // 'LGCB'

enum LGResult : int32_t
{
    LG_OK                     = 0,
    LG_ERR_INVALID_ARG        = -1,
    LG_ERR_ABI_MISMATCH       = -2,
    LG_ERR_DEVICE_QUERY       = -3,
    LG_ERR_SHADER_COMPILE     = -4,
    LG_ERR_RESOURCE_CREATION  = -5,
    LG_ERR_NOT_INITIALIZED    = -6,
    LG_ERR_MALFORMED_CMD_BUF  = -7,
    LG_ERR_INTERNAL_EXCEPTION = -99
};

enum LGInteractiveFlags : uint32_t
{
    LG_INTERACTIVE_NONE             = 0u,
    LG_INTERACTIVE_BLOCK_MOUSE      = 1u << 0,
    LG_INTERACTIVE_CLICKABLE        = 1u << 1,
    LG_INTERACTIVE_DRAGGABLE        = 1u << 2,
    LG_INTERACTIVE_HOVERABLE        = 1u << 3,
    LG_INTERACTIVE_STOP_PROPAGATION = 1u << 4,
    LG_INTERACTIVE_CLIP_CHILDREN    = 1u << 5
};

// [阶段 4] 根窗口与节点物理弹簧动画标记位 (编码于 LGCmdHeader.flags)
enum LGRootFlags : uint16_t
{
    LG_ROOT_FLAG_NONE        = 0u,
    LG_ROOT_FLAG_SPRING_DRAG = 1u << 0 // 开启窗口拖拽 Q 弹胡克弹簧跟随与急停回弹
};

enum LGNodeAnimFlags : uint16_t
{
    LG_ANIM_NONE          = 0u,
    LG_ANIM_SPRING_SCALE  = 1u << 0, // 悬停轻浮放大 (1.045x) + 按下蓄力微缩 (0.94x) + 释放 Q 弹回弹
    LG_ANIM_SPRING_LAYOUT = 1u << 1, // Flexbox 排版坐标与宽高变化时自动弹簧平滑过渡
    LG_ANIM_SPRING_OPACITY = 1u << 2 // 节点首次挂载时柔和弹簧渐显
};

enum LGFlexDirection : uint8_t
{
    LG_FLEX_DIR_COLUMN         = 0,
    LG_FLEX_DIR_COLUMN_REVERSE = 1,
    LG_FLEX_DIR_ROW            = 2,
    LG_FLEX_DIR_ROW_REVERSE    = 3
};

enum LGJustify : uint8_t
{
    LG_JUSTIFY_FLEX_START    = 0,
    LG_JUSTIFY_CENTER        = 1,
    LG_JUSTIFY_FLEX_END      = 2,
    LG_JUSTIFY_SPACE_BETWEEN = 3,
    LG_JUSTIFY_SPACE_AROUND  = 4,
    LG_JUSTIFY_SPACE_EVENLY  = 5
};

enum LGAlign : uint8_t
{
    LG_ALIGN_AUTO          = 0,
    LG_ALIGN_FLEX_START    = 1,
    LG_ALIGN_CENTER        = 2,
    LG_ALIGN_FLEX_END      = 3,
    LG_ALIGN_STRETCH       = 4,
    LG_ALIGN_BASELINE      = 5,
    LG_ALIGN_SPACE_BETWEEN = 6,
    LG_ALIGN_SPACE_AROUND  = 7
};

enum LGWrap : uint8_t
{
    LG_WRAP_NO_WRAP      = 0,
    LG_WRAP_WRAP         = 1,
    LG_WRAP_WRAP_REVERSE = 2
};

enum LGPositionType : uint8_t
{
    LG_POSITION_RELATIVE = 0,
    LG_POSITION_ABSOLUTE = 1
};

enum LGSizeUnit : uint8_t
{
    LG_UNIT_AUTO    = 0,
    LG_UNIT_POINT   = 1,
    LG_UNIT_PERCENT = 2
};

enum LGPosEdgeMask : uint8_t
{
    LG_POS_EDGE_NONE   = 0,
    LG_POS_EDGE_LEFT   = 1 << 0,
    LG_POS_EDGE_TOP    = 1 << 1,
    LG_POS_EDGE_RIGHT  = 1 << 2,
    LG_POS_EDGE_BOTTOM = 1 << 3
};

enum LGTextAlign : uint8_t
{
    LG_TEXT_ALIGN_LEFT   = 0,
    LG_TEXT_ALIGN_CENTER = 1,
    LG_TEXT_ALIGN_RIGHT  = 2
};

enum LGFontWeight : uint8_t
{
    LG_FONT_WEIGHT_REGULAR  = 0,
    LG_FONT_WEIGHT_SEMIBOLD = 1
};

enum LGOpcode : uint16_t
{
    LG_OP_NOP               = 0,
    LG_OP_BEGIN_ROOT        = 1,
    LG_OP_END_ROOT          = 2,
    LG_OP_BEGIN_NODE        = 10,
    LG_OP_END_NODE          = 11,
    LG_OP_SET_GLOBAL_BLUR   = 20,
    LG_OP_SET_SPRING_CONFIG = 21,
    LG_OP_TEXT              = 30
};

enum LGEventType : uint32_t
{
    LG_EVENT_NONE         = 0,
    LG_EVENT_HOVER        = 1,
    LG_EVENT_POINTER_DOWN = 2,
    LG_EVENT_POINTER_UP   = 3,
    LG_EVENT_CLICK        = 4,
    LG_EVENT_DRAG         = 5,
    LG_EVENT_WHEEL        = 6
};

enum LGBubblingPhase : uint32_t
{
    LG_PHASE_TARGET   = 0,
    LG_PHASE_BUBBLING = 1
};

enum LGComputedNodeStateFlags : uint32_t
{
    LG_NODE_STATE_NONE          = 0u,
    LG_NODE_STATE_DIRECT_HOVER  = 1u << 0,
    LG_NODE_STATE_SUBTREE_HOVER = 1u << 1,
    LG_NODE_STATE_ACTIVE        = 1u << 2
};

#pragma pack(push, 8)

struct LGVec4
{
    float x;
    float y;
    float z;
    float w;
};

struct LGColor
{
    float r;
    float g;
    float b;
    float a;
};

struct LGInitDesc
{
    void*    d3d11Device;
    void*    dxgiSwapChain;
    void*    gameWindowHwnd;
    uint32_t abiVersion;
    uint32_t flags;
};

struct LGInputState
{
    float   displayWidth;
    float   displayHeight;
    float   deltaTime;
    float   mouseX;
    float   mouseY;
    float   mouseWheel;
    float   mouseWheelH;
    uint8_t mouseDown[5];
    uint8_t mouseClicked[5];
    uint8_t mouseReleased[5];
    uint8_t externalMouseCaptured;
    uint8_t externalKeyboardCaptured;
    uint8_t _reserved[3];
};

struct LGSdfRectPrimitive
{
    uint32_t elementId;
    uint32_t interactiveFlags;
    float    x;
    float    y;
    float    width;
    float    height;
    float    borderThickness;
    float    shadowSoftness;
    float    shadowOffsetX;
    float    shadowOffsetY;
    float    _pad0[2];
    LGVec4   cornerRadii;
    LGColor  fillColorTop;
    LGColor  fillColorBottom;
    LGColor  borderColor;
    LGColor  shadowColor;
};

struct LGGlassOptics
{
    float glassOpacity;
    float blurAmount;
    float refractionStrength;
    float bevelWidth;
    float chromaticDispersion;
    float specularIntensity;
    float vibrancy;
    float noiseIntensity;
};

struct LGGlassRectPrimitive
{
    LGSdfRectPrimitive sdf;
    LGGlassOptics      optics;
};

struct LGFlexStyle
{
    uint8_t flexDirection;
    uint8_t justifyContent;
    uint8_t alignItems;
    uint8_t alignSelf;
    uint8_t alignContent;
    uint8_t flexWrap;
    uint8_t positionType;
    uint8_t _pad0;

    uint8_t widthUnit;
    uint8_t heightUnit;
    uint8_t minWidthUnit;
    uint8_t minHeightUnit;
    uint8_t maxWidthUnit;
    uint8_t maxHeightUnit;
    uint8_t posEdgeMask;
    uint8_t _pad1;

    float width;
    float height;
    float minWidth;
    float minHeight;
    float maxWidth;
    float maxHeight;

    float flexGrow;
    float flexShrink;
    float flexBasis;
    float aspectRatio;

    float gapColumn;
    float gapRow;

    float paddingLeft;
    float paddingTop;
    float paddingRight;
    float paddingBottom;

    float marginLeft;
    float marginTop;
    float marginRight;
    float marginBottom;

    float posLeft;
    float posTop;
    float posRight;
    float posBottom;
};

struct LGVisualStyle
{
    uint32_t drawSurface;
    float    borderThickness;
    float    shadowSoftness;
    float    shadowOffsetX;
    float    shadowOffsetY;
    float    _pad0[3];

    LGVec4        cornerRadii;
    LGColor       fillColorTop;
    LGColor       fillColorBottom;
    LGColor       borderColor;
    LGColor       shadowColor;
    LGGlassOptics optics;
};

struct LGCommandBufferHeader
{
    uint32_t magic;
    uint32_t version;
    uint32_t commandCount;
    uint32_t totalByteSize;
};

struct LGCmdHeader
{
    uint16_t opcode;
    uint16_t flags;
    uint32_t byteSize;
};

struct LGCmdBeginRoot
{
    LGCmdHeader header;
    uint32_t    rootId;
    uint32_t    useViewportSize;
    float       originX;
    float       originY;
    float       availWidth;
    float       availHeight;
};

struct LGCmdBeginNode
{
    LGCmdHeader   header;
    uint32_t      nodeId;
    uint32_t      interactiveFlags;
    LGFlexStyle   layout;
    LGVisualStyle visual;
};

struct LGCmdSetGlobalBlur
{
    LGCmdHeader header;
    float       radiusMultiplier;
    float       _pad0;
};

// [阶段 4] 全局物理弹簧手感参数包 (32 Bytes)
struct LGCmdSetSpringConfig
{
    LGCmdHeader header;
    float       windowDragOmega;
    float       windowDragZeta;
    float       scaleOmega;
    float       scaleZeta;
    float       layoutOmega;
    float       layoutZeta;
};

// [阶段 4] 原生 DirectWrite UTF-8 文本叶子节点指令头 (固定头 40 Bytes + 紧随其后的 UTF-8 字节流，按 8 字节对齐补齐)
struct LGCmdText
{
    LGCmdHeader header;
    uint32_t    nodeId;
    float       fontSizePx;
    uint8_t     fontWeight;
    uint8_t     textAlign;
    uint8_t     wrapText;
    uint8_t     _pad0;
    uint32_t    utf8ByteLength;
    LGColor     color;
};

struct LGEventRecord
{
    uint32_t eventType;
    uint32_t targetNodeId;
    uint32_t currentNodeId;
    uint32_t bubblingPhase;
    float    localX;
    float    localY;
    float    deltaX;
    float    deltaY;
};

struct LGComputedNodeLayout
{
    uint32_t nodeId;
    uint32_t stateFlags;
    float    x;
    float    y;
    float    width;
    float    height;
};

struct LGFrameResult
{
    uint8_t  wantsCaptureMouse;
    uint8_t  wantsCaptureKeyboard;
    uint8_t  _pad0[2];
    uint32_t hoveredElementId;
    uint32_t activeElementId;
    uint32_t clickedElementId;
    float    dragDeltaX;
    float    dragDeltaY;
    uint32_t drawCallCount;
    uint32_t primitiveCount;
    uint32_t blurPassCount;
    uint32_t layoutNodeCount;
    uint32_t eventCount;
    uint32_t computedLayoutCount;
    uint32_t glyphCount;
    uint32_t activeSpringCount;
};

#pragma pack(pop)

#ifdef __cplusplus
static_assert(sizeof(void*) == 8, "x64 pointer size check failed.");
static_assert(sizeof(LGVec4) == 16, "LGVec4 size mismatch.");
static_assert(sizeof(LGColor) == 16, "LGColor size mismatch.");
static_assert(sizeof(LGInitDesc) == 32, "LGInitDesc size mismatch.");
static_assert(sizeof(LGInputState) == 48, "LGInputState size mismatch.");
static_assert(sizeof(LGSdfRectPrimitive) == 128, "LGSdfRectPrimitive size mismatch.");
static_assert(sizeof(LGGlassOptics) == 32, "LGGlassOptics size mismatch.");
static_assert(sizeof(LGGlassRectPrimitive) == 160, "LGGlassRectPrimitive size mismatch.");
static_assert(sizeof(LGFlexStyle) == 112, "LGFlexStyle size mismatch.");
static_assert(sizeof(LGVisualStyle) == 144, "LGVisualStyle size mismatch.");
static_assert(sizeof(LGCommandBufferHeader) == 16, "LGCommandBufferHeader size mismatch.");
static_assert(sizeof(LGCmdHeader) == 8, "LGCmdHeader size mismatch.");
static_assert(sizeof(LGCmdBeginRoot) == 32, "LGCmdBeginRoot size mismatch.");
static_assert(sizeof(LGCmdBeginNode) == 272, "LGCmdBeginNode size mismatch.");
static_assert(sizeof(LGCmdSetGlobalBlur) == 16, "LGCmdSetGlobalBlur size mismatch.");
static_assert(sizeof(LGCmdSetSpringConfig) == 32, "LGCmdSetSpringConfig size mismatch.");
static_assert(sizeof(LGCmdText) == 40, "LGCmdText size mismatch.");
static_assert(sizeof(LGEventRecord) == 32, "LGEventRecord size mismatch.");
static_assert(sizeof(LGComputedNodeLayout) == 24, "LGComputedNodeLayout size mismatch.");
static_assert(sizeof(LGFrameResult) == 56, "LGFrameResult size mismatch.");
#endif

// ============================================================================
// C ABI 导出函数
// ============================================================================

LG_API int32_t LG_Initialize(const LGInitDesc* desc);
LG_API void    LG_Shutdown(void);
LG_API void    LG_OnBeforeResize(void);

// 动态设置系统本地中文字体族名称 (UTF-16，例如 L"Microsoft YaHei UI" / L"Source Han Sans SC")
LG_API int32_t LG_SetFontFamily(const wchar_t* familyNameUtf16);

// [阶段 4 主入口] 单次跨语言调用完成：指令流解析 -> DirectWrite 中文度量 & Yoga 排版 -> 物理弹簧求解 -> 事件冒泡 -> 模糊 & 液态玻璃 & 中文图集合批渲染
LG_API int32_t LG_ExecuteCommandBuffer(
    const LGInputState*   input,
    const uint8_t*        commandBuffer,
    uint32_t              commandBufferBytes,
    LGEventRecord*        outEvents,
    uint32_t              maxEvents,
    LGComputedNodeLayout* outLayouts,
    uint32_t              maxLayouts,
    LGFrameResult*        outResult);

LG_API void    LG_SetGlobalBlurRadius(float radiusMultiplier);
LG_API void    LG_BeginFrame(const LGInputState* input);
LG_API void    LG_SubmitSdfRect(const LGSdfRectPrimitive* primitive);
LG_API void    LG_SubmitGlassRect(const LGGlassRectPrimitive* primitive);
LG_API int32_t LG_EndFrame(LGFrameResult* outResult);

LG_API int32_t     LG_IsInitialized(void);
LG_API const char* LG_GetLastError(void);
