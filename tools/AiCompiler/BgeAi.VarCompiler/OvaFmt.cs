using System;
using System.Collections.Generic;
using BgeAi.Core;

namespace BgeAi.VarCompiler;

public static class OvaFmt
{

    public const int MAX_ELEMENTS = 1 << 16;

    public const int MAX_INIT = 1 << 20;

    private static byte[] EncodeText(string s) =>
        Cp1252.GetBytesLatin1Fallback(s);

    private static void ScalarBytes(List<byte> dst, object? value, long typeId,
                                    int width)
    {
        if (value is byte[] blob)
        {

            int take = Math.Min(blob.Length, width);
            for (int i = 0; i < take; i++)
                dst.Add(blob[i]);
            for (int i = take; i < width; i++)
                dst.Add(0);
            return;
        }
        string tname = TypeNameOf(typeId);
        if (tname == "TYPE_VECTOR")
        {
            double x, y, z;
            if (value is VecValue vec)
            {
                x = vec.X;
                y = vec.Y;
                z = vec.Z;
            }
            else if (value is List<object?> list)
            {

                x = list.Count > 0 ? Prim.ToDouble(list[0]) : 0.0;
                y = list.Count > 1 ? Prim.ToDouble(list[1]) : 0.0;
                z = list.Count > 2 ? Prim.ToDouble(list[2]) : 0.0;
            }
            else
            {
                x = 0.0;
                y = 0.0;
                z = 0.0;
            }
            Prim.PackF32(dst, x);
            Prim.PackF32(dst, y);
            Prim.PackF32(dst, z);
            return;
        }
        if (tname == "TYPE_TEXT")
        {
            if (value is TextValue txt)
            {
                Prim.PackU32(dst, txt.Key & 0xFFFFFFFFL);
                Prim.PackI32(dst, txt.Index);
            }
            else
            {
                Prim.PackU32(dst, 0);
                Prim.PackI32(dst, 0);
            }
            return;
        }
        if (tname == "TYPE_FLOAT")
        {
            if (value is double d)
            {
                Prim.PackF32(dst, d);
                return;
            }
            Prim.PackI32(dst, Prim.ToLong(Prim.Or0(value)));
            return;
        }
        if (tname == "TYPE_BOOL")
        {
            Prim.PackI32(dst, Prim.Truth(value) ? 1 : 0);
            return;
        }

        long n = Prim.ToLong(Prim.Or0(value));
        var raw = new List<byte>(width > 4 ? width : 4);
        Prim.PackU32(raw, n & 0xFFFFFFFFL);
        if (width > 4)
            for (int i = 4; i < width; i++)
                raw.Add(0);

        int keep = Math.Min(raw.Count, width);
        for (int i = 0; i < keep; i++)
            dst.Add(raw[i]);
    }

    private static List<byte> InitBytes(GlobalVar v)
    {
        var outBytes = new List<byte>();
        if (v.Count != 1 || v.Dims != 0)
        {
            List<long> sizes = v.DimSizes.Count > 0
                ? new List<long>(v.DimSizes)
                : new List<long>(v.Sizes);
            for (int i = 0; i < v.Dims; i++)
                Prim.PackI32(outBytes, i < sizes.Count ? sizes[i] : 0);
        }
        int width = VarFileFormat.ElemWidth(v.TypeId);

        if (v.Count == 1 && v.Dims == 0
            && v.Init is byte[] kept && kept.Length > 0)
            return new List<byte>(kept);
        List<object?> values = v.Init is List<object?> list
            ? list
            : new List<object?> { v.Init };

        long n = Math.Min(Math.Max(v.Count, 0L), (long)MAX_ELEMENTS);
        for (long i = 0; i < n; i++)
            ScalarBytes(outBytes, i < values.Count ? values[(int)i] : null,
                        v.TypeId, width);
        return outBytes;
    }

