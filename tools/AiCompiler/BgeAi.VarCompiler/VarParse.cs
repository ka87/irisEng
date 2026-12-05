using System;
using System.Collections;
using System.Collections.Generic;
using System.Text;
using System.Text.RegularExpressions;
using BgeAi.Core;

namespace BgeAi.VarCompiler;

public sealed class VarParseError : Exception
{
    public readonly int Line;

    public VarParseError(string message, int line = 0)
        : base(line != 0 ? $"line {line}: {message}" : message)
    {
        Line = line;
    }
}

public static class VarParse
{
    private static readonly Dictionary<string, int> Modifiers = new()
    {
        ["save"] = VarFileFormat.VF_SAVE,
        ["saveal"] = VarFileFormat.VF_SAVEAL | VarFileFormat.VF_SAVE,
        ["reinit"] = VarFileFormat.VF_REINIT,
        ["private"] = VarFileFormat.VF_PRIVATE,
        ["optim"] = VarFileFormat.VF_POINTER,
    };

    private static readonly Regex RxDecl = new(
        @"^(?<mods>(?:(?:save|saveal|reinit|private|optim)\s+)*)"
        + @"(?<type>[A-Za-z_][A-Za-z_0-9]*)\s+"
        + @"(?<name>[A-Za-z_][A-Za-z_0-9]*)"
        + @"(?<dims>(?:\s*\[\s*\d+\s*\])*)\s*"
        + @"(?:=\s*(?<init>.*?))?\s*;\s*$");

    private static readonly Regex RxSep =
        new(@"^separator\s+""(?<text>.*)""\s*$");

    private static readonly Regex RxTrack = new(
        @"^function\s+track(?<n>\d+)\s*=\s*""(?<ref>[^""]*)""\s*;\s*$");

    private static readonly Regex RxDim = new(@"\[\s*(\d+)\s*\]");

    private static readonly Regex RxKeyNote =
        new(@"(?:^|[;:])\s*([^;:=]+?)\s*=\s*0[xX]([0-9A-Fa-f]{1,8})\b");

    private const string Note = @"(?:^|;\s*)";

    private static readonly Regex RxFlagsNote =
        new(Note + @"flags 0[xX]([0-9A-Fa-f]{1,4})\b");

    private static readonly Regex RxAtNote =
        new(Note + @"at 0[xX]([0-9A-Fa-f]{1,8})\b");

    private static readonly Regex RxSizesNote =
        new(Note + @"sizes (-?\d+(?:,-?\d+)*)");

    private static readonly Regex RxCountNote = new(Note + @"count (-?\d+)");

    private static readonly Regex RxInitNote = new(Note + @"init ([^;]+)");

    private static readonly Regex RxCstNote =
        new(Note + @"cst ""((?:[^""\\]|\\.)*)""");

    private static readonly Regex RxHelpNote =
        new(Note + @"help ""((?:[^""\\]|\\.)*)""");

    private static readonly Regex RxUnnamedNote = new(Note + @"unnamed\b");

    private static readonly Regex RxUnnamed = new(@"\bunnamed\b");

    private static readonly Regex RxInstance =
        new(@"^\[(?<n>\d+)\]\s+""(?<ref>[^""]*)""(?<rest>.*)$");

    private static readonly Regex RxHexKey =
        new(@"^<(?:unresolved:)?0[xX]([0-9A-Fa-f]{1,8})>$");

    private static readonly Regex RxOverrides =
        new(@"^overrides model 0[xX]([0-9A-Fa-f]{1,8})\b");

    private static readonly Regex RxDeclOrder =
        new(@"^declaration order:((?:\s+\d+)+)\s*$");

    private static readonly Regex RxTypeN = new(@"type\d+");

    private static readonly Regex RxHex = new(@"0[xX][0-9A-Fa-f]+");
    private static readonly Regex RxBin = new(@"0[bB][01]+");
    private static readonly Regex RxFloat =
        new(@"\d+\.\d*(?:[eE][-+]?\d+)?|\.\d+(?:[eE][-+]?\d+)?");
    private static readonly Regex RxDec = new(@"\d+");

