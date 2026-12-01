using System;
using System.Collections.Generic;
using System.Globalization;
using System.Linq;
using System.Text;
using System.Text.RegularExpressions;
using BgeAi.Core;

using IrIndex = BgeAi.Core.Index;

namespace BgeAi.Compiler;

public sealed class FctParseError : Exception
{
    public int Line;

    public FctParseError(string message, int line = 0)
        : base(line != 0 ? $"line {line}: {message}" : message)
    {
        Line = line;
    }
}

public sealed class Token
{
    public string Kind;
    public string Text;
    public int Line;
    public object? Value;

    public Token(string kind, string text, int line, object? value = null)
    {
        Kind = kind;
        Text = text;
        Line = line;
        Value = value;
    }
}

public sealed class Slot
{
    public string Name;
    public string TypeName;
    public int Offset;
    public bool IsGlobal;
    public int[] Dims;

    public Slot(string name, string typeName, int offset, bool isGlobal,
                int[]? dims = null)
    {
        Name = name;
        TypeName = typeName;
        Offset = offset;
        IsGlobal = isGlobal;
        Dims = dims ?? Array.Empty<int>();
    }
}

public sealed class Scope
{
    public readonly OrderedMap<string, Slot> Locals = new OrderedMap<string, Slot>();
    public readonly Dictionary<string, Slot> Globals;
    public int NextOffset;

    public int HighWater;

    public int Leak;

    public Scope(Dictionary<string, Slot>? globalsByName = null)
    {
        Globals = globalsByName != null
            ? new Dictionary<string, Slot>(globalsByName)
            : new Dictionary<string, Slot>();
        NextOffset = 0;
        HighWater = 0;
        Leak = 0;
    }

    public Slot DeclareLocal(string typeName, string name, IList<int>? dims = null,
                             int? at = null)
    {
        int size = Fct.TypeSize(Fct.TypeId(typeName));
        if (at != null)

            NextOffset = at.Value;

        int[] dimArray = dims != null ? dims.ToArray() : Array.Empty<int>();
        var slot = new Slot(name, typeName, NextOffset, false, dimArray);
        if (dimArray.Length != 0)
        {
            NextOffset += 4 * dimArray.Length;
            Leak += 4 * dimArray.Length;
        }
        int count = 1;
        foreach (int d in dimArray)
            count *= d;
        NextOffset += size * count;
        HighWater = Math.Max(HighWater, NextOffset);
        Locals[name] = slot;
        return slot;
    }

    public Slot? Lookup(string name)
    {
        Slot? local = Locals.GetOrDefault(name);
        if (local != null)
            return local;
        return Globals.TryGetValue(name, out Slot? g) ? g : null;
    }
}

public sealed class ParseHooks
{

    public Dictionary<string, Slot>? GlobalsByName;

    public Func<string, int?>? ResolveName;

    public Func<string, ICollection<int>?>? NameCandidates;

    public Func<int, string, (int Offset, int TypeId)?>? UltraVar;

    public Func<int, string, int?>? KeyType;

    public Func<int, bool, string?>? TypeAt;

    public Func<int, bool, int?>? DefaultObject;
}

public sealed class Parser
{
    public List<Token> T;
    public int I;
    public Scope Scope;
    public List<byte> Strings = new List<byte>();

    public Dictionary<int, List<(string Name, int Key)>> KeyNotes;
    private readonly Dictionary<(int, string), int> _noteUse =
        new Dictionary<(int, string), int>();

    private readonly Dictionary<string, HashSet<int>> _noteKeys =
        new Dictionary<string, HashSet<int>>();

    public Func<string, int?>? ResolveName;
    public Func<string, ICollection<int>?>? NameCandidates;
    public Func<int, string, (int Offset, int TypeId)?>? UltraVarHook;
    public Func<int, string, int?>? KeyTypeHook;
    public Func<int, bool, string?>? TypeAtHook;
    public Func<int, bool, int?>? DefaultObjectHook;

    public Parser(List<Token> tokens, Scope scope,
                  Dictionary<int, List<string>>? comments = null)
    {
        T = tokens;
        I = 0;
        Scope = scope;
        KeyNotes = Fct.KeyNotes(comments ?? new Dictionary<int, List<string>>());
        foreach (List<(string Name, int Key)> rows in KeyNotes.Values)
        {
            foreach ((string name, int key) in rows)
            {
                if (!_noteKeys.TryGetValue(name, out HashSet<int>? set))
                {
                    set = new HashSet<int>();
                    _noteKeys[name] = set;
                }
                set.Add(key);
            }
        }
    }

    public Token Tok => T[I];

    public bool At(string text) =>
        Tok.Text == text && (Tok.Kind == "punct" || Tok.Kind == "ident");

    public Token Take(string text)
    {
        if (!At(text))
            throw new FctParseError(
                $"expected {Fct.Repr(text)}, found {Fct.Repr(Tok.Text)}", Tok.Line);
        Token tok = Tok;
        I += 1;
        return tok;
    }

    public bool Accept(string text)
    {
        if (At(text))
        {
            I += 1;
            return true;
        }
        return false;
    }

    public Expr BoolExpression()
    {
        Expr node = Relation();
        while (Fct.Bool.Contains(Tok.Text) && Tok.Kind == "punct")
        {
            string op = Tok.Text;
            I += 1;
            Expr right = Relation();
            node = new Binary(
                op == "&&sp" ? "&&" : op, node, right,
                op == "||" ? Ir.P_OR : Ir.P_AND,
                kid: Tables.K[op == "||" ? "KEYWORD_OR" : "KEYWORD_AND"],
                branch: op == "&&sp",
                spelling: op == "&&sp" ? "&&sp" : null);
        }
        return node;
    }

    public Expr Relation()
    {
        Expr node = Expression();
        while (Tok.Kind == "punct"
               && (Fct.Rel.Contains(Tok.Text) || Fct.RelTyped.ContainsKey(Tok.Text)))
        {
            string? spelled = Fct.RelTyped.ContainsKey(Tok.Text) ? Tok.Text : null;
            string op = Fct.RelTyped.TryGetValue(Tok.Text, out string? mapped)
                ? mapped! : Tok.Text;
            I += 1;
            Expr right = Expression();
            node = new Binary(
                op, node, right, Ir.P_CMP,
                kid: spelled != null
                    ? Tables.K[Fct.TypedSpelling[spelled!]]
                    : Opcode(op, node, right),
                spelling: spelled);
        }
        return node;
    }