    private static List<byte> InitImage(List<GlobalVar> variables,
                                        long size = -1)
    {
        var image = new List<byte>();
        if (size >= 0)
            image.AddRange(new byte[Math.Min(size, (long)MAX_INIT)]);
        foreach (GlobalVar v in variables)
        {
            long pos = v.Offset;
            if (pos < 0 || pos > MAX_INIT)
                continue;
            List<byte> payload = InitBytes(v);
            if (size >= 0)
            {

                long room = image.Count - pos;
                if (room < 0)
                    room = 0;
                if (payload.Count > room)
                    payload = payload.GetRange(0, (int)room);
            }
            long end = pos + payload.Count;
            if (end > MAX_INIT)
                continue;
            if (end > image.Count)
                image.AddRange(new byte[end - image.Count]);
            for (int i = 0; i < payload.Count; i++)
                image[(int)pos + i] = payload[i];
        }
        return image;
    }

    public static bool DeadPaddingOnly(byte[] got, byte[] want)
    {
        bool identical = got.Length == want.Length && Same(got, want);
        if (got.Length != want.Length || identical)
            return identical;

        long nVars, at, names;
        try
        {
            nVars = Prim.FloorDiv(Prim.UnpackI32(want, 0), VarFileFormat.VAR_ENTRY);
            at = 4 + nVars * VarFileFormat.VAR_ENTRY;
            names = Prim.UnpackI32(want, at);
            at += 4;
        }
        catch (Exception)
        {
            return false;
        }
        if (names != nVars * VarFileFormat.NAME_ENTRY)
            return false;
        for (long i = 0; i < want.Length; i++)
        {
            if (got[i] == want[i])
                continue;
            if (!(at <= i && i < at + names))
                return false;
            long slotAt = at + (i - at) / VarFileFormat.NAME_ENTRY
                               * VarFileFormat.NAME_ENTRY;
            long inSlot = (i - at) % VarFileFormat.NAME_ENTRY;
            bool terminated = false;
            for (int j = 0; j < inSlot; j++)
                if (want[slotAt + j] == 0)
                {
                    terminated = true;
                    break;
                }
            if (!terminated)
                return false;
        }
        return true;
    }

    private static bool Same(byte[] a, byte[] b)
    {
        for (int i = 0; i < a.Length; i++)
            if (a[i] != b[i])
                return false;
        return true;
    }

