using System;
using Dalamud.LiquidGlass.Interop;
using Dalamud.LiquidGlass.Protocol;

namespace Dalamud.LiquidGlass.Declarative;

public enum GlassButtonVariant
{
    Default = 0,
    Primary = 1,
    Success = 2,
    Danger  = 3,
    Ghost   = 4,
}

/// <summary>
/// 声明式 Flexbox 样式工厂（零堆分配值类型链式 API）。
/// </summary>
public static class Flex
{
    public static LGFlexStyle Column() => Base(LGFlexDirection.Column);

    public static LGFlexStyle Row() => Base(LGFlexDirection.Row);

    public static LGFlexStyle Base(LGFlexDirection direction) => new()
    {
        FlexDirection = direction,
        JustifyContent = LGJustify.FlexStart,
        AlignItemsValue = LGAlign.Stretch,
        AlignSelfValue = LGAlign.Auto,
        AlignContentValue = LGAlign.FlexStart,
        FlexWrap = LGWrap.NoWrap,
        PositionType = LGPositionType.Relative,
        FlexGrow = 0f,
        FlexShrink = 1f,
        FlexBasis = -1f,
        AspectRatio = 0f,
    };

    public static LGFlexStyle Size(float width, float height) => Column().Width(width).Height(height);
    public static LGFlexStyle Size(this LGFlexStyle s, float width, float height) => s.Width(width).Height(height);

    public static LGFlexStyle Direction(this LGFlexStyle s, LGFlexDirection d) { s.FlexDirection = d; return s; }
    public static LGFlexStyle Justify(this LGFlexStyle s, LGJustify j) { s.JustifyContent = j; return s; }
    public static LGFlexStyle AlignItems(this LGFlexStyle s, LGAlign a) { s.AlignItemsValue = a; return s; }
    public static LGFlexStyle AlignSelf(this LGFlexStyle s, LGAlign a) { s.AlignSelfValue = a; return s; }
    public static LGFlexStyle AlignContent(this LGFlexStyle s, LGAlign a) { s.AlignContentValue = a; return s; }
    public static LGFlexStyle Wrap(this LGFlexStyle s, LGWrap w = LGWrap.Wrap) { s.FlexWrap = w; return s; }
    public static LGFlexStyle Center(this LGFlexStyle s) { s.JustifyContent = LGJustify.Center; s.AlignItemsValue = LGAlign.Center; return s; }

    public static LGFlexStyle Width(this LGFlexStyle s, float v) { s.WidthValue = v; s.WidthUnit = LGSizeUnit.Point; return s; }
    public static LGFlexStyle Height(this LGFlexStyle s, float v) { s.HeightValue = v; s.HeightUnit = LGSizeUnit.Point; return s; }
    public static LGFlexStyle WidthPercent(this LGFlexStyle s, float v) { s.WidthValue = v; s.WidthUnit = LGSizeUnit.Percent; return s; }
    public static LGFlexStyle HeightPercent(this LGFlexStyle s, float v) { s.HeightValue = v; s.HeightUnit = LGSizeUnit.Percent; return s; }
    public static LGFlexStyle WidthAuto(this LGFlexStyle s) { s.WidthUnit = LGSizeUnit.Auto; return s; }
    public static LGFlexStyle HeightAuto(this LGFlexStyle s) { s.HeightUnit = LGSizeUnit.Auto; return s; }
    public static LGFlexStyle MinWidth(this LGFlexStyle s, float v) { s.MinWidthValue = v; s.MinWidthUnit = LGSizeUnit.Point; return s; }
    public static LGFlexStyle MinHeight(this LGFlexStyle s, float v) { s.MinHeightValue = v; s.MinHeightUnit = LGSizeUnit.Point; return s; }
    public static LGFlexStyle MaxWidth(this LGFlexStyle s, float v) { s.MaxWidthValue = v; s.MaxWidthUnit = LGSizeUnit.Point; return s; }
    public static LGFlexStyle MaxHeight(this LGFlexStyle s, float v) { s.MaxHeightValue = v; s.MaxHeightUnit = LGSizeUnit.Point; return s; }

    public static LGFlexStyle Grow(this LGFlexStyle s, float v = 1f) { s.FlexGrow = v; return s; }
    public static LGFlexStyle Shrink(this LGFlexStyle s, float v = 1f) { s.FlexShrink = v; return s; }
    public static LGFlexStyle Basis(this LGFlexStyle s, float v) { s.FlexBasis = v; return s; }
    public static LGFlexStyle Flex1(this LGFlexStyle s) { s.FlexGrow = 1f; s.FlexShrink = 1f; s.FlexBasis = 0f; return s; }
    public static LGFlexStyle Aspect(this LGFlexStyle s, float ratio) { s.AspectRatio = ratio; return s; }

    public static LGFlexStyle Gap(this LGFlexStyle s, float v) { s.GapColumn = v; s.GapRow = v; return s; }
    public static LGFlexStyle Gap(this LGFlexStyle s, float column, float row) { s.GapColumn = column; s.GapRow = row; return s; }