    private static readonly Regex RxCvector =
        new(@"cvector\s*\((.*)\)", RegexOptions.Singleline);
    private static readonly Regex RxRaw =
        new(@"raw\s*\(\s*0[xX]([0-9A-Fa-f]*)\s*\)", RegexOptions.Singleline);
    private static readonly Regex RxTextValue =
        new(@"text\s*\((.*)\)", RegexOptions.Singleline);

    private static readonly Regex RxEnumPair = new(
        @"""((?:[^""\\]|\\.)*)""\s*(-?(?:\d+\.?\d*|\.\d+)(?:[eE][-+]?\d+)?)?");

    private static readonly Dictionary<long, string> TypeNameById =
        BuildTypeNameById();

    private static Dictionary<long, string> BuildTypeNameById()
    {
        var map = new Dictionary<long, string>(Tables.T.Count);
        foreach (KeyValuePair<string, int> kv in Tables.T)
            map[kv.Value] = kv.Key;
        return map;
    }

    private static string Unescape(string text)
    {
        var outSb = new StringBuilder(text.Length);
        int i = 0;
        while (i < text.Length)
        {
            if (text[i] == '\\' && i + 1 < text.Length)
            {
                char c = text[i + 1];
                outSb.Append(c switch
                {
                    'r' => '\r',
                    'n' => '\n',
                    '\\' => '\\',
                    _ => c,
                });
                i += 2;
                continue;
            }
            outSb.Append(text[i]);
            i += 1;
        }
        return outSb.ToString();
    }

    private static (string Code, string Comment) SplitComment(string line)
    {
        var outSb = new StringBuilder(line.Length);
        int i = 0;
        bool quoted = false;
        while (i < line.Length)
        {
            char ch = line[i];
            if (ch == '"')
            {
                quoted = !quoted;
            }
            else if (!quoted && i + 1 < line.Length
                     && line[i] == '/' && line[i + 1] == '/')
            {
                return (Prim.Strip(outSb.ToString()),
                        Prim.Strip(line.Substring(i + 2)));
            }
            outSb.Append(ch);
            i += 1;
        }
        return (Prim.Strip(outSb.ToString()), "");
    }

    private static Dictionary<string, long> KeysIn(string comment)
    {

        var keys = new Dictionary<string, long>();
        foreach (Match m in RxKeyNote.Matches(comment))
            keys[m.Groups[1].Value] = Prim.ParseInt(m.Groups[2].Value, 16);
        return keys;
    }

    private static List<string> SplitTop(string text)
    {
        var outList = new List<string>();
        var cur = new StringBuilder();
        int depth = 0;
        bool quoted = false;
        foreach (char ch in text)
        {
            if (ch == '"')
                quoted = !quoted;
            if (!quoted)
            {
                if (ch == '(' || ch == '[')
                {
                    depth += 1;
                }
                else if (ch == ')' || ch == ']')
                {
                    depth -= 1;
                }
                else if (ch == ',' && depth == 0)
                {
                    outList.Add(Prim.Strip(cur.ToString()));
                    cur.Clear();
                    continue;
                }
            }
            cur.Append(ch);
        }

        if (Prim.Strip(cur.ToString()).Length > 0)
            outList.Add(Prim.Strip(cur.ToString()));
        return outList;
    }

    private static object? Number(string text)
    {
        string t = Prim.Strip(text);
        bool neg = t.StartsWith("-", StringComparison.Ordinal);
        if (neg)
            t = Prim.Strip(t.Substring(1));
        if (Prim.FullMatch(RxHex, t) is not null)
        {
            long v = Prim.ParseInt(t, 16);
            if (neg)
                return Prim.Neg(v);

            return v > 0x7FFFFFFFL ? Prim.Sub(v, 0x100000000L) : v;
        }
        if (Prim.FullMatch(RxBin, t) is not null)
        {
            long v = Prim.ParseInt(t.Substring(2), 2);
            return neg ? Prim.Neg(v) : v;
        }
        if (Prim.FullMatch(RxFloat, t) is not null)
        {
            double v = Prim.ParseDouble(t);
            return neg ? -v : v;
        }
        if (Prim.FullMatch(RxDec, t) is not null)
        {
            long v = Prim.ParseInt(t, 10);
            return neg ? Prim.Neg(v) : v;
        }
        return null;
    }

    private static long? Lookup(string name, Dictionary<string, long> keys,
                                Func<string, object?>? resolve)
    {
        if (keys.TryGetValue(name, out long k))
            return k;
        if (resolve is null)
            return null;
        object? got = resolve(name);
        if (got is IEnumerable seq && got is not string)
        {

            var items = new List<object?>();
            foreach (object? o in seq)
                items.Add(o);
            if (items.Count != 1)
                throw new VarParseError(
                    $"reference {Prim.Repr(name)} names {items.Count} members "
                    + $"of the library; say which with a trailing comment, "
                    + $"`// {name} = 0xKEY`");
            return Prim.ToLong(items[0]);
        }
        if (got is null)
            return null;
        return Prim.ToLong(got);
    }

    private static byte[] FromHex(string hex)
    {
        if (hex.Length % 2 != 0)
            throw new FormatException(
                "not a hexadecimal digit in a raw byte string");
        var outBytes = new byte[hex.Length / 2];
        for (int i = 0; i < outBytes.Length; i++)
            outBytes[i] = (byte)Prim.ParseInt(hex.Substring(i * 2, 2), 16);
        return outBytes;
    }

    private static object? Value(string text, long typeId,
                                 Dictionary<string, long> keys,
                                 Func<string, object?>? resolve)
    {
        string t = Prim.Strip(text);
        string tname = TypeNameById.TryGetValue(typeId, out string? nm)
            ? nm
            : "";

        Match? m = Prim.FullMatch(RxCvector, t);
        if (m is not null)
        {
            List<string> parts = SplitTop(m.Groups[1].Value);
            var vals = new List<object>();
            foreach (string p in parts)
                vals.Add(Prim.Or0(Number(p)));
            vals.Add(0L);
            vals.Add(0L);
            vals.Add(0L);
            return new VecValue(Prim.ToDouble(vals[0]), Prim.ToDouble(vals[1]),
                                Prim.ToDouble(vals[2]));
        }
        m = Prim.FullMatch(RxRaw, t);
        if (m is not null)
            return FromHex(m.Groups[1].Value);
        m = Prim.FullMatch(RxTextValue, t);
        if (m is not null)
        {
            List<string> parts = SplitTop(m.Groups[1].Value);
            var nums = new List<long>();
            foreach (string p in parts)
                nums.Add(Prim.ToLong(Prim.Or0(Number(p))));
            nums.Add(0L);
            nums.Add(0L);
            return new TextValue(nums[0] & 0xFFFFFFFFL, nums[1]);
        }
        if (t == "nobody" || t == "nofunc" || t == "nonet")
            return 0L;
        if (t.StartsWith("\"", StringComparison.Ordinal)
            && t.EndsWith("\"", StringComparison.Ordinal))
        {

            string inner = t.Length >= 2 ? t.Substring(1, t.Length - 2) : "";
            Match? hexed = Prim.FullMatch(RxHexKey, inner);
            if (hexed is not null)
                return Prim.ParseInt(hexed.Groups[1].Value, 16);
            long? got = Lookup(inner, keys, resolve);
            if (got is not null)
                return got.Value;
            throw new VarParseError(
                $"reference {Prim.Repr(inner)} has no key; give it one in the "
                + $"trailing comment, `// {inner} = 0xKEY`");
        }
        object? num = Number(t);
        if (num is null)
            throw new VarParseError($"not an initial value: {Prim.Repr(t)}");
        if (tname == "TYPE_FLOAT")
            return Prim.ToDouble(num);
        if (tname == "TYPE_BOOL")
            return Prim.Truth(num);
        if (num is double)

            return Prim.ToLong(num);
        return num;
    }

    private static (string Text, object First) EnumOf(string text)
    {
        int open = text.IndexOf('(');
        if (open < 0)
            throw new InvalidOperationException("substring not found");
        int close = text.LastIndexOf(')');
        if (close < 0)
            throw new InvalidOperationException("substring not found");

        int len = close - (open + 1);
        string body = len > 0 ? text.Substring(open + 1, len) : "";

        var lines = new List<string>();
        object first = 0L;
        int i = 0;
        foreach (Match m in RxEnumPair.Matches(body))
        {
            string label = m.Groups[1].Value;
            string value = Prim.GroupOrEmpty(m, 2);
            lines.Add(Unescape(label));
            lines.Add(value);
            if (i == 0 && value.Length > 0)

                first = value.IndexOf('.') >= 0 || value.IndexOf('e') >= 0
                        || value.IndexOf('E') >= 0
                    ? Prim.ParseDouble(value)
                    : (object)Prim.ParseInt(value, 10);
            i += 1;
        }
        return (string.Join("\n", lines) + "\n", first);
    }

    private static string HexUpper(long n) =>
        n < 0 ? "-" + Prim.Neg(n).ToString("X") : n.ToString("X");

    public static List<string> CheckOverrides(VarFile vf, VarFile model)
    {
        var byName = new Dictionary<string, GlobalVar>();
        foreach (GlobalVar v in model.Variables)
            if (v.Name.Length > 0)
                byName[v.Name] = v;
        var outList = new List<string>();
        foreach (GlobalVar v in vf.Variables)
        {
            if (v.Name.Length == 0)
            {
                outList.Add($"an override at offset 0x{HexUpper(v.Offset)} "
                            + $"has no name, so nothing in the model can "
                            + $"match it");
                continue;
            }
            if (!byName.TryGetValue(v.Name, out GlobalVar? m))
            {
                outList.Add($"{v.Name} is not a variable of the model, so "
                            + $"the engine would silently ignore this "
                            + $"override");
                continue;
            }
            if (m.TypeId != v.TypeId)
                outList.Add($"{v.Name} is {v.TypeName} here and {m.TypeName} "
                            + $"in the model");
            if (Math.Max(m.Count, 1L) < Math.Max(v.Count, 1L))
                outList.Add($"{v.Name} holds {v.Count} element(s) here and "
                            + $"{m.Count} in the model");
        }
        return outList;
    }

    public static VarFile Parse(string text, string name = "",
                                Func<string, object?>? resolveName = null)
    {
        var outFile = new VarFile(name);
        List<int>? declOrder = null;
        outFile.InitFunctions =
            new List<long>(new long[VarFileFormat.MAX_TRACKS]);

        outFile.HasInstanceBlock = true;
        long offset = 0;

        int n = 0;
        foreach (string raw in Prim.SplitLines(text))
        {
            n += 1;
            (string code, string comment) = SplitComment(raw);
            Dictionary<string, long> keys = KeysIn(comment);
            if (code.Length == 0)
            {
                Match? mOver = Prim.MatchAt(RxOverrides, Prim.Strip(comment));
                if (mOver is not null)
                {
                    outFile.OverridesModel =
                        Prim.ParseInt(mOver.Groups[1].Value, 16);
                    continue;
                }
                Match? mOrder = Prim.MatchAt(RxDeclOrder, Prim.Strip(comment));
                if (mOrder is not null)
                {
                    declOrder = new List<int>();
                    foreach (string piece in Prim.SplitWhitespace(
                                 mOrder.Groups[1].Value))
                        declOrder.Add((int)Prim.ParseInt(piece, 10));
                    continue;
                }
                Match? mInst = Prim.MatchAt(RxInstance, Prim.Strip(comment));
                if (mInst is not null)
                {
                    string reference = mInst.Groups["ref"].Value;
                    Match? hexed = Prim.FullMatch(RxHexKey, reference);
                    long key = hexed is not null
                        ? Prim.ParseInt(hexed.Groups[1].Value, 16)
                        : Lookup(reference, keys, resolveName) ?? 0;
                    long idxLong = Prim.ParseInt(mInst.Groups["n"].Value, 10);
                    if (idxLong > int.MaxValue)

                        throw new OverflowException(
                            $"instance function index {idxLong} is too large "
                            + $"to hold a list for");
                    int idx = (int)idxLong;
                    while (outFile.InstanceFunctions.Count <= idx)
                        outFile.InstanceFunctions.Add(0);
                    outFile.InstanceFunctions[idx] = key;
                    outFile.HasInstanceBlock = true;
                }
                continue;
            }

            Match? mTrack = Prim.MatchAt(RxTrack, code);
            if (mTrack is not null)
            {
                string reference = mTrack.Groups["ref"].Value;
                Match? hexed = Prim.FullMatch(RxHexKey, reference);
                long? key = hexed is not null
                    ? Prim.ParseInt(hexed.Groups[1].Value, 16)
                    : Lookup(reference, keys, resolveName);
                if (key is null)
                    throw new VarParseError(
                        $"track reference {Prim.Repr(reference)} has no key; "
                        + $"give it one in the trailing comment, "
                        + $"`// {reference} = 0xKEY`", n);
                long idx = Prim.ParseInt(mTrack.Groups["n"].Value, 10);
                if (idx >= VarFileFormat.MAX_TRACKS)
                    throw new VarParseError(
                        $"track{idx} is past the {VarFileFormat.MAX_TRACKS} "
                        + $"the file holds", n);
                outFile.InitFunctions[(int)idx] = key.Value;
                continue;
            }

            Match? mSep = Prim.MatchAt(RxSep, code);
            if (mSep is not null)
            {
                outFile.Variables.Add(new GlobalVar(
                    offset: offset, count: 1, dims: 0,
                    typeId: Tables.TypeSrcToId.TryGetValue("int", out int ti)
                        ? ti
                        : 33,
                    flags: VarFileFormat.VF_SEP)
                {
                    Name = "",
                    HelpText = Unescape(mSep.Groups["text"].Value),
                });
                continue;
            }

            Match? m = Prim.MatchAt(RxDecl, code);
            if (m is null)
                throw new VarParseError(
                    $"not a declaration: {Prim.Repr(code)}", n);

            int flags = 0;
            foreach (string word in Prim.SplitWhitespace(m.Groups["mods"].Value))
                flags |= Modifiers[word];
            string typeName = m.Groups["type"].Value;
            long typeId;
            if (Tables.TypeSrcToId.TryGetValue(typeName, out int knownId))
            {
                typeId = knownId;
            }
            else if (Prim.FullMatch(RxTypeN, typeName) is not null)
            {

                typeId = Prim.ParseInt(typeName.Substring(4), 10);
            }
            else
            {
                throw new VarParseError($"not a type: {Prim.Repr(typeName)}", n);
            }

            var sizes = new List<long>();
            foreach (Match dm in RxDim.Matches(m.Groups["dims"].Value))
                sizes.Add(Prim.ParseInt(dm.Groups[1].Value, 10));
            long count = 1;
            foreach (long s in sizes)
                count = Prim.Mul(count, s);

            Match? countNote = Prim.Search(RxCountNote, comment);
            if (countNote is not null)
                count = Prim.ParseInt(countNote.Groups[1].Value, 10);
            Match? cstNote = Prim.Search(RxCstNote, comment);
            Match? sizesNote = Prim.Search(RxSizesNote, comment);
            List<long> stored;
            if (sizesNote is not null)
            {
                stored = new List<long>();
                foreach (string x in sizesNote.Groups[1].Value.Split(','))
                    stored.Add(Prim.ParseInt(x, 10));
            }
            else
            {
                stored = new List<long>(sizes);
            }
            Match? atNote = Prim.Search(RxAtNote, comment);
            if (atNote is not null)
                offset = Prim.ParseInt(atNote.Groups[1].Value, 16);

            var v = new GlobalVar(
                offset: offset, count: count, dims: sizes.Count,
                typeId: typeId, flags: flags)
            {
                Name = Prim.Search(RxUnnamed, comment) is not null
                    ? ""
                    : m.Groups["name"].Value,
                DimSizes = stored,
            };
            if (cstNote is not null)
                v.EnumText = Unescape(cstNote.Groups[1].Value);
            string init = Prim.Strip(Prim.GroupOrEmpty(m, "init"));
            if (init.StartsWith("enum(", StringComparison.Ordinal))
            {
                (string enumText, object first) = EnumOf(init);
                v.EnumText = enumText;
                v.Flags |= VarFileFormat.VF_ENUM;
                Match? initNote = Prim.Search(RxInitNote, comment);
                v.Init = initNote is not null
                    ? Value(Prim.Strip(initNote.Groups[1].Value), typeId, keys,
                            resolveName)
                    : (object?)first;
            }
            else if (init.StartsWith("(", StringComparison.Ordinal)
                     && init.EndsWith(")", StringComparison.Ordinal))
            {
                List<string> parts = SplitTop(init.Substring(1, init.Length - 2));
                var values = new List<object?>();
                try
                {
                    foreach (string p in parts)
                        values.Add(Value(p, typeId, keys, resolveName));
                }
                catch (VarParseError exc)
                {

                    throw new VarParseError(exc.Message, n);
                }
                v.Init = values;
            }
            else if (init.Length > 0)
            {
                object? value;
                try
                {
                    value = Value(init, typeId, keys, resolveName);
                }
                catch (VarParseError exc)
                {
                    throw new VarParseError(exc.Message, n);
                }
                v.Init = count != 1 || sizes.Count > 0
                    ? (object?)new List<object?> { value }
                    : value;
            }

            if (v.EnumText.Length > 0)
                v.Flags |= VarFileFormat.VF_ENUM;
            Match? flagsNote = Prim.Search(RxFlagsNote, comment);
            Match? helpNote = Prim.Search(RxHelpNote, comment);

            string rest = RxFlagsNote.Replace(comment, "");
            rest = RxAtNote.Replace(rest, "");
            rest = RxSizesNote.Replace(rest, "");
            rest = RxCstNote.Replace(rest, "");
            rest = RxCountNote.Replace(rest, "");
            rest = RxInitNote.Replace(rest, "");
            rest = RxHelpNote.Replace(rest, "");
            rest = RxUnnamedNote.Replace(rest, "");

            rest = Prim.Strip(RxKeyNote.Replace(rest, ""), " ;");
            if (helpNote is not null)
            {
                v.HelpText = Unescape(helpNote.Groups[1].Value);
                v.Flags |= VarFileFormat.VF_HELP;
            }
            else if (rest.Length > 0)
            {
                v.HelpText = Unescape(rest);
                v.Flags |= VarFileFormat.VF_HELP;
            }
            if (flagsNote is not null)

                v.Flags = (int)Prim.ParseInt(flagsNote.Groups[1].Value, 16);
            outFile.Variables.Add(v);
            offset = Prim.Add(
                Prim.Add(v.Offset, 4L * sizes.Count),
                Prim.Mul(count > 0 ? count : 0,
                       VarFileFormat.ElemWidth(typeId)));
        }

        if (declOrder is not null)
        {

            var sorted = new List<int>(declOrder);
            sorted.Sort();
            bool ok = sorted.Count == outFile.Variables.Count;
            for (int i = 0; ok && i < sorted.Count; i++)
                ok = sorted[i] == i + 1;
            if (!ok)
                throw new VarParseError(
                    $"{name}: the declaration order note lists "
                    + $"{declOrder.Count} place(s) for "
                    + $"{outFile.Variables.Count} declaration(s), and must "
                    + "be a permutation of them");
            var placed = new GlobalVar[outFile.Variables.Count];
            for (int written = 0; written < declOrder.Count; written++)
                placed[declOrder[written] - 1] = outFile.Variables[written];
            outFile.Variables = new List<GlobalVar>(placed);
        }

        return outFile;
    }
}