    public static byte[] Write(VarFile vf)
    {
        var outBytes = new List<byte>();

        var table = new List<byte>();
        foreach (GlobalVar v in vf.Variables)
        {
            long count = (v.Count & 0x3FFFFFFFL) | ((v.Dims & 0x3L) << 30);
            Prim.PackU32(table, v.Offset & 0xFFFFFFFFL);
            Prim.PackU32(table, count);
            Prim.PackU16(table, v.TypeId & 0xFFFFL);
            Prim.PackU16(table, v.Flags & 0xFFFFL);
        }
        Prim.PackI32(outBytes, table.Count);
        outBytes.AddRange(table);

        var names = new List<byte>();
        foreach (GlobalVar v in vf.Variables)
        {
            byte[] encoded = EncodeText(v.Name);
            int keep = Math.Min(encoded.Length, VarFileFormat.NAME_ENTRY - 1);
            byte[] kept = v.RawName;
            if (kept.Length == VarFileFormat.NAME_ENTRY
                && FirstFieldEquals(kept, encoded, keep))
            {

                names.AddRange(kept);
            }
            else
            {
                for (int i = 0; i < keep; i++)
                    names.Add(encoded[i]);
                for (int i = keep; i < VarFileFormat.NAME_ENTRY; i++)
                    names.Add(0);
            }
        }
        names.AddRange(vf.NameTail);
        Prim.PackI32(outBytes, names.Count);
        outBytes.AddRange(names);

        var rows = new List<byte>();
        var strings = new List<byte>();
        bool keptRowsWritten = false;
        if (vf.Info2.Count > 0)
        {

            foreach (Info2Row row in vf.Info2)
            {
                Prim.PackU32(rows, row.Offset & 0xFFFFFFFFL);
                Prim.PackU32(rows, row.Cst);
                Prim.PackU32(rows, row.Help);
                Prim.PackU16(rows, row.F1);
                Prim.PackU16(rows, row.F2);
                Prim.PackU32(rows, row.P2);
                if (row.Cst != 0)
                {
                    strings.AddRange(EncodeText(row.EnumText));
                    strings.Add(0);
                }
                if (row.Help != 0)
                {
                    strings.AddRange(EncodeText(row.HelpText));
                    strings.Add(0);
                }
            }

            strings = new List<byte>(vf.Info2Strings);
            long declared = vf.Info2StringsLen;
            if (declared < 0)
                declared = strings.Count;
            Prim.PackI32(outBytes, rows.Count);
            Prim.PackI32(outBytes, declared);
            outBytes.AddRange(rows);
            outBytes.AddRange(strings);
            keptRowsWritten = true;
        }
        if (!keptRowsWritten)
        {
            foreach (GlobalVar v in vf.Variables)
            {
                if (v.EnumText.Length == 0 && v.HelpText.Length == 0)
                    continue;
                (long f1, long f2, long p2) = v.RawInfo2;
                (long cst, long help) = v.RawPtrs;
                Prim.PackU32(rows, v.Offset & 0xFFFFFFFFL);
                Prim.PackU32(rows, cst != 0
                    ? cst
                    : (v.EnumText.Length > 0 ? 1 : 0));
                Prim.PackU32(rows, help != 0
                    ? help
                    : (v.HelpText.Length > 0 ? 1 : 0));
                Prim.PackU16(rows, f1);
                Prim.PackU16(rows, f2);
                Prim.PackU32(rows, p2);
                if (v.EnumText.Length > 0)
                {
                    strings.AddRange(EncodeText(v.EnumText));
                    strings.Add(0);
                }
                if (v.HelpText.Length > 0)
                {
                    strings.AddRange(EncodeText(v.HelpText));
                    strings.Add(0);
                }
            }
            Prim.PackI32(outBytes, rows.Count);
            Prim.PackI32(outBytes, strings.Count);
            outBytes.AddRange(rows);
            outBytes.AddRange(strings);
        }

        List<byte> init = InitImage(vf.Variables, vf.InitLen);
        Prim.PackI32(outBytes, init.Count);
        outBytes.AddRange(init);

        var tracks = new List<long>(vf.InitFunctions);
        for (int i = 0; i < VarFileFormat.MAX_TRACKS; i++)
            tracks.Add(0);
        for (int i = 0; i < VarFileFormat.MAX_TRACKS; i++)
            Prim.PackU32(outBytes, tracks[i] & 0xFFFFFFFFL);

        if (vf.InstanceFunctions.Count > 0 || vf.HasInstanceBlock)
        {
            Prim.PackI32(outBytes, vf.InstanceFunctions.Count);
            foreach (long k in vf.InstanceFunctions)
                Prim.PackU32(outBytes, k & 0xFFFFFFFFL);
        }
        return outBytes.ToArray();
    }

    private static bool FirstFieldEquals(byte[] kept, byte[] encoded, int keep)
    {
        int end = Array.IndexOf(kept, (byte)0);
        if (end < 0)
            end = kept.Length;
        if (end != keep)
            return false;
        for (int i = 0; i < keep; i++)
            if (kept[i] != encoded[i])
                return false;
        return true;
    }

    private static string TypeNameOf(long typeId) =>
        TypeNameById.TryGetValue(typeId, out string? n) ? n : "";

    private static readonly Dictionary<long, string> TypeNameById =
        BuildTypeNameById();

    private static Dictionary<long, string> BuildTypeNameById()
    {
        var map = new Dictionary<long, string>(Tables.T.Count);
        foreach (KeyValuePair<string, int> kv in Tables.T)
            map[kv.Value] = kv.Key;
        return map;
    }
}