    public Expr Expression()
    {
        Expr node = Factor();
        while (Tok.Kind == "punct"
               && (Fct.Arith.Contains(Tok.Text) || Fct.ArithTyped.ContainsKey(Tok.Text)))
        {
            string? spelled = Fct.ArithTyped.ContainsKey(Tok.Text) ? Tok.Text : null;
            string op = Fct.ArithTyped.TryGetValue(Tok.Text, out string? mapped)
                ? mapped! : Tok.Text;
            I += 1;
            Expr right = Factor();
            node = new Binary(
                op, node, right, Ir.P_ADD,
                kid: spelled != null
                    ? Tables.K[Fct.TypedSpelling[spelled!]]
                    : Opcode(op, node, right),
                spelling: spelled);
        }
        return node;
    }

    public Expr Factor()
    {

        Token tok = Tok;
        if ((tok.Text == "o!" || tok.Text == "i!") && tok.Kind == "punct")
        {
            I += 1;
            return new Unary("!", Factor(), Ir.P_UNARY,
                             kid: Tables.K[Fct.TypedSpelling[tok.Text]],
                             spelling: tok.Text);
        }
        if ((tok.Text == "!" || tok.Text == "-" || tok.Text == "~")
            && tok.Kind == "punct")
        {
            I += 1;
            Expr operand = Factor();
            int kid;
            if (tok.Text == "!")
                kid = TypeOf(operand) == "object"
                    ? Tables.K["KEYWORD_NOTOBJ"] : Tables.K["KEYWORD_NOT"];
            else if (tok.Text == "-")
                kid = TypeOf(operand) == "vector"
                    ? Tables.K["KEYWORD_VECNEG"] : Tables.K["KEYWORD_NEG"];
            else
                kid = Tables.K["KEYWORD_INVERT"];
            return new Unary(tok.Text, operand, Ir.P_UNARY, kid: kid);
        }
        if (Accept("("))
        {
            Expr inner = BoolExpression();
            Take(")");
            return inner;
        }
        return Primary();
    }

    private int? Opcode(string op, Expr left, Expr right)
    {
        Dictionary<string, string>? table = Fct.TypedOps.GetOrDefault(op);
        if (table == null)
            return null;
        string? lt = TypeOf(left), rt = TypeOf(right);
        if (op == "*")
        {
            if (lt == "vector")
                return Tables.K["KEYWORD_VECMUL"];
            if (rt == "vector")
                return Tables.K["KEYWORD_VECMUL2"];
            return Tables.K["KEYWORD_MUL"];
        }
        if (op == "+" && lt == "text")

            return Tables.K["KEYWORD_TEXTPLUS"];
        foreach (string want in new[] { "vector", "object" })
        {
            if (table.ContainsKey(want) && (lt == want || rt == want))
                return Tables.K[table[want]];
        }

        return Tables.K[table[Fct.NoType]];
    }

    public string? TypeOf(Expr? e)
    {
        if (e is Const c)
            return string.IsNullOrEmpty(c.TypeName) ? "int" : c.TypeName;
        if (e is Var || e is UltraVar)
        {
            string name = e.Name;
            Slot? slot = Scope.Lookup(name) ?? ByOffsetName(name);
            if (slot != null)
                return slot.TypeName;

            return e.Raw != null ? Fct.PlainKey(e.Raw.Value.WParam) : null;
        }
        if (e is Field f)
        {
            FieldDef? entry = Fct.FieldFor(f.Name);
            return entry != null ? Fct.Plain(entry.Ret) : null;
        }
        if (e is IrIndex ix)
            return TypeOf(ix.Base);
        if (e is Call call)
        {
            FunctionDef? entry = Fct.FunctionBySrc(call.Name);
            return entry != null ? Fct.Plain(entry.Ret) : null;
        }
        if (e is Unary u)
            return u.Op == "!" ? "int" : TypeOf(u.Operand);
        if (e is Binary b)
        {
            if (Fct.Rel.Contains(b.Op) || Fct.Bool.Contains(b.Op))
                return "int";
            string? lt = TypeOf(b.Left), rt = TypeOf(b.Right);
            if (lt == "vector" || rt == "vector")
                return "vector";
            return lt ?? rt;
        }
        return null;
    }

    public Expr Primary()
    {
        Token tok = Tok;
        if (tok.Kind == "int")
        {
            I += 1;

            long value = (long)tok.Value!;
            if (value > 0x7FFFFFFFL)
                value -= 0x100000000L;
            return Postfix(new Const(
                tok.Text, "int",
                raw: (Tables.C["CATEG_TYPE"], Fct.Low32(value),
                      Tables.T["TYPE_INT"])));
        }
        if (tok.Kind == "float")
        {
            I += 1;
            int bits = Fct.FloatBits((double)tok.Value!);
            return Postfix(new Const(
                tok.Text, "float",
                raw: (Tables.C["CATEG_TYPE"], bits, Tables.T["TYPE_FLOAT"])));
        }
        if (tok.Kind == "str")
        {
            I += 1;
            return Postfix(Reference(tok));
        }
        if (Accept("@"))
            return Postfix(Ultra());
        if (tok.Kind == "ident")
        {
            I += 1;
            if (At("("))
                return Postfix(CallOf(tok.Text, null));
            return Postfix(NameOf(tok));
        }
        throw new FctParseError($"not an expression: {Fct.Repr(tok.Text)}", tok.Line);
    }

    public Expr Postfix(Expr node)
    {
        while (true)
        {
            if (At(".") && T[I + 1].Kind == "ident")
            {
                I += 1;
                string name = "." + Tok.Text;
                I += 1;
                FieldDef? entry = Fct.FieldFor(name);
                if (entry == null)
                    throw new FctParseError(
                        $"no such field {Fct.Repr(name)}", Tok.Line);

                node = new Field(node, name,
                                 raw: (Tables.C["CATEG_FIELD"], 0, entry.Id));
                continue;
            }
            if (At("["))
            {
                var indices = new List<Expr>();
                while (Accept("["))
                {
                    indices.Add(BoolExpression());
                    Take("]");
                }

                node = new IrIndex(Fct.AsArray(node, indices.Count), indices);
                continue;
            }
            return node;
        }
    }

    public Expr NameOf(Token tok)
    {
        if (Fct.Named.TryGetValue(tok.Text, out string? namedType))

            return new Const(tok.Text, Fct.Plain(namedType),
                             raw: (Tables.C["CATEG_TYPE"], 0, Tables.T[namedType!]));
        Slot? slot = Scope.Lookup(tok.Text);
        if (slot == null)
        {

            slot = ByOffsetName(tok.Text);
            if (slot == null)
                throw new FctParseError(
                    $"undeclared {Fct.Repr(tok.Text)}", tok.Line);
        }
        int ctype = slot.IsGlobal
            ? Tables.C["CATEG_GLOBALVAR"] : Tables.C["CATEG_LOCALVAR"];
        return new Var(tok.Text, offset: slot.Offset, isGlobal: slot.IsGlobal,
                       raw: (ctype, slot.Offset, Fct.TypeId(slot.TypeName)));
    }

