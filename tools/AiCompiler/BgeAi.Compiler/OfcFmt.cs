using System;
using System.Collections.Generic;
using BgeAi.Core;

namespace BgeAi.Compiler;

public readonly struct DebugQuad
{
    public readonly int CType;
    public readonly int LParam;
    public readonly int WParam;
    public readonly int Flags;

    public DebugQuad(int ctype, int lParam, int wParam, int flags)
    {
        CType = ctype;
        LParam = lParam;
        WParam = wParam;
        Flags = flags;
    }
}

public readonly struct LocalEntry
{
    public readonly int Offset;
    public readonly int TypeId;
    public readonly string? Name;

    public LocalEntry(int offset, int typeId, string? name = null)
    {
        Offset = offset;
        TypeId = typeId;
        Name = name;
    }
}

public static class OfcFmt
{
    public const int NodeSize = 8;
    public const int NoLine = -1;
    public const int NoFile = 0xFFFF;

    public const int Endtree = 31;

    public static byte[] PackRaw(IEnumerable<DebugQuad> nodes)
    {
        var outBytes = new List<byte>();
        foreach (DebugQuad q in nodes)
            PackOne(outBytes, q.LParam, q.WParam, q.Flags, q.CType);
        return outBytes.ToArray();
    }

    public static byte[] PackNodes(IEnumerable<NodeTriple> nodes, int flags = 0)
    {
        var outBytes = new List<byte>();
        foreach (NodeTriple n in nodes)
            PackOne(outBytes, n.LParam, n.WParam, flags, n.CType);
        return outBytes.ToArray();
    }

    private static void PackOne(List<byte> outBytes, long lParam, int wParam,
                                int flags, int ctype)
    {
        int signed = Signed(lParam);
        uint bits = unchecked((uint)signed);
        outBytes.Add((byte)(bits & 0xFF));
        outBytes.Add((byte)((bits >> 8) & 0xFF));
        outBytes.Add((byte)((bits >> 16) & 0xFF));
        outBytes.Add((byte)((bits >> 24) & 0xFF));
        int w = wParam & 0xFFFF;
        outBytes.Add((byte)(w & 0xFF));
        outBytes.Add((byte)((w >> 8) & 0xFF));
        outBytes.Add((byte)(flags & 0xFF));
        outBytes.Add((byte)(ctype & 0xFF));
    }

    private static int Signed(long value) =>
        unchecked((int)(uint)(value & 0xFFFFFFFFL));

    private static void PackI32(List<byte> outBytes, int value)
    {
        uint bits = unchecked((uint)value);
        outBytes.Add((byte)(bits & 0xFF));
        outBytes.Add((byte)((bits >> 8) & 0xFF));
        outBytes.Add((byte)((bits >> 16) & 0xFF));
        outBytes.Add((byte)((bits >> 24) & 0xFF));
    }

    public static byte[] WriteFunction(
        IEnumerable<NodeTriple> nodes,
        int stackSize = 0,
        byte[]? strings = null,
        IEnumerable<LocalEntry>? locals = null,
        IEnumerable<int?>? lines = null,
        int fileKey = NoFile,
        IEnumerable<DebugQuad>? debug = null)
    {
        strings ??= Array.Empty<byte>();
        var nodeList = new List<NodeTriple>(nodes);
        List<int?>? lineList = lines != null ? new List<int?>(lines) : null;

        if (nodeList.Count == 0 || nodeList[nodeList.Count - 1].CType != Endtree)
        {
            nodeList.Add(new NodeTriple(Endtree, 0, 0));
            if (lineList != null)
                lineList.Add(NoLine);
        }
        if (lineList == null)
        {
            lineList = new List<int?>(nodeList.Count);
            for (int i = 0; i < nodeList.Count; i++)
                lineList.Add(NoLine);
        }
        if (lineList.Count != nodeList.Count)
            throw new ArgumentException(
                $"{lineList.Count} line numbers for {nodeList.Count} nodes; the "
                + "debug block is parallel to the node block");

        byte[] body = PackNodes(nodeList);
        byte[] debugBlock;
        if (debug != null)
        {

            debugBlock = PackRaw(debug);
        }
        else
        {
            var quads = new List<DebugQuad>(lineList.Count);
            foreach (int? line in lineList)
                quads.Add(line == null || line.Value == NoLine
                    ? new DebugQuad(0xFF, NoLine, NoFile, 0xFF)
                    : new DebugQuad(0, line.Value, fileKey, 0));
            debugBlock = PackRaw(quads);
        }

        var table = new List<byte>();
        if (locals != null)
        {
            foreach (LocalEntry entry in locals)
            {
                string name = entry.Name ?? "";
                byte[] raw = Cp1252.GetBytesReplace(name);
                int keep = Math.Min(raw.Length, Binfmt.LocalSize - 8);
                PackI32(table, entry.Offset);
                PackI32(table, entry.TypeId);

                for (int i = 0; i < keep; i++)
                    table.Add(raw[i]);
                for (int i = keep; i < Binfmt.LocalSize - 8; i++)
                    table.Add(0);
            }
        }

        var outBytes = new List<byte>();
        PackI32(outBytes, stackSize);
        PackI32(outBytes, body.Length);
        outBytes.AddRange(body);
        PackI32(outBytes, debugBlock.Length);
        outBytes.AddRange(debugBlock);
        PackI32(outBytes, strings.Length);
        outBytes.AddRange(strings);
        PackI32(outBytes, table.Count);
        outBytes.AddRange(table);
        return outBytes.ToArray();
    }
}
