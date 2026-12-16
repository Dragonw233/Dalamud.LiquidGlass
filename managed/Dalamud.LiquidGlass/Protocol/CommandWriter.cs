using System;
using System.Runtime.CompilerServices;
using System.Text;
using Dalamud.LiquidGlass.Interop;

namespace Dalamud.LiquidGlass.Protocol;

/// <summary>
/// 阶段 4 零 GC 扁平字节流指令写入器：
/// 支持 Flexbox 容器、液态玻璃视觉属性、胡克弹簧物理配置与零拷贝 UTF-8 中英文文本节点写入。
/// </summary>
public sealed class CommandWriter
{
    private static readonly int HeaderSize       = Unsafe.SizeOf<LGCommandBufferHeader>();
    private static readonly int BeginNodeSize    = Unsafe.SizeOf<LGCmdBeginNode>();
    private static readonly int BeginRootSize    = Unsafe.SizeOf<LGCmdBeginRoot>();
    private static readonly int CmdHeaderSize    = Unsafe.SizeOf<LGCmdHeader>();
    private static readonly int GlobalBlurSize   = Unsafe.SizeOf<LGCmdSetGlobalBlur>();
    private static readonly int SpringConfigSize = Unsafe.SizeOf<LGCmdSetSpringConfig>();
    private static readonly int TextHeaderSize   = Unsafe.SizeOf<LGCmdText>();

    private byte[] _buffer;
    private int _length;
    private uint _commandCount;
    private int _nodeDepth;
    private bool _insideRoot;

    public CommandWriter(int initialCapacity = 96 * 1024)
    {
        _buffer = new byte[Math.Max(initialCapacity, 2048)];
        Reset();
    }

    public int Length => _length;
    public uint CommandCount => _commandCount;
    public int Capacity => _buffer.Length;
    public byte[] RawBuffer => _buffer;

    public void Reset()
    {
        _length = HeaderSize;
        _commandCount = 0;
        _nodeDepth = 0;
        _insideRoot = false;
    }

    public void SetGlobalBlur(float radiusMultiplier)
    {
        var cmd = new LGCmdSetGlobalBlur
        {
            Header = MakeHeader(LGOpcode.SetGlobalBlur, GlobalBlurSize),
            RadiusMultiplier = radiusMultiplier,
        };
        Write(in cmd, GlobalBlurSize);
    }

    public void SetSpringConfig(
        float windowDragOmega = 26.0f,
        float windowDragZeta = 0.56f,
        float scaleOmega = 32.0f,
        float scaleZeta = 0.46f,
        float layoutOmega = 24.0f,
        float layoutZeta = 0.66f)
    {
        var cmd = new LGCmdSetSpringConfig
        {
            Header = MakeHeader(LGOpcode.SetSpringConfig, SpringConfigSize),
            WindowDragOmega = windowDragOmega,
            WindowDragZeta = windowDragZeta,
            ScaleOmega = scaleOmega,
            ScaleZeta = scaleZeta,
            LayoutOmega = layoutOmega,
            LayoutZeta = layoutZeta,
        };
        Write(in cmd, SpringConfigSize);
    }

    public void BeginRoot(
        uint rootId,
        float originX,
        float originY,
        float availWidth = 0f,
        float availHeight = 0f,
        bool useViewport = false,
        LGRootFlags rootFlags = LGRootFlags.SpringDrag)
    {
        if (_insideRoot)
            throw new InvalidOperationException("Nested BeginRoot is not allowed.");

        var cmd = new LGCmdBeginRoot
        {
            Header = MakeHeader(LGOpcode.BeginRoot, BeginRootSize, (ushort)rootFlags),
            RootId = rootId,
            UseViewportSize = useViewport ? 1u : 0u,
            OriginX = originX,
            OriginY = originY,
            AvailWidth = availWidth,
            AvailHeight = availHeight,
        };
        Write(in cmd, BeginRootSize);
        _insideRoot = true;
    }

    public void EndRoot()
    {
        if (!_insideRoot || _nodeDepth != 0)
            throw new InvalidOperationException("Unbalanced EndRoot: nodes still open.");

        WriteHeaderOnly(LGOpcode.EndRoot);
        _insideRoot = false;
    }