    public Expr CallOf(string name, Expr? receiver)
    {
        Take("(");
        var args = new List<Expr>();
        if (!At(")"))
        {
            args.Add(BoolExpression());
            while (Accept(","))
                args.Add(BoolExpression());
        }
        Take(")");
        if (name == "float" && args.Count == 1 && args[0] is Const fc)
        {

            long bits = unchecked((uint)fc.Raw!.Value.LParam);
            if (bits >= 0x80000000L)
                bits -= 0x100000000L;
            return new Const(
                $"float(0x{unchecked((uint)bits):X8})", "float",
                raw: (Tables.C["CATEG_TYPE"], Fct.Low32(bits),
                      Tables.T["TYPE_FLOAT"]));
        }
        if (name == "push" || name == "pop" || name == "popsp"
            || name == "popnow" || name == "during_init")

            return new Call(name, args, receiver);
        FunctionDef? entry = Fct.FunctionBySrc(name);
        if (entry == null)
        {
            if (name.StartsWith("fn_0x", StringComparison.Ordinal))
                return new Call(name, args, receiver,
                                fid: Fct.HexToId(name.Substring(5)));
            throw new FctParseError($"no such function {Fct.Repr(name)}", Tok.Line);
        }

        if (args.Count != entry.Params.Length)
            throw new FctParseError(
                $"{name} takes {entry.Params.Length} argument(s), "
                + $"{args.Count} given; the interpreter pops "
                + $"{entry.Params.Length} either way",
                Tok.Line);
        Fct.RetypeKeyArgs(entry, args);
        return new Call(name, args, receiver, fid: entry.Id);
    }

    public Expr Ultra()
    {
        Expr receiver = Primary();
        Token tok = Tok;
        if (tok.Kind != "ident")
            throw new FctParseError("expected a call or variable after @", tok.Line);
        I += 1;
        if (At("("))
            return CallOf(tok.Text, receiver);

        string path = tok.Text;
        int peek = I;
        string? bestPath = null;
        int bestAt = peek;
        while (true)
        {
            if (T[peek].Text == "[" && T[peek + 1].Kind == "int"
                && T[peek + 2].Text == "]")
            {
                path += $"[{T[peek + 1].Text}]";
                peek += 3;
            }
            else if (T[peek].Text == "." && T[peek + 1].Kind == "ident")
            {
                path += $".{T[peek + 1].Text}";
                peek += 2;
            }
            else
            {
                break;
            }
            bestPath = path;
            bestAt = peek;
        }

        (int CType, int LParam, int WParam)? raw = null;
        int? key = receiver.Key;
        if (key == null && DefaultObjectHook != null)
        {

            int? off = receiver.Offset;
            if (off != null)
                key = DefaultObjectHook(off.Value, receiver.IsGlobal);
        }
        if (key != null && UltraVarHook != null)
        {

            (int Offset, int TypeId)? got = UltraVarHook(key.Value, tok.Text);
            if (got == null && bestPath != null)
            {
                got = UltraVarHook(key.Value, bestPath);
                if (got != null)
                    I = bestAt;
            }
            if (got != null)
                raw = (Tables.C["CATEG_GLOBALVAR"], got.Value.Offset,
                       got.Value.TypeId);
        }
        if (raw == null)
        {
            Slot? slot = Scope.Lookup(tok.Text);
            if (slot != null)
                raw = (Tables.C["CATEG_GLOBALVAR"], slot.Offset,
                       Fct.TypeId(slot.TypeName));
        }
        if (raw == null)
        {

            Slot? got = ByOffsetName(tok.Text);
            if (got != null)
                raw = (Tables.C["CATEG_GLOBALVAR"], got.Offset,
                       Fct.TypeId(got.TypeName));
        }
        if (raw == null)
            throw new FctParseError(
                $"cannot place {Fct.Repr(tok.Text)} in the receiver's variables",
                tok.Line);
        return new UltraVar(receiver, tok.Text, raw: raw);
    }

    public Expr StringConst(string text)
    {
        byte[] raw = Cp1252.GetBytesReplace(text);
        int offset = Strings.Count;
        Strings.AddRange(raw);
        Strings.Add(0);
        string shown = text.Replace("\\", "\\\\").Replace("\"", "\\\"");
        return new Const($"\"{shown}\"", "string",
                         raw: (Tables.C["CATEG_TYPE"], offset,
                               Tables.T["TYPE_STRING"]));
    }

    public Expr Reference(Token tok)
    {
        string text = (string)tok.Value!;
        Match m = Fct.ReferenceRe.Match(text);
        if (!m.Success && !NamesAMember(text, tok.Line))

            return StringConst(text);
        int key = m.Success
            ? unchecked((int)Fct.ParseHex(m.Groups[1].Value))
            : KeyFor(text, tok.Line);
        int typeId = Tables.T["TYPE_KEY"];
        if (KeyTypeHook != null)
        {
            int? got = KeyTypeHook(key, text);

            if (got != null && got.Value != 0)
                typeId = got.Value;
        }
        return new Const(text, Fct.PlainKey(typeId), key: key,
                         raw: (Tables.C["CATEG_TYPE"], key, typeId));
    }

    public bool NamesAMember(string text, int line)
    {
        if (_noteKeys.ContainsKey(text))
            return true;
        if (NameCandidates != null)
        {
            ICollection<int>? got = NameCandidates(text);
            return got != null && got.Count > 0;
        }
        return ResolveName != null && ResolveName(text) != null;
    }

    public int KeyFor(string text, int line)
    {
        var keys = new List<int>();
        if (KeyNotes.TryGetValue(line, out List<(string Name, int Key)>? rows))
        {
            foreach ((string name, int k) in rows)
                if (name == text)
                    keys.Add(k);
        }
        if (keys.Count > 0)
        {

            _noteUse.TryGetValue((line, text), out int seen);
            _noteUse[(line, text)] = seen + 1;
            return keys[Math.Min(seen, keys.Count - 1)];
        }

        HashSet<int> noted = _noteKeys.TryGetValue(text, out HashSet<int>? nk)
            ? nk : new HashSet<int>();
        if (noted.Count == 1)
            return noted.First();
        ICollection<int>? got = NameCandidates != null ? NameCandidates(text) : null;
        if (got != null && got.Count > 0)
        {
            if (got.Count == 1)
                return got.First();

            List<int> ordered = got.OrderBy(k => unchecked((uint)k)).ToList();
            string shown = string.Join(
                ", ", ordered.Take(6).Select(k => $"0x{unchecked((uint)k):X8}"));
            string more = got.Count <= 6 ? "" : $", +{got.Count - 6} more";
            throw new FctParseError(
                $"{Fct.Repr(text)} names {got.Count} members ({shown}{more}); say "
                + $"which with a trailing comment, `// {text} = 0xKEY`",
                line);
        }
        if (ResolveName != null)
        {
            int? key = ResolveName(text);
            if (key != null)
                return key.Value;
        }
        throw new FctParseError(
            $"reference {Fct.Repr(text)} is not in the library; give its key with "
            + $"a trailing comment, `// {text} = 0xKEY`", line);
    }

