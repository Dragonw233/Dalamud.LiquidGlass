using System;
using System.Runtime.InteropServices;

namespace Dalamud.LiquidGlass.Interop;

public enum LGFlexDirection : byte { Column = 0, ColumnReverse = 1, Row = 2, RowReverse = 3 }

public enum LGJustify : byte { FlexStart = 0, Center = 1, FlexEnd = 2, SpaceBetween = 3, SpaceAround = 4, SpaceEvenly = 5 }

public enum LGAlign : byte { Auto = 0, FlexStart = 1, Center = 2, FlexEnd = 3, Stretch = 4, Baseline = 5, SpaceBetween = 6, SpaceAround = 7 }

public enum LGWrap : byte { NoWrap = 0, Wrap = 1, WrapReverse = 2 }

public enum LGPositionType : byte { Relative = 0, Absolute = 1 }

public enum LGSizeUnit : byte { Auto = 0, Point = 1, Percent = 2 }

[Flags]
public enum LGPosEdge : byte { None = 0, Left = 1, Top = 2, Right = 4, Bottom = 8 }

public enum LGTextAlign : byte { Left = 0, Center = 1, Right = 2 }

public enum LGFontWeight : byte { Regular = 0, SemiBold = 1 }

public enum LGOpcode : ushort
{
    Nop             = 0,
    BeginRoot       = 1,
    EndRoot         = 2,
    BeginNode       = 10,
    EndNode         = 11,
    SetGlobalBlur   = 20,
    SetSpringConfig = 21,
    Text            = 30,
}

public enum LGEventType : uint { None = 0, Hover = 1, PointerDown = 2, PointerUp = 3, Click = 4, Drag = 5, Wheel = 6 }

public enum LGBubblingPhase : uint { Target = 0, Bubbling = 1 }

[Flags]
public enum LGNodeState : uint { None = 0, DirectHover = 1, SubtreeHover = 2, Active = 4 }

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGFlexStyle
{
    public LGFlexDirection FlexDirection;
    public LGJustify JustifyContent;
    public LGAlign AlignItemsValue;
    public LGAlign AlignSelfValue;
    public LGAlign AlignContentValue;
    public LGWrap FlexWrap;
    public LGPositionType PositionType;
    public byte Pad0;

    public LGSizeUnit WidthUnit;
    public LGSizeUnit HeightUnit;
    public LGSizeUnit MinWidthUnit;
    public LGSizeUnit MinHeightUnit;
    public LGSizeUnit MaxWidthUnit;
    public LGSizeUnit MaxHeightUnit;
    public LGPosEdge PosEdgeMask;
    public byte Pad1;

    public float WidthValue;
    public float HeightValue;
    public float MinWidthValue;
    public float MinHeightValue;
    public float MaxWidthValue;
    public float MaxHeightValue;

    public float FlexGrow;
    public float FlexShrink;
    public float FlexBasis;
    public float AspectRatio;

    public float GapColumn;
    public float GapRow;

    public float PaddingLeft;
    public float PaddingTop;
    public float PaddingRight;
    public float PaddingBottom;

    public float MarginLeft;
    public float MarginTop;
    public float MarginRight;
    public float MarginBottom;

    public float PosLeft;
    public float PosTop;
    public float PosRight;
    public float PosBottom;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public unsafe struct LGVisualStyle
{
    public uint DrawSurface;
    public float BorderThickness;
    public float ShadowSoftness;
    public float ShadowOffsetX;
    public float ShadowOffsetY;
    public fixed float Pad0[3];

    public LGVec4 CornerRadii;
    public LGColor FillColorTop;
    public LGColor FillColorBottom;
    public LGColor BorderColor;
    public LGColor ShadowColor;
    public LGGlassOptics Optics;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGCommandBufferHeader
{
    public uint Magic;
    public uint Version;
    public uint CommandCount;
    public uint TotalByteSize;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGCmdHeader
{
    public LGOpcode Opcode;
    public ushort Flags;
    public uint ByteSize;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGCmdBeginRoot
{
    public LGCmdHeader Header;
    public uint RootId;
    public uint UseViewportSize;
    public float OriginX;
    public float OriginY;
    public float AvailWidth;
    public float AvailHeight;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGCmdBeginNode
{
    public LGCmdHeader Header;
    public uint NodeId;
    public LGInteractiveFlags InteractiveFlags;
    public LGFlexStyle Layout;
    public LGVisualStyle Visual;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGCmdSetGlobalBlur
{
    public LGCmdHeader Header;
    public float RadiusMultiplier;
    public float Pad0;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGCmdSetSpringConfig
{
    public LGCmdHeader Header;
    public float WindowDragOmega;
    public float WindowDragZeta;
    public float ScaleOmega;
    public float ScaleZeta;
    public float LayoutOmega;
    public float LayoutZeta;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGCmdText
{
    public LGCmdHeader Header;
    public uint NodeId;
    public float FontSizePx;
    public LGFontWeight FontWeight;
    public LGTextAlign TextAlign;
    public byte WrapText;
    public byte Pad0;
    public uint Utf8ByteLength;
    public LGColor Color;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGEventRecord
{
    public LGEventType EventType;
    public uint TargetNodeId;
    public uint CurrentNodeId;
    public LGBubblingPhase BubblingPhase;
    public float LocalX;
    public float LocalY;
    public float DeltaX;
    public float DeltaY;
}

[StructLayout(LayoutKind.Sequential, Pack = 8)]
public struct LGComputedNodeLayout
{
    public uint NodeId;
    public LGNodeState StateFlags;
    public float X;
    public float Y;
    public float Width;
    public float Height;

    public readonly bool IsHovered => (StateFlags & (LGNodeState.DirectHover | LGNodeState.SubtreeHover)) != 0;
    public readonly bool IsDirectHover => (StateFlags & LGNodeState.DirectHover) != 0;
    public readonly bool IsActive => (StateFlags & LGNodeState.Active) != 0;
}