    public void BeginNode(
        uint nodeId,
        LGInteractiveFlags flags,
        in LGFlexStyle layout,
        in LGVisualStyle visual,
        LGNodeAnimFlags animFlags = LGNodeAnimFlags.None)
    {
        if (!_insideRoot)
            throw new InvalidOperationException("BeginNode must be called inside BeginRoot/EndRoot.");

        var cmd = new LGCmdBeginNode
        {
            Header = MakeHeader(LGOpcode.BeginNode, BeginNodeSize, (ushort)animFlags),
            NodeId = nodeId,
            InteractiveFlags = flags,
            Layout = layout,
            Visual = visual,
        };
        Write(in cmd, BeginNodeSize);
        _nodeDepth++;
    }

    public void EndNode()
    {
        if (_nodeDepth <= 0)
            throw new InvalidOperationException("Unbalanced EndNode.");

        WriteHeaderOnly(LGOpcode.EndNode);
        _nodeDepth--;
    }

    /// <summary>
    /// 零 GC 直接将 UTF-8 字符串编码进扁平指令缓冲区（自动按 8 字节对齐封包，交由 C++ DirectWrite 图集度量与渲染）。
    /// </summary>
    public void WriteText(
        ReadOnlySpan<char> text,
        float fontSizePx,
        LGColor color,
        LGFontWeight weight = LGFontWeight.Regular,
        LGTextAlign align = LGTextAlign.Left,
        bool wrap = false,
        uint nodeId = 0,
        LGNodeAnimFlags animFlags = LGNodeAnimFlags.None)
    {
        if (!_insideRoot || _nodeDepth <= 0)
            throw new InvalidOperationException("WriteText must be called inside an open container node.");

        var maxUtf8 = Encoding.UTF8.GetMaxByteCount(text.Length);
        EnsureCapacity(TextHeaderSize + maxUtf8 + 8);

        var payloadStart = _length + TextHeaderSize;
        var utf8Written  = text.IsEmpty
            ? 0
            : Encoding.UTF8.GetBytes(text, _buffer.AsSpan(payloadStart, maxUtf8));

        var totalPacketBytes = (TextHeaderSize + utf8Written + 7) & ~7;
        for (var p = TextHeaderSize + utf8Written; p < totalPacketBytes; p++)
        {
            _buffer[_length + p] = 0;
        }

        var cmd = new LGCmdText
        {
            Header = MakeHeader(LGOpcode.Text, totalPacketBytes, (ushort)animFlags),
            NodeId = nodeId,
            FontSizePx = fontSizePx,
            FontWeight = weight,
            TextAlign = align,
            WrapText = wrap ? (byte)1 : (byte)0,
            Utf8ByteLength = (uint)utf8Written,
            Color = color,
        };

        Unsafe.WriteUnaligned(ref _buffer[_length], cmd);
        _length += totalPacketBytes;
        _commandCount++;
    }

    public ReadOnlySpan<byte> Finish()
    {
        if (_insideRoot || _nodeDepth != 0)
            throw new InvalidOperationException("CommandWriter.Finish called with unclosed ROOT/NODE scopes.");

        var header = new LGCommandBufferHeader
        {
            Magic = LiquidGlassConstants.CommandBufferMagic,
            Version = LiquidGlassConstants.AbiVersion,
            CommandCount = _commandCount,
            TotalByteSize = (uint)_length,
        };
        Unsafe.WriteUnaligned(ref _buffer[0], header);
        return new ReadOnlySpan<byte>(_buffer, 0, _length);
    }

    private static LGCmdHeader MakeHeader(LGOpcode op, int size, ushort flags = 0) => new()
    {
        Opcode = op,
        Flags = flags,
        ByteSize = (uint)size,
    };

    private void WriteHeaderOnly(LGOpcode op)
    {
        var h = MakeHeader(op, CmdHeaderSize);
        Write(in h, CmdHeaderSize);
    }

    [MethodImpl(MethodImplOptions.AggressiveInlining)]
    private void Write<T>(in T value, int size) where T : unmanaged
    {
        EnsureCapacity(size);
        Unsafe.WriteUnaligned(ref _buffer[_length], value);
        _length += size;
        _commandCount++;
    }

    private void EnsureCapacity(int extra)
    {
        var required = _length + extra;
        if (required <= _buffer.Length)
            return;

        var newSize = _buffer.Length;
        while (newSize < required)
            newSize *= 2;

        Array.Resize(ref _buffer, newSize);
    }
}