    public Slot? ByOffsetName(string text)
    {
        Match m = Fct.OffsetNameRe.Match(text);
        if (!m.Success)
            return null;
        string stem = m.Groups[1].Value;
        string? typeName = m.Groups[2].Success ? m.Groups[2].Value : null;
        string digits = m.Groups[3].Value;
        bool isGlobal = stem == "g";
        int offset = unchecked((int)Fct.ParseHex(digits));
        if (typeName == null || !Fct.SourceTypes.ContainsKey(typeName))
            typeName = UnnamedType(offset, isGlobal);
        return new Slot(text, typeName, offset, isGlobal);
    }

    public string UnnamedType(int offset, bool isGlobal)
    {
        if (TypeAtHook != null)
        {
            string? got = TypeAtHook(offset, isGlobal);
            if (!string.IsNullOrEmpty(got))
                return got!;
        }
        return "int";
    }

    public List<Stmt> Block()
    {
        var outList = new List<Stmt>();
        Take("{");
        int mark = Scope.NextOffset;
        int leak = Scope.Leak;

        var saved = new Dictionary<string, Slot>();
        foreach (string k in Scope.Locals.KeyList())
            saved[k] = Scope.Locals[k];
        while (!At("}"))
        {
            if (Tok.Kind == "end")
                throw new FctParseError("unclosed block", Tok.Line);
            outList.AddRange(Statement());
        }
        Take("}");
        foreach (string name in Scope.Locals.KeyList())
        {
            if (!saved.TryGetValue(name, out Slot? was))
            {
                Scope.Locals.Remove(name);
            }
            else if (!ReferenceEquals(Scope.Locals[name], was))
            {

                Scope.Locals[name] = was;
            }
        }
        Scope.NextOffset = mark + (Scope.Leak - leak);
        return outList;
    }

    public List<Stmt> Statement()
    {
        Token tok = Tok;
        if (tok.Kind == "end")
            throw new FctParseError("unexpected end of file", tok.Line);

        if (tok.Kind == "ident"
            && (Fct.TypeWords.Contains(tok.Text) || Fct.Modifiers.Contains(tok.Text)
                || Fct.UnnamedTypeRe.IsMatch(tok.Text)))
            return Declaration();

        if (tok.Kind == "ident")
        {
            string word = tok.Text;
            if (word == "if")
                return new List<Stmt> { IfStatement() };
            if (Fct.LoopWords.TryGetValue(word, out string? loopKeyword))
            {
                I += 1;
                Take("(");
                Expr cond = BoolExpression();
                Take(")");
                return new List<Stmt>
                    { new SWhile(cond, Block(), keyword: loopKeyword!) };
            }
            if (word == "jumpfalse" && T[I + 1].Text == "(")
            {

                I += 1;
                Take("(");
                Expr cond = BoolExpression();
                Take(",");
                string label = Tok.Text;
                I += 1;
                Take(")");
                Take(";");
                return new List<Stmt>
                {
                    new SIf(new Unary("!", cond, Ir.P_UNARY),
                            new List<Stmt> { new SGoto(label) },
                            new List<Stmt>(),
                            kid: Tables.K["KEYWORD_JUMPFALSESP"]),
                };
            }
            if (word == "for")
                return new List<Stmt> { ForStatement() };
            if (word == "switch")
            {
                I += 1;
                Take("(");
                Expr value = BoolExpression();
                Take(")");
                return new List<Stmt> { new SSwitch(value, Block()) };
            }

            if (word == "case" && CaseLabelAhead())
            {
                I += 1;
                Expr value = BoolExpression();
                Take(":");
                return new List<Stmt> { new SCase(value) };
            }
            if (word == "default" && T[I + 1].Text == ":")
            {
                I += 1;
                Take(":");
                return new List<Stmt> { new SCase(null) };
            }
            if (word == "goto")
            {
                I += 1;
                string name = Tok.Text;
                I += 1;
                Take(";");
                return new List<Stmt> { new SGoto(name) };
            }

            if (T[I + 1].Text == ":" && T[I + 1].Kind == "punct")
            {
                I += 2;
                return new List<Stmt> { new SLabel(word) };
            }
            if (T[I + 1].Text == ";" && Fct.PlainWords.Contains(word))
            {
                I += 2;
                return new List<Stmt> { new SKeyword(word) };
            }
        }

        return new List<Stmt> { ExpressionStatement() };
    }

    public bool CaseLabelAhead()
    {
        int depth = 0;
        for (int j = I + 1; j < T.Count; j++)
        {
            Token tok = T[j];
            if (tok.Kind != "punct")
                continue;
            if (tok.Text == "(" || tok.Text == "[")
                depth += 1;
            else if (tok.Text == ")" || tok.Text == "]")
                depth -= 1;
            else if (depth == 0)
            {
                if (tok.Text == ":")
                    return true;
                if (tok.Text == ";" || tok.Text == "{" || tok.Text == "}")
                    return false;
            }
        }
        return false;
    }

    public Stmt IfStatement()
    {
        Take("if");
        Take("(");
        Expr cond = BoolExpression();
        Take(")");
        List<Stmt> thenBody = Block();
        var elseBody = new List<Stmt>();
        if (At("else"))
        {
            I += 1;
            elseBody = Block();
        }
        return new SIf(cond, thenBody, elseBody);
    }

    public Stmt ForStatement()
    {
        Take("for");
        Take("(");
        List<Stmt> init = At(";")
            ? new List<Stmt>()
            : new List<Stmt> { ExpressionStatement(null) };
        Take(";");
        Expr cond = BoolExpression();
        Take(";");
        List<Stmt> step = At(")")
            ? new List<Stmt>()
            : new List<Stmt> { ExpressionStatement(null) };
        Take(")");
        return new SFor(init, cond, step, Block());
    }

    public Stmt ExpressionStatement(string? end = ";")
    {
        Expr target = BoolExpression();
        if ((Tok.Text == "++" || Tok.Text == "--") && Tok.Kind == "punct")
        {
            string op = Tok.Text;
            I += 1;
            if (end == ";")
                Take(";");
            var node = new SAssign(op, target, null);
            node.Kid = Tables.K[op == "++" ? "KEYWORD_INCAFFECT" : "KEYWORD_DECAFFECT"];
            return node;
        }
        if (Fct.Assign.Contains(Tok.Text) && Tok.Kind == "punct")
        {
            string op = Tok.Text;
            I += 1;
            Expr value = BoolExpression();
            if (end == ";")
                Take(";");
            var node = new SAssign(op, target, value);
            node.Kid = AssignOpcode(op, target, value);
            return node;
        }
        if (end == ";")
            Take(";");
        return new SExpr(target);
    }