    public static LGFlexStyle Padding(this LGFlexStyle s, float all) => s.Padding(all, all, all, all);
    public static LGFlexStyle Padding(this LGFlexStyle s, float horizontal, float vertical) => s.Padding(horizontal, vertical, horizontal, vertical);
    public static LGFlexStyle Padding(this LGFlexStyle s, float l, float t, float r, float b)
    {
        s.PaddingLeft = l; s.PaddingTop = t; s.PaddingRight = r; s.PaddingBottom = b;
        return s;
    }

    public static LGFlexStyle Margin(this LGFlexStyle s, float all) => s.Margin(all, all, all, all);
    public static LGFlexStyle Margin(this LGFlexStyle s, float l, float t, float r, float b)
    {
        s.MarginLeft = l; s.MarginTop = t; s.MarginRight = r; s.MarginBottom = b;
        return s;
    }

    public static LGFlexStyle Absolute(this LGFlexStyle s, float left = float.NaN, float top = float.NaN, float right = float.NaN, float bottom = float.NaN)
    {
        s.PositionType = LGPositionType.Absolute;
        s.PosEdgeMask = LGPosEdge.None;
        if (!float.IsNaN(left))   { s.PosLeft = left;     s.PosEdgeMask |= LGPosEdge.Left; }
        if (!float.IsNaN(top))    { s.PosTop = top;       s.PosEdgeMask |= LGPosEdge.Top; }
        if (!float.IsNaN(right))  { s.PosRight = right;   s.PosEdgeMask |= LGPosEdge.Right; }
        if (!float.IsNaN(bottom)) { s.PosBottom = bottom; s.PosEdgeMask |= LGPosEdge.Bottom; }
        return s;
    }
}

public static class Visual
{
    public static LGVisualStyle None => default;

    public static LGVisualStyle Solid(LGColor top, LGColor bottom, float radius, float border = 0f, LGColor borderColor = default) => new()
    {
        DrawSurface = 1,
        CornerRadii = new LGVec4(radius),
        FillColorTop = top,
        FillColorBottom = bottom,
        BorderThickness = border,
        BorderColor = borderColor,
    };

    public static LGVisualStyle Glass(
        LGColor tintTop,
        LGColor tintBottom,
        float radius,
        in LGGlassOptics optics,
        float border = 1.2f,
        LGColor borderColor = default) => new()
    {
        DrawSurface = 1,
        CornerRadii = new LGVec4(radius),
        FillColorTop = tintTop,
        FillColorBottom = tintBottom,
        BorderThickness = border,
        BorderColor = borderColor.A > 0 ? borderColor : new LGColor(1f, 1f, 1f, 0.6f),
        Optics = optics,
    };

    public static LGVisualStyle WithShadow(this LGVisualStyle v, float softness, float offsetY, LGColor color)
    {
        v.ShadowSoftness = softness;
        v.ShadowOffsetY = offsetY;
        v.ShadowColor = color;
        return v;
    }

    public static LGVisualStyle WithRadii(this LGVisualStyle v, float tl, float tr, float br, float bl)
    {
        v.CornerRadii = new LGVec4(tl, tr, br, bl);
        return v;
    }
}

public static class UiTree
{
    public readonly ref struct NodeScope
    {
        private readonly CommandWriter _writer;
        internal NodeScope(CommandWriter writer) => _writer = writer;
        public void Dispose() => _writer.EndNode();
    }

    public readonly ref struct RootScope
    {
        private readonly CommandWriter _writer;
        internal RootScope(CommandWriter writer) => _writer = writer;
        public void Dispose() => _writer.EndRoot();
    }

    public static RootScope Root(
        this CommandWriter w,
        uint rootId,
        float x,
        float y,
        float availWidth = 0f,
        float availHeight = 0f,
        bool useViewport = false,
        LGRootFlags rootFlags = LGRootFlags.SpringDrag)
    {
        w.BeginRoot(rootId, x, y, availWidth, availHeight, useViewport, rootFlags);
        return new RootScope(w);
    }

    public static NodeScope Node(
        this CommandWriter w,
        uint id,
        LGInteractiveFlags flags,
        scoped in LGFlexStyle layout,
        scoped in LGVisualStyle visual,
        LGNodeAnimFlags animFlags = LGNodeAnimFlags.None)
    {
        w.BeginNode(id, flags, in layout, in visual, animFlags);
        return new NodeScope(w);
    }

    public static NodeScope Node(this CommandWriter w, uint id, scoped in LGFlexStyle layout, LGNodeAnimFlags animFlags = LGNodeAnimFlags.None)
    {
        var none = default(LGVisualStyle);
        w.BeginNode(id, LGInteractiveFlags.None, in layout, in none, animFlags);
        return new NodeScope(w);
    }

    public static void Leaf(
        this CommandWriter w,
        uint id,
        LGInteractiveFlags flags,
        in LGFlexStyle layout,
        in LGVisualStyle visual,
        LGNodeAnimFlags animFlags = LGNodeAnimFlags.None)
    {
        w.BeginNode(id, flags, in layout, in visual, animFlags);
        w.EndNode();
    }
}
