using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Text;
using BgeAi.Core;
using BgeAi.VarCompiler;

namespace BgeAi.Compiler;

public static class Sources
{

    private static string? _varDir;
    private static string? _keyTablePath;

    public static string VarDir
    {
        get
        {
            if (_varDir != null)
                return _varDir;
            string? env = Environment.GetEnvironmentVariable("IRISENG_AI_VARS");
            if (string.IsNullOrEmpty(env))
                throw new InvalidOperationException(
                    "the variable source directory is not set: assign "
                    + "Sources.VarDir, pass --vars, or set IRISENG_AI_VARS to "
                    + "the directory holding the .var sources");
            _varDir = Path.GetFullPath(env!);
            return _varDir;
        }
        set => _varDir = Path.GetFullPath(value);
    }

    public static string KeyTablePath
    {
        get
        {
            if (_keyTablePath != null)
                return _keyTablePath;
            string? env = Environment.GetEnvironmentVariable("IRISENG_AI_KEYS");
            if (string.IsNullOrEmpty(env))
                throw new InvalidOperationException(
                    "the key table is not set: assign Sources.KeyTablePath, "
                    + "pass --keys, or set IRISENG_AI_KEYS to the table whose "
                    + "first column lists the behaviour keys");
            _keyTablePath = Path.GetFullPath(env!);
            return _keyTablePath;
        }
        set => _keyTablePath = Path.GetFullPath(value);
    }

    private static string ReadTableText(string path)
    {
        byte[] raw = File.ReadAllBytes(path);
        var utf8 = new UTF8Encoding(encoderShouldEmitUTF8Identifier: false,
                                    throwOnInvalidBytes: true);
        return utf8.GetString(raw);
    }

    public static List<string> SplitLines(string s)
    {
        var outList = new List<string>();
        int i = 0, start = 0;
        while (i < s.Length)
        {
            char c = s[i];
            if (IsLineBoundary(c))
            {
                outList.Add(s.Substring(start, i - start));
                if (c == '\r' && i + 1 < s.Length && s[i + 1] == '\n')
                    i += 1;
                i += 1;
                start = i;
            }
            else
            {
                i += 1;
            }
        }
        if (start < s.Length)
            outList.Add(s.Substring(start));
        return outList;
    }

    private static bool IsLineBoundary(char c) =>
        c == '\n' || c == '\r' || c == '\v' || c == '\f'
        || c == '\u001c' || c == '\u001d' || c == '\u001e'
        || c == '\u0085' || c == '\u2028' || c == '\u2029';

    private static readonly Dictionary<int, OrderedMap<string, List<int>>> AmbiguousCache =
        new Dictionary<int, OrderedMap<string, List<int>>>();

    public static OrderedMap<string, (int Offset, int TypeId)> Table(int key)
    {
        var outMap = new OrderedMap<string, (int Offset, int TypeId)>();
        var seen = new OrderedMap<string, List<int>>();
        foreach (GlobalVar v in Model(key).Variables)
        {
            if (v.Name.Length == 0)
                continue;
            if (!seen.TryGetValue(v.Name, out List<int>? offsets))
            {
                offsets = new List<int>();
                seen[v.Name] = offsets;
            }

            int off = checked((int)v.Offset);
            offsets.Add(off);
            outMap[v.Name] = (off, checked((int)v.TypeId));
        }
        var dup = new OrderedMap<string, List<int>>();
        foreach (KeyValuePair<string, List<int>> kv in seen)
            if (kv.Value.Count > 1)
                dup[kv.Key] = kv.Value;
        AmbiguousCache[key] = dup;
        return outMap;
    }

    private static VarFile Model(int key)
    {
        if (ModelCache.TryGetValue(key, out VarFile? cached))
            return cached;
        string name = $"0x{unchecked((uint)key):X8}";
        string path = Path.Combine(VarDir, $"{name}.var");
        if (!File.Exists(path))
        {
            string bare = Path.Combine(VarDir,
                $"{unchecked((uint)key):X8}.var");
            if (File.Exists(bare))
                path = bare;
        }
        VarFile vf = VarParse.Parse(Cp1252.ReadFileText(path), name);
        ModelCache[key] = vf;
        return vf;
    }