    public List<Stmt> Declaration()
    {
        var mods = new List<string>();
        while (Fct.Modifiers.Contains(Tok.Text))
        {
            mods.Add(Tok.Text);
            I += 1;
        }
        string typeName = Tok.Text;
        if (!Fct.TypeWords.Contains(typeName) && !Fct.UnnamedTypeRe.IsMatch(typeName))
            throw new FctParseError($"not a type: {Fct.Repr(typeName)}", Tok.Line);
        I += 1;
        var outList = new List<Stmt>();
        while (true)
        {
            string name = Tok.Text;
            I += 1;
            var dims = new List<int>();
            while (Accept("["))
            {
                dims.Add(unchecked((int)(long)Tok.Value!));
                I += 1;
                Take("]");
            }
            string? init = null;
            if (Accept("="))
                init = DeclarationInit();
            int? at = null;
            Match m = Fct.LocalAtRe.Match(name);
            if (m.Success)
                at = unchecked((int)Fct.ParseHex(m.Groups[1].Value));
            Slot slot = Scope.DeclareLocal(typeName, name, dims, at: at);
            outList.Add(new Decl(typeName, name, dims: dims, init: init,
                                 modifiers: new List<string>(mods),
                                 slot: (slot.Offset, Fct.TypeId(typeName))));
            if (!Accept(","))
                break;
        }
        Take(";");
        return outList;
    }

    public string DeclarationInit()
    {
        int depth = 0;
        int start = I;
        while (true)
        {
            Token t = Tok;
            if (t.Kind == "end")
                throw new FctParseError("unterminated initialiser", t.Line);
            if (t.Text == "(")
                depth += 1;
            else if (t.Text == ")")
                depth -= 1;
            else if (depth == 0 && (t.Text == ";" || t.Text == ","))
                break;
            I += 1;
        }
        var parts = new List<string>();
        for (int j = start; j < I; j++)
            parts.Add(T[j].Text);
        return string.Join(" ", parts);
    }

    public int AssignOpcode(string op, Expr target, Expr value)
    {
        string? t = TypeOf(target);
        CheckAssignWidth(op, target, value, t);
        if (op == "=")
        {

            string? prefix = t != null && Fct.AffectPrefix.TryGetValue(t, out string? p)
                ? p : null;

            if (prefix == "VEC" && target is Field)
            {
                string? vt = TypeOf(value);
                if (vt != null && vt != "vector")
                    return Tables.K["KEYWORD_AFFECT"];
            }
            if (prefix != null && Tables.K.ContainsKey($"KEYWORD_{prefix}AFFECT"))
                return Tables.K[$"KEYWORD_{prefix}AFFECT"];
            return Tables.K["KEYWORD_AFFECT"];
        }
        string stem = Fct.AffectStem[op];
        if (t == "vector" && Tables.K.ContainsKey($"KEYWORD_VEC{stem}"))
            return Tables.K[$"KEYWORD_VEC{stem}"];
        return Tables.K[$"KEYWORD_{stem}"];
    }

    public void CheckAssignWidth(string op, Expr target, Expr value, string? t)
    {
        if (op != "=")
            return;

        if (!string.IsNullOrEmpty(value.Spelling))
            return;
        string? vt = TypeOf(value);
        if (t == null || vt == null || t == vt)
            return;
        if ((t == "vector" || vt == "vector") && !(t == "vector" && vt == "vector"))
        {

            if (t == "vector" && target is Field)
                return;
            string wide = vt == "vector" ? vt : t;
            string narrow = vt == "vector" ? t : vt;
            throw new FctParseError(
                $"{wide} assigned to {narrow} in `{op}`; a vector is three "
                + "words and this copies one. Name the component "
                + "(`.x`, `.y`, `.z`) if that is what was meant",
                Tok.Line);
        }
    }
}

public static class Fct
{

    private static readonly string[] PunctSource =
    {
        "<<", ">>", "==", "!=", "<=", ">=", "&&", "||",
        "<<=", ">>=", "&&sp",
        "++", "--", "+=", "-=", "*=", "/=", "|=", "&=", "^=",
        "(", ")", "[", "]", "{", "}", ",", ";", ":", "@", ".",
        "+", "-", "*", "/", "%", "&", "|", "^", "~", "!", "<", ">", "=",
    };

    private static readonly string[] Punct =
        PunctSource.OrderByDescending(s => s.Length).ToArray();

    public static readonly Dictionary<string, string> TypedSpelling = new()
    {
        ["o!="] = "KEYWORD_OBJDIFFERENT", ["o=="] = "KEYWORD_OBJEQUAL",
        ["o!"] = "KEYWORD_NOTOBJ",
        ["v**"] = "KEYWORD_VECMUL2", ["v*"] = "KEYWORD_VECMUL",
        ["v=="] = "KEYWORD_VECEQUAL", ["v!="] = "KEYWORD_VECDIFFERENT",
        ["v+"] = "KEYWORD_VECPLUS", ["v-"] = "KEYWORD_VECMINUS",
        ["v/"] = "KEYWORD_VECDIV",
        ["t+"] = "KEYWORD_TEXTPLUS",

        ["i!="] = "KEYWORD_DIFFERENT", ["i=="] = "KEYWORD_EQUAL",
        ["i!"] = "KEYWORD_NOT",
        ["i+"] = "KEYWORD_PLUS", ["i-"] = "KEYWORD_MINUS",
        ["i*"] = "KEYWORD_MUL", ["i/"] = "KEYWORD_DIV",
    };

    private static readonly string[] Spellings =
        TypedSpelling.Keys.OrderByDescending(s => s.Length).ToArray();

    private static readonly Regex IdentRe = new Regex(@"\G[A-Za-z_][A-Za-z_0-9]*");
    private static readonly Regex HexRe = new Regex(@"\G0[xX][0-9a-fA-F]+");
    private static readonly Regex BinRe = new Regex(@"\G0[bB][01]+");
    private static readonly Regex FloatRe =
        new Regex(@"\G(?:\d+\.\d*|\.\d+)(?:[eE][-+]?\d+)?");
    private static readonly Regex IntRe = new Regex(@"\G\d+");

    public static string? SpellingAt(string src, int i)
    {
        if ("ovti".IndexOf(src[i]) < 0)
            return null;
        if (i != 0 && (char.IsLetterOrDigit(src[i - 1]) || src[i - 1] == '_'))
            return null;
        foreach (string sp in Spellings)
        {
            if (!StartsWithAt(src, sp, i))
                continue;

            int afterAt = i + sp.Length;
            char after = afterAt < src.Length ? src[afterAt] : '\0';
            bool haveAfter = afterAt < src.Length;
            if (sp == "o!" || sp == "i!")
            {

                if (haveAfter
                    && (char.IsLetterOrDigit(after) || "_(@\"-!".IndexOf(after) >= 0))
                    return sp;
                return null;
            }
            if (haveAfter && (after == ' ' || after == '\t'))
                return sp;
        }
        return null;
    }

