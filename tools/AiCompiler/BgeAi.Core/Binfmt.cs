using System;
using System.Collections.Generic;

namespace BgeAi.Core;

public class ParseError : Exception
{
    public ParseError(string message) : base(message) { }
}

public sealed class Node
{
    public int Index;

    public int LParam;

    public int WParam;

    public int Flags;

    public int CType;

    public Node(int index, int lParam, int wParam, int flags, int ctype)
    {

        this.Index = index;
        LParam = lParam;
        WParam = wParam;
        Flags = flags;
        CType = ctype;
    }

    public bool IsEndtree => CType == Tables.C["CATEG_ENDTREE"];

    public bool IsKeyword(string kwName) =>
        CType == Tables.C["CATEG_KEYWORD"] && WParam == Tables.K[kwName];

    public string CategName =>
        CategNames.TryGetValue(CType, out string? n) ? n : $"CATEG_?{CType}";

    private static readonly Dictionary<int, string> CategNames = BuildCategNames();

    private static Dictionary<int, string> BuildCategNames()
    {
        var map = new Dictionary<int, string>(Tables.C.Count);
        foreach (KeyValuePair<string, int> kv in Tables.C)
            map[kv.Value] = kv.Key;
        return map;
    }

    public int Target() => this.Index + LParam;

    public override string ToString() =>
        $"Node({this.Index}, {CategName}, w={WParam}, "
        + $"l={LParam}, flags=0x{Flags:x2})";
}

public sealed class LocalVar
{
    public int Offset;
    public int TypeId;
    public string Name;

    public LocalVar(int offset, int typeId, string name)
    {
        Offset = offset;
        TypeId = typeId;
        Name = name;
    }

    public string TypeName =>
        Tables.TypeSrcById.TryGetValue(TypeId, out string? t) ? t : $"type{TypeId}";
}

public sealed class Script
{
    public List<Node> Nodes;
    public byte[] Strings = Array.Empty<byte>();
    public List<LocalVar> Locals = new List<LocalVar>();
    public int LocalStackSize;
    public string Name = "";
    public List<Node> DbgNodes = new List<Node>();

    public Script(List<Node> nodes) { Nodes = nodes; }

    public string StringAt(int offset)
    {
        if (offset < 0 || offset >= Strings.Length)
            return "";
        int end = Array.IndexOf(Strings, (byte)0, offset);
        if (end < 0)
            end = Strings.Length;
        return Cp1252.GetStringReplace(Strings, offset, end - offset);
    }

    public LocalVar? LocalAt(int offset)
    {
        foreach (LocalVar lv in Locals)
            if (lv.Offset == offset)
                return lv;
        return null;
    }

    public int? LineOf(int index)
    {
        if (index >= DbgNodes.Count)
            return null;
        int line = DbgNodes[index].LParam;

        if (line == -1 || unchecked((uint)line) == 0xFFFFFFFFu)
            return null;
        return line;
    }
}

public sealed class Reader
{
    public byte[] Data;
    public int Pos;

    public Reader(byte[] data)
    {
        Data = data;
        Pos = 0;
    }

    public int Remaining() => Data.Length - Pos;

    public byte[] Take(int n)
    {
        if (n < 0 || Pos + n > Data.Length)
            throw new ParseError(
                $"read of {n} bytes at offset {Pos} runs past end "
                + $"({Data.Length} bytes total)");
        var outBytes = new byte[n];
        Array.Copy(Data, Pos, outBytes, 0, n);
        Pos += n;
        return outBytes;
    }

    public int I32()
    {
        byte[] b = Take(4);
        return unchecked(b[0] | (b[1] << 8) | (b[2] << 16) | (b[3] << 24));
    }

    public uint U32()
    {
        byte[] b = Take(4);
        return unchecked((uint)(b[0] | (b[1] << 8) | (b[2] << 16) | (b[3] << 24)));
    }

    public int U16()
    {
        byte[] b = Take(2);
        return b[0] | (b[1] << 8);
    }
}

public static class Binfmt
{

    public const int NodeSize = 8;

    public const int LocalSize = 40;

    public const int MaxLenVar = 30;

    public const int FlagBreakpoint = 0x01;
    public const int FlagForceBreakpoint = 0x02;
    public const int FlagFctTransform = 0x04;
    public const int FlagJumpDest = 0x80;

    public static List<Node> DecodeNodes(byte[] raw, int startIndex = 0)
    {
        if (raw.Length % NodeSize != 0)
            throw new ParseError(
                $"node block of {raw.Length} bytes is not a multiple of {NodeSize}");
        var nodes = new List<Node>(raw.Length / NodeSize);
        for (int i = 0; i < raw.Length / NodeSize; i++)
        {
            int at = i * NodeSize;
            int lParam = unchecked(
                raw[at] | (raw[at + 1] << 8) | (raw[at + 2] << 16) | (raw[at + 3] << 24));
            int wParam = raw[at + 4] | (raw[at + 5] << 8);
            int flags = raw[at + 6];
            int ctype = raw[at + 7];
            nodes.Add(new Node(
                index: startIndex + i,
                lParam: lParam,
                wParam: wParam & 0xFFFF,
                flags: flags,
                ctype: ctype));
        }
        return nodes;
    }

    private static List<LocalVar> DecodeLocals(byte[] raw)
    {
        var outList = new List<LocalVar>();
        int count = raw.Length / LocalSize;
        for (int i = 0; i < count; i++)
        {
            int off = i * LocalSize;
            int offset = unchecked(
                raw[off] | (raw[off + 1] << 8) | (raw[off + 2] << 16) | (raw[off + 3] << 24));
            int typeId = unchecked(
                raw[off + 4] | (raw[off + 5] << 8) | (raw[off + 6] << 16) | (raw[off + 7] << 24));
            int start = off + 8;
            int end = start;
            int limit = start + MaxLenVar;
            while (end < limit && raw[end] != 0)
                end++;
            outList.Add(new LocalVar(
                offset, typeId, Cp1252.GetStringReplace(raw, start, end - start)));
        }
        return outList;
    }

    public static Script ParseFunction(byte[] data, string name = "")
    {
        var r = new Reader(data);
        int stackSize = r.I32();

        int nodeBytes = r.I32();
        List<Node> nodes = DecodeNodes(r.Take(nodeBytes));

        var dbgNodes = new List<Node>();
        if (r.Remaining() >= 4)
        {
            int dbgBytes = r.I32();
            if (0 <= dbgBytes && dbgBytes <= r.Remaining())
                dbgNodes = DecodeNodes(r.Take(dbgBytes));
        }

        byte[] strings = Array.Empty<byte>();
        if (r.Remaining() >= 4)
        {
            int slen = r.I32();
            if (0 <= slen && slen <= r.Remaining())
                strings = r.Take(slen);
        }

        var locals = new List<LocalVar>();
        if (r.Remaining() >= 4)
        {
            int llen = r.I32();
            if (0 <= llen && llen <= r.Remaining())
                locals = DecodeLocals(r.Take(llen));
        }

        return new Script(nodes)
        {
            Strings = strings,
            Locals = locals,
            LocalStackSize = stackSize,
            Name = name,
            DbgNodes = dbgNodes,
        };
    }
}