    private static readonly Dictionary<int, VarFile> ModelCache = new();

    public static OrderedMap<string, List<int>> Ambiguous(int key)
    {
        if (!AmbiguousCache.ContainsKey(key))
            Table(key);
        return AmbiguousCache[key];
    }

    public static ParseHooks Hooks(int? ownModel, IDictionary<int, int>? others)
    {

        OrderedMap<string, (int Offset, int TypeId)> own =
            ownModel != null && ownModel.Value != 0
                ? Table(ownModel.Value)
                : new OrderedMap<string, (int Offset, int TypeId)>();

        var tables = new Dictionary<int, OrderedMap<string, (int Offset, int TypeId)>>();
        if (others != null)
            foreach (KeyValuePair<int, int> kv in others)
                tables[kv.Key] = Table(kv.Value);

        Func<int, string, (int Offset, int TypeId)?> ultraVar = (key, name) =>
        {
            if (!tables.TryGetValue(key, out OrderedMap<string, (int Offset, int TypeId)>? t))
                return null;
            if (!t.TryGetValue(name, out (int Offset, int TypeId) got))
                return null;
            return got;
        };

        Func<int, bool, string?> typeAt = (offset, isGlobal) =>
        {
            if (!isGlobal)
                return null;
            foreach (KeyValuePair<string, (int Offset, int TypeId)> kv in own)
            {
                if (kv.Value.Offset == offset)
                    return Tables.TypeSrcById.TryGetValue(kv.Value.TypeId,
                                                          out string? src)
                        ? src : null;
            }
            return null;
        };

        var globalsByName = new Dictionary<string, Slot>();
        foreach (KeyValuePair<string, (int Offset, int TypeId)> kv in own)
        {
            string src = Tables.TypeSrcById.TryGetValue(kv.Value.TypeId,
                                                        out string? s)
                ? s! : "int";
            globalsByName[kv.Key] = new Slot(kv.Key, src, kv.Value.Offset, true);
        }

        return new ParseHooks
        {
            GlobalsByName = globalsByName,
            UltraVar = ultraVar,
            TypeAt = typeAt,
            KeyType = KeyTypeOf,
        };
    }

    private static HashSet<int>? _behaviours;

    public static HashSet<int> Behaviours()
    {
        if (_behaviours != null)
            return _behaviours;
        var set = new HashSet<int>();
        List<string> rows = SplitLines(
            ReadTableText(KeyTablePath));
        for (int i = 1; i < rows.Count; i++)
        {
            string field = rows[i].Split('\t')[0];

            if (field.Length > 1 && field[0] == '0'
                && (field[1] == 'x' || field[1] == 'X'))
                field = field.Substring(2);
            set.Add(unchecked((int)Fct.ParseHex(field)));
        }
        _behaviours = set;
        return set;
    }

    public static int? KeyTypeOf(int key, string text) =>
        Tables.T[Behaviours().Contains(key) ? "TYPE_FUNCTIONREF"
                                            : "TYPE_GAMEOBJECT"];

    public static (int NodeCount, byte[] Blob) Build(
        string srcPath, string outPath, int? ownModel = null,
        IDictionary<int, int>? others = null)
    {

        string src = Cp1252.ReadFileText(srcPath);
        Function fn = Fct.ParseFunction(
            src, name: srcPath,
            hooks: Hooks(ownModel, others ?? new Dictionary<int, int>()));
        List<NodeTriple> nodes = Comp.CompileFunction(fn);
        var locals = new List<LocalEntry>();
        foreach (Decl x in fn.Decls)
            if (x.Slot != null)
                locals.Add(new LocalEntry(x.Slot.Value.Offset,
                                          x.Slot.Value.TypeId, x.Name));
        byte[] blob = OfcFmt.WriteFunction(
            nodes, stackSize: fn.StackSize, strings: fn.Strings, locals: locals);
        File.WriteAllBytes(outPath, blob);
        return (nodes.Count, blob);
    }
}