    public static List<Token> Lex(string src, Dictionary<int, List<string>>? comments = null)
    {
        var outList = new List<Token>();
        int line = 1;
        int i = 0;
        int n = src.Length;
        while (i < n)
        {
            char ch = src[i];
            if (ch == '\n')
            {
                line += 1;
                i += 1;
                continue;
            }
            if (ch == ' ' || ch == '\t' || ch == '\r')
            {
                i += 1;
                continue;
            }
            if (StartsWithAt(src, "//", i))
            {
                int j = i;
                while (j < n && src[j] != '\n')
                    j += 1;
                if (comments != null)
                {
                    if (!comments.TryGetValue(line, out List<string>? texts))
                    {
                        texts = new List<string>();
                        comments[line] = texts;
                    }
                    texts.Add(src.Substring(i + 2, j - (i + 2)).Trim());
                }
                i = j;
                continue;
            }
            if (ch == '"')
            {

                int j = i + 1;
                var value = new StringBuilder();
                while (j < n && src[j] != '"')
                {
                    if (src[j] == '\n')
                        throw new FctParseError("unterminated string", line);
                    if (src[j] == '\\' && j + 1 < n
                        && (src[j + 1] == '\\' || src[j + 1] == '"'))
                    {
                        value.Append(src[j + 1]);
                        j += 2;
                        continue;
                    }
                    value.Append(src[j]);
                    j += 1;
                }
                int end = Math.Min(j + 1, n);
                outList.Add(new Token("str", src.Substring(i, end - i), line,
                                      value.ToString()));
                i = j + 1;
                continue;
            }

            bool matchedNumber = false;
            foreach ((Regex pat, string kind) in NumberPatterns)
            {
                Match m = pat.Match(src, i);
                if (!m.Success)
                    continue;
                string text = m.Value;
                object value;
                if (kind == "float")
                    value = FloatLiteral(text);
                else if (text.Length >= 2
                         && (text[1] == 'b' || text[1] == 'B') && text[0] == '0')
                    value = ParseBinary(text.Substring(2));
                else
                    value = IntLiteral(text);
                outList.Add(new Token(kind, text, line, value));
                i = m.Index + m.Length;
                matchedNumber = true;
                break;
            }
            if (matchedNumber)
                continue;

            string? sp = SpellingAt(src, i);
            if (sp != null)
            {
                outList.Add(new Token("punct", sp, line));
                i += sp.Length;
                continue;
            }
            Match mi = IdentRe.Match(src, i);
            if (mi.Success)
            {
                outList.Add(new Token("ident", mi.Value, line));
                i = mi.Index + mi.Length;
                continue;
            }
            bool matchedPunct = false;
            foreach (string p in Punct)
            {
                if (StartsWithAt(src, p, i))
                {
                    outList.Add(new Token("punct", p, line));
                    i += p.Length;
                    matchedPunct = true;
                    break;
                }
            }
            if (matchedPunct)
                continue;
            throw new FctParseError($"stray {Fct.Repr(ch.ToString())}", line);
        }
        outList.Add(new Token("end", "", line));
        return outList;
    }

    private static readonly (Regex Pat, string Kind)[] NumberPatterns =
    {
        (HexRe, "int"), (BinRe, "int"), (FloatRe, "float"), (IntRe, "int"),
    };

    private static bool StartsWithAt(string src, string what, int i) =>
        i + what.Length <= src.Length
        && string.CompareOrdinal(src, i, what, 0, what.Length) == 0;

    public static double FloatLiteral(string text)
    {
        int e = text.IndexOfAny(new[] { 'e', 'E' });
        string mant = e < 0 ? text : text.Substring(0, e);
        string exp = e < 0 ? "" : text.Substring(e);
        if (mant.StartsWith(".", StringComparison.Ordinal))
            mant = "0" + mant;
        if (mant.EndsWith(".", StringComparison.Ordinal))
            mant += "0";
        return double.Parse(mant + exp, NumberStyles.Float,
                            CultureInfo.InvariantCulture);
    }

    public static long IntLiteral(string text)
    {
        if (text.Length > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X'))
            return ParseHex(text.Substring(2));
        if (text.Length > 1 && text[0] == '0' && text.TrimStart('0').Length != 0)
            throw new FormatException(
                $"a decimal literal may not have a leading zero: '{text}'");
        return long.Parse(text, NumberStyles.None, CultureInfo.InvariantCulture);
    }

    public static long ParseHex(string digits) =>
        long.Parse(digits, NumberStyles.HexNumber, CultureInfo.InvariantCulture);

    public static long ParseBinary(string digits)
    {
        long value = 0;
        foreach (char c in digits)
            value = (value << 1) | (long)(c - '0');
        return value;
    }

    public static int FloatBits(double value)
    {
        float f = (float)value;
        if (float.IsInfinity(f) && !double.IsInfinity(value))
            throw new OverflowException(
                "float literal too large for a 32-bit float");
        return BitConverter.SingleToInt32Bits(f);
    }

    public static int Low32(long value) => unchecked((int)(uint)(value & 0xFFFFFFFFL));

    public static int HexToId(string digits) => unchecked((int)ParseHex(digits));

    public static readonly OrderedMap<string, string> SourceTypes = BuildSourceTypes();

    private static OrderedMap<string, string> BuildSourceTypes()
    {
        var d = new OrderedMap<string, string>();
        d["bool"] = "TYPE_BOOL"; d["int"] = "TYPE_INT"; d["float"] = "TYPE_FLOAT";
        d["vector"] = "TYPE_VECTOR"; d["string"] = "TYPE_STRING";
        d["function"] = "TYPE_FUNCTIONREF"; d["object"] = "TYPE_GAMEOBJECT";
        d["message"] = "TYPE_MESSAGE"; d["model"] = "TYPE_MODEL";
        d["network"] = "TYPE_NETWORK"; d["text"] = "TYPE_TEXT"; d["key"] = "TYPE_KEY";
        d["color"] = "TYPE_COLOR"; d["byref"] = "TYPE_BYREF";
        d["byrefarr"] = "TYPE_BYREFARR";
        d["messageid"] = "TYPE_MESSAGEID"; d["trigger"] = "TYPE_TRIGGER";
        return d;
    }

    public static int TypeId(string name)
    {
        string key = SourceTypes.TryGetValue(name, out string? mapped)
            ? mapped! : $"TYPE_{name.ToUpperInvariant()}";
        if (Tables.T.TryGetValue(key, out int id))
            return id;

        Match m = UnnamedTypeCaptureRe.Match(name);
        if (m.Success)
            return int.Parse(m.Groups[1].Value, CultureInfo.InvariantCulture);
        throw new FctParseError($"unknown type {Repr(name)}");
    }

    public static string TypeName(int typeId)
    {
        foreach (KeyValuePair<string, int> kv in TypeNamesInOrder)
            if (kv.Value == typeId)
                return kv.Key.StartsWith("TYPE_", StringComparison.Ordinal)
                    ? kv.Key.Substring(5).ToLowerInvariant()
                    : kv.Key.ToLowerInvariant();
        return "int";
    }

    private static readonly List<KeyValuePair<string, int>> TypeNamesInOrder =
        Tables.T.ToList();

    private static readonly Dictionary<string, int> Sizes = new()
    {
        ["TYPE_VECTOR"] = 12,
        ["TYPE_TEXT"] = 8,
    };

    private const int DefaultSize = 4;

    public static int TypeSize(int typeId)
    {
        string? name = null;
        foreach (KeyValuePair<string, int> kv in TypeNamesInOrder)
        {
            if (kv.Value == typeId)
            {
                name = kv.Key;
                break;
            }
        }
        if (name == "TYPE_MESSAGE")

            return Tables.MessageSize;
        if (name != null && Sizes.TryGetValue(name, out int size))
            return size;
        return DefaultSize;
    }

    public static readonly HashSet<string> Arith =
        new HashSet<string> { "+", "-", "*", "/", "|", "&", "^", "<<", ">>" };

    public static readonly HashSet<string> Rel =
        new HashSet<string> { "==", "!=", "<", "<=", ">", ">=" };

    public static readonly Dictionary<string, string> ArithTyped = new()
    {
        ["v+"] = "+", ["v-"] = "-", ["v*"] = "*", ["v**"] = "*", ["v/"] = "/",
        ["t+"] = "+", ["i+"] = "+", ["i-"] = "-", ["i*"] = "*", ["i/"] = "/",
    };

    public static readonly Dictionary<string, string> RelTyped = new()
    {
        ["o=="] = "==", ["o!="] = "!=", ["v=="] = "==", ["v!="] = "!=",
        ["i=="] = "==", ["i!="] = "!=",
    };

    public static readonly HashSet<string> Bool =
        new HashSet<string> { "&&", "||", "&&sp" };

    public static readonly HashSet<string> Assign = new HashSet<string>
    {
        "=", "+=", "-=", "*=", "/=", "|=", "&=", "^=", "<<=", ">>=",
    };

    public const string NoType = "\0none";

    public static readonly OrderedMap<string, Dictionary<string, string>> TypedOps =
        BuildTypedOps();

    private static OrderedMap<string, Dictionary<string, string>> BuildTypedOps()
    {
        var d = new OrderedMap<string, Dictionary<string, string>>();

        d["*"] = new Dictionary<string, string>
        {
            ["vector"] = "KEYWORD_VECMUL", ["vector-right"] = "KEYWORD_VECMUL2",
            [NoType] = "KEYWORD_MUL",
        };
        d["+"] = new Dictionary<string, string>
        {
            ["vector"] = "KEYWORD_VECPLUS", ["text"] = "KEYWORD_TEXTPLUS",
            [NoType] = "KEYWORD_PLUS",
        };
        d["-"] = new Dictionary<string, string>
        {
            ["vector"] = "KEYWORD_VECMINUS", [NoType] = "KEYWORD_MINUS",
        };
        d["/"] = new Dictionary<string, string>
        {
            ["vector"] = "KEYWORD_VECDIV", [NoType] = "KEYWORD_DIV",
        };
        d["=="] = new Dictionary<string, string>
        {
            ["vector"] = "KEYWORD_VECEQUAL", ["object"] = "KEYWORD_OBJEQUAL",
            [NoType] = "KEYWORD_EQUAL",
        };
        d["!="] = new Dictionary<string, string>
        {
            ["vector"] = "KEYWORD_VECDIFFERENT",
            ["object"] = "KEYWORD_OBJDIFFERENT",
            [NoType] = "KEYWORD_DIFFERENT",
        };
        return d;
    }

    public static readonly Dictionary<string, string> Named = new()
    {
        ["nobody"] = "TYPE_GAMEOBJECT", ["nonet"] = "TYPE_NETWORK",
        ["nofunc"] = "TYPE_FUNCTIONREF",
    };

    public static readonly Dictionary<string, string> AffectPrefix = new()
    {
        ["vector"] = "VEC", ["message"] = "MSG", ["text"] = "TEXT",
        ["messageid"] = "MSGID", ["trigger"] = "TRIGGER",
    };

    public static readonly Dictionary<string, string> AffectStem = new()
    {
        ["+="] = "PLUSAFFECT", ["-="] = "MINUSAFFECT",
        ["*="] = "MULAFFECT", ["/="] = "DIVAFFECT",
        ["|="] = "ORAFFECT", ["&="] = "ANDAFFECT", ["^="] = "XORAFFECT",
        ["<<="] = "SLEFTAFFECT", [">>="] = "SRIGHTAFFECT",
    };

    public static readonly HashSet<string> TypeWords =
        new HashSet<string>(SourceTypes.KeyList());

    public static readonly HashSet<string> PlainWords = new HashSet<string>
    {
        "return", "stop", "returntrack", "break", "continue",
    };

    public static readonly HashSet<string> Modifiers = new HashSet<string>
    {
        "save", "saveal", "reinit", "private", "optim", "const",
    };

    public static readonly Dictionary<string, string> LoopWords = new()
    {
        ["while"] = "while", ["meta"] = "meta", ["during"] = "during",
    };

    public static readonly Regex UnnamedTypeRe = new Regex(@"\A(?:type\d+)\z");
    private static readonly Regex UnnamedTypeCaptureRe = new Regex(@"\A(?:type(\d+))\z");
    public static readonly Regex OffsetNameRe =
        new Regex(@"\A(?:(g|local)_(?:([a-z]+)_)?([0-9A-Fa-f]+))\z");
    public static readonly Regex LocalAtRe =
        new Regex(@"\A(?:local_(?:[a-z]+_)?([0-9A-Fa-f]+))\z");
    public static readonly Regex ReferenceRe =
        new Regex(@"\A(?:(?:<(?:unresolved:)?)?0[xX]([0-9A-Fa-f]{1,8})(?:>|_|$))");

    public static FunctionDef? FunctionBySrc(string name) =>
        FunctionIndex.TryGetValue(name, out FunctionDef? f) ? f : null;

    private static readonly Dictionary<string, FunctionDef> FunctionIndex =
        BuildFunctionIndex();

    private static Dictionary<string, FunctionDef> BuildFunctionIndex()
    {
        var d = new Dictionary<string, FunctionDef>();
        foreach (FunctionDef f in Tables.Functions)
            if (!d.ContainsKey(f.Src))
                d[f.Src] = f;
        return d;
    }

    public static FieldDef? FieldFor(string name)
    {
        FieldDef? best = null;
        foreach (FieldDef f in Tables.Fields)
            if (f.Src == name && (best == null || f.Id < best.Id))
                best = f;
        return best;
    }

    public static string? Plain(string? typeName)
    {
        if (string.IsNullOrEmpty(typeName))
            return null;
        switch (typeName)
        {
            case "TYPE_GAMEOBJECT": return "object";
            case "TYPE_VECTOR": return "vector";
            case "TYPE_TEXT": return "text";
            case "TYPE_FLOAT": return "float";
            case "TYPE_VOID": return null;

            case "TYPE_UNKNOWN": return null;
            default: return "int";
        }
    }

    public static string PlainKey(int typeId)
    {
        foreach (KeyValuePair<string, string> kv in SourceTypes)
            if (Tables.T.TryGetValue(kv.Value, out int v) && v == typeId)
                return kv.Key;
        return "key";
    }

    public static Expr AsArray(Expr @base, int count)
    {
        (int CType, int LParam, int WParam)? raw = @base.Raw;
        if (raw == null || !(1 <= count && count <= 3))
            return @base;
        (int ctype, int lParam, int wParam) = raw.Value;
        string? stem = null;
        if (ctype == Tables.C["CATEG_LOCALVAR"])
            stem = "CATEG_LOCALVARARRAY";
        else if (ctype == Tables.C["CATEG_GLOBALVAR"])
            stem = "CATEG_GLOBALVARARRAY";
        if (stem == null)
            return @base;
        @base.Raw = (Tables.C[stem + (count == 1 ? "" : count.ToString(CultureInfo.InvariantCulture))],
                     lParam, wParam);
        return @base;
    }

    private static readonly Regex KeyNoteRe =
        new Regex(@"(?:^|[;:])\s*([^;:=]+?)\s*=\s*0[xX]([0-9A-Fa-f]{1,8})\b");

    public static Dictionary<int, List<(string Name, int Key)>> KeyNotes(
        Dictionary<int, List<string>> comments)
    {
        var outMap = new Dictionary<int, List<(string Name, int Key)>>();
        foreach (KeyValuePair<int, List<string>> kv in comments)
        {
            foreach (string text in kv.Value)
            {
                foreach (string piece in text.Split(';'))
                {
                    foreach (Match m in KeyNoteRe.Matches(piece))
                    {
                        if (!outMap.TryGetValue(kv.Key,
                                out List<(string Name, int Key)>? rows))
                        {
                            rows = new List<(string Name, int Key)>();
                            outMap[kv.Key] = rows;
                        }
                        rows.Add((m.Groups[1].Value,
                                  unchecked((int)ParseHex(m.Groups[2].Value))));
                    }
                }
            }
        }
        return outMap;
    }

    private static readonly Dictionary<string, string> ParamType = new()
    {
        ["MODEL"] = "TYPE_MODEL", ["FUNCTION"] = "TYPE_FUNCTIONREF",
        ["OBJECT"] = "TYPE_GAMEOBJECT", ["&OBJECT"] = "TYPE_GAMEOBJECT",
        ["NETWORK"] = "TYPE_NETWORK", ["MESSAGEID"] = "TYPE_MESSAGEID",
        ["TRIGGER"] = "TYPE_TRIGGER",
    };

    private static readonly HashSet<int> ReferenceTypes = BuildReferenceTypes();

    private static HashSet<int> BuildReferenceTypes()
    {
        var set = new HashSet<int>();
        foreach (string n in new[]
                 {
                     "TYPE_KEY", "TYPE_MODEL", "TYPE_FUNCTIONREF",
                     "TYPE_GAMEOBJECT", "TYPE_NETWORK",
                 })
        {
            if (Tables.T.TryGetValue(n, out int id))
                set.Add(id);
        }
        return set;
    }

    public static void RetypeKeyArgs(FunctionDef entry, List<Expr> args)
    {
        int n = Math.Min(args.Count, entry.Params.Length);
        for (int i = 0; i < n; i++)
        {
            Expr arg = args[i];
            (int CType, int LParam, int WParam)? raw = arg.Raw;
            if (raw == null || raw.Value.CType != Tables.C["CATEG_TYPE"])
                continue;
            if (!ReferenceTypes.Contains(raw.Value.WParam))
                continue;
            if (ParamType.TryGetValue(entry.Params[i], out string? want)
                && Tables.T.ContainsKey(want))
            {
                arg.Raw = (raw.Value.CType, raw.Value.LParam, Tables.T[want]);
                arg.TypeName = PlainKey(Tables.T[want]);
            }
        }
    }

    public static Function ParseFunction(string src, string name = "",
                                         ParseHooks? hooks = null)
    {
        hooks ??= new ParseHooks();
        var scope = new Scope(hooks.GlobalsByName);
        var comments = new Dictionary<int, List<string>>();
        var p = new Parser(Lex(src, comments), scope, comments);
        p.ResolveName = hooks.ResolveName;
        p.NameCandidates = hooks.NameCandidates;
        p.UltraVarHook = hooks.UltraVar;
        p.KeyTypeHook = hooks.KeyType;
        p.TypeAtHook = hooks.TypeAt;
        p.DefaultObjectHook = hooks.DefaultObject;

        var decls = new List<Decl>();
        var body = new List<Stmt>();
        bool leading = true;
        while (p.Tok.Kind != "end")
        {
            List<Stmt> got = p.Statement();
            foreach (Stmt s in got)
            {
                if (leading && s is Decl d)
                {
                    decls.Add(d);
                }
                else
                {
                    leading = false;
                    body.Add(s);
                }
            }
        }

        var locals = new List<object>();
        foreach (Slot s in scope.Locals.ValueList())
            locals.Add(s);
        var fn = new Function(name: name, body: body, decls: decls,
                              locals: locals, stackSize: scope.NextOffset);
        fn.Strings = p.Strings.ToArray();
        return fn;
    }

    public static string Repr(string s)
    {
        bool hasSingle = s.IndexOf('\'') >= 0;
        bool hasDouble = s.IndexOf('"') >= 0;
        char quote = hasSingle && !hasDouble ? '"' : '\'';
        var sb = new StringBuilder();
        sb.Append(quote);
        foreach (char c in s)
        {
            if (c == '\\') sb.Append("\\\\");
            else if (c == quote) sb.Append('\\').Append(c);
            else if (c == '\n') sb.Append("\\n");
            else if (c == '\r') sb.Append("\\r");
            else if (c == '\t') sb.Append("\\t");
            else sb.Append(c);
        }
        sb.Append(quote);
        return sb.ToString();
    }
}
