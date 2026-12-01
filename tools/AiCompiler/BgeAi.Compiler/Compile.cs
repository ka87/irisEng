using System;
using System.Collections.Generic;
using System.Globalization;
using BgeAi.Core;

using IrIndex = BgeAi.Core.Index;

namespace BgeAi.Compiler;

public sealed class CompileError : Exception
{
    public CompileError(string message) : base(message) { }
}

public readonly struct NodeTriple
{
    public readonly int CType;
    public readonly int LParam;
    public readonly int WParam;

    public NodeTriple(int ctype, int lParam, int wParam)
    {
        CType = ctype;
        LParam = lParam;
        WParam = wParam;
    }
}

public sealed class Emitter
{
    public readonly List<NodeTriple> Nodes = new List<NodeTriple>();

    public readonly List<(int At, string Label)> Pending =
        new List<(int At, string Label)>();

    public readonly Dictionary<string, int> Labels = new Dictionary<string, int>();

    public int Emit(int ctype, int lParam = 0, int wParam = 0)
    {
        Nodes.Add(new NodeTriple(ctype, lParam, wParam));
        return Nodes.Count - 1;
    }

    public int Keyword(int kid, int lParam = 0) =>
        Emit(Tables.C["CATEG_KEYWORD"], lParam, kid);

    public int Jump(int kid, string label)
    {
        int at = Keyword(kid);
        Pending.Add((at, label));
        return at;
    }

    public void Mark(string label)
    {
        Labels[label] = Nodes.Count;
    }

    public List<NodeTriple> Finish()
    {
        foreach ((int at, string label) in Pending)
        {
            if (!Labels.TryGetValue(label, out int target))
                throw new CompileError($"jump to an unplaced label {label}");
            NodeTriple n = Nodes[at];

            Nodes[at] = new NodeTriple(n.CType, target - at, n.WParam);
        }
        return Nodes;
    }
}

public sealed class Compiler
{

    private readonly Dictionary<string, (int Offset, int TypeId)> _scriptLocals =
        new Dictionary<string, (int Offset, int TypeId)>();

    public readonly Emitter Out = new Emitter();
    private int _n;

    private readonly List<(string Continue, string Break)> _loops =
        new List<(string Continue, string Break)>();

    private readonly List<string> _switchExits = new List<string>();

    private readonly Dictionary<string, int> _byName = new Dictionary<string, int>();

    public Compiler(Script? script = null)
    {
        if (script != null)
        {
            foreach (LocalVar lv in script.Locals)
                _scriptLocals[lv.Name] = (lv.Offset, lv.TypeId);
        }
        foreach (FunctionDef entry in Tables.Functions)
            if (!_byName.ContainsKey(entry.Src))
                _byName[entry.Src] = entry.Id;
    }

    private string Label(string stem)
    {
        _n += 1;
        return stem + _n.ToString(CultureInfo.InvariantCulture);
    }

    private (int CType, int LParam, int WParam) Raw(Expr e)
    {
        if (e.Raw == null)
            throw new CompileError($"{e.GetType().Name} has no operand recorded");
        return e.Raw.Value;
    }

    private void FoldedZeros(Expr e)
    {
        for (int i = 0; i < e.FoldedZeros; i++)
            Out.Emit(Tables.C["CATEG_TYPE"], 0, Tables.T["TYPE_INT"]);
    }

    public void ExprOf(Expr e)
    {
        if (e is Const || e is Var || e is RawExpr)
        {
            FoldedZeros(e);
            (int c, int l, int w) = Raw(e);
            Out.Emit(c, l, w);
        }
        else if (e is Field fld)
        {
            ExprOf(fld.Owner);
            (int c, int l, int w) = Raw(fld);
            Out.Emit(c, l, w);
        }
        else if (e is UltraVar uv)
        {

            FoldedZeros(uv);
            ExprOf(uv.Receiver);
            Out.Keyword(Tables.K["KEYWORD_ULTRA"]);
            (int c, int l, int w) = Raw(uv);
            Out.Emit(c, l, w);
        }
        else if (e is IrIndex ix)
        {
            foreach (Expr i in ix.Indices)
                ExprOf(i);
            Expr @base = ix.Base;
            if (@base is UltraVar bu)
            {
                ExprOf(bu.Receiver);
                Out.Keyword(Tables.K["KEYWORD_ULTRA"]);
            }
            (int c, int l, int w) = Raw(@base);
            Out.Emit(c, l, w);
        }
        else if (e is Unary un)
        {
            ExprOf(un.Operand);
            Out.Keyword(un.Kid ?? Comp.OpId(un.Op, "unary"));
        }
        else if (e is Binary bin)
        {
            if (bin.Op == "&&" || bin.Op == "||")
            {

                string after = Label("sc");
                ExprOf(bin.Left);
                Out.Jump(
                    bin.Op == "&&"
                        ? Tables.K["KEYWORD_JUMPFALSE"]
                        : Tables.K["KEYWORD_JUMPTRUE"],
                    after);
                ExprOf(bin.Right);
                Out.Keyword(bin.Kid ?? Comp.OpId(bin.Op, "binary"));
                Out.Mark(after);
            }
            else
            {
                ExprOf(bin.Left);
                ExprOf(bin.Right);
                Out.Keyword(bin.Kid ?? Comp.OpId(bin.Op, "binary"));
            }
        }
        else if (e is Call call)
        {
            CallOf(call);
        }
        else
        {
            throw new CompileError($"cannot emit {e.GetType().Name}");
        }
    }

    private static readonly Dictionary<string, string> PseudoCalls = new()
    {
        ["push"] = "KEYWORD_PUSH",
        ["pop"] = "KEYWORD_POP",
        ["popsp"] = "KEYWORD_POPSP",
        ["popnow"] = "KEYWORD_POPNOW",
        ["during_init"] = "KEYWORD_DURINGINIT",
    };

    public void CallOf(Call e)
    {
        if (PseudoCalls.TryGetValue(e.Name, out string? word)
            && Tables.K.ContainsKey(word))
        {
            foreach (Expr a in e.Args)
                ExprOf(a);
            Out.Keyword(Tables.K[word]);
            return;
        }
        int? fid = e.Fid;
        if (fid == null && _byName.TryGetValue(e.Name, out int byName))
            fid = byName;
        if (fid == null && e.Name.StartsWith("fn_0x", StringComparison.Ordinal))
            fid = Fct.HexToId(e.Name.Substring(5));
        if (fid == null)
            throw new CompileError($"no id for {e.Name}");
        foreach (Expr a in e.Args)
            ExprOf(a);
        if (e.Receiver != null)
        {
            ExprOf(e.Receiver);
            Out.Keyword(Tables.K["KEYWORD_ULTRA"]);
        }
        Out.Emit(Tables.C["CATEG_FUNCTION"], 0, fid.Value);
    }

    public void Block(IEnumerable<Stmt> stmts)
    {
        foreach (Stmt s in stmts)
            StmtOf(s);
    }

    public void StmtOf(Stmt s)
    {
        if (s is SComment)
            return;
        if (s is Decl d)
        {
            DeclOf(d);
            return;
        }
        if (s is SExpr se)
        {
            ExprOf(se.Expr);
        }
        else if (s is SAssign sa)
        {
            ExprOf(sa.Target);
            if (sa.Value != null)
            {
                ExprOf(sa.Value);
                Out.Keyword(sa.Kid ?? Comp.OpId(sa.Op, "assign"));
            }
            else
            {
                Out.Keyword(sa.Kid ?? Comp.OpId(sa.Op, "incdec"));
            }
        }
        else if (s is SKeyword sk)
        {
            KeywordStmt(sk);
        }
        else if (s is SFor sf)
        {
            For(sf);
        }
        else if (s is SLabel sl)
        {
            Out.Mark(sl.Name);
        }
        else if (s is SGoto sg)
        {
            Out.Jump(sg.Kid ?? Tables.K["KEYWORD_JUMP"], sg.Label);
        }
        else if (s is SIf si)
        {
            If(si);
        }
        else if (s is SWhile sw)
        {
            While(sw);
        }
        else
        {
            throw new CompileError($"cannot emit statement {s.GetType().Name}");
        }
    }

    public void DeclOf(Decl s)
    {
        if (s.Dims.Count == 0)
            return;
        (int Offset, int TypeId)? where = s.Slot;
        if (where == null
            && _scriptLocals.TryGetValue(s.Name, out (int Offset, int TypeId) got))
            where = got;
        if (where == null)
            throw new CompileError($"no slot recorded for array {s.Name}");
        (int offset, int typeId) = where.Value;
        int intType = Tables.T["TYPE_INT"];
        foreach (int size in s.Dims)
            Out.Emit(Tables.C["CATEG_TYPE"], size, intType);
        Out.Emit(Tables.C["CATEG_TYPE"], s.Dims.Count, intType);
        Out.Emit(Tables.C["CATEG_INITLOCALVARARRAY"], offset, typeId);
    }

    public void KeywordStmt(SKeyword s)
    {
        if (s.Word == "break")
        {
            if (_switchExits.Count > 0)
            {
                Out.Jump(Tables.K["KEYWORD_JUMP"], _switchExits[_switchExits.Count - 1]);
                return;
            }
            if (_loops.Count > 0)
            {
                Out.Jump(Tables.K["KEYWORD_JUMPFF"], _loops[_loops.Count - 1].Break);
                return;
            }
            throw new CompileError("break outside a loop or switch");
        }
        if (s.Word == "continue")
        {
            if (_loops.Count == 0)
                throw new CompileError("continue outside a loop");
            Out.Jump(Tables.K["KEYWORD_JUMP"], _loops[_loops.Count - 1].Continue);
            return;
        }
        Out.Keyword(Comp.PlainKeyword(s.Word));
    }

    private static List<Expr> BranchChain(Expr cond)
    {
        if (!(cond is Binary b && b.Op == "&&" && b.Branch))
            return new List<Expr> { cond };
        List<Expr> left = BranchChain(b.Left);
        left.AddRange(BranchChain(b.Right));
        return left;
    }

    public void If(SIf s)
    {
        if (s.Kid != null
            && s.ElseBody.Count == 0
            && s.ThenBody.Count == 1
            && s.ThenBody[0] is SGoto thenGoto
            && s.Cond is Unary condUnary
            && condUnary.Op == "!")
        {

            ExprOf(condUnary.Operand);
            Out.Jump(s.Kid.Value, thenGoto.Label);
            return;
        }
        string end = Label("endif");
        List<Expr> parts = BranchChain(s.Cond);
        string target;
        if (s.ElseBody.Count > 0)
            target = Label("else");
        else
            target = end;
        foreach (Expr part in parts)
        {
            ExprOf(part);
            Out.Jump(Tables.K["KEYWORD_JUMPFALSESP"], target);
        }
        if (s.ElseBody.Count > 0)
        {
            Block(s.ThenBody);
            Out.Jump(Tables.K["KEYWORD_JUMP"], end);
            Out.Mark(target);
            Block(s.ElseBody);
        }
        else
        {
            Block(s.ThenBody);
        }
        Out.Mark(end);
    }

    public void During(SWhile s)
    {
        string top = Label("during");
        string end = Label("endduring");
        string test = Label("duringtest");
        ExprOf(s.Cond);
        Out.Keyword(Tables.K["KEYWORD_DURINGINIT"]);
        Out.Mark(top);
        Out.Keyword(Tables.K["KEYWORD_DURING"]);
        Out.Mark(test);
        Out.Jump(Tables.K["KEYWORD_JUMPFALSESP"], end);
        _loops.Add((top, test));
        Block(s.Body);
        _loops.RemoveAt(_loops.Count - 1);
        Out.Jump(Tables.K["KEYWORD_META"], top);
        Out.Mark(end);
    }

    public void While(SWhile s)
    {
        if (s.Keyword == "during")
        {
            During(s);
            return;
        }
        string top = Label("loop");
        string end = Label("endloop");
        string test = Label("test");
        Out.Mark(top);
        ExprOf(s.Cond);
        Out.Mark(test);
        Out.Jump(Tables.K["KEYWORD_JUMPFALSESP"], end);
        _loops.Add((top, test));
        Block(s.Body);
        _loops.RemoveAt(_loops.Count - 1);
        int back = (s.Keyword == "meta" || s.Keyword == "during")
            ? Tables.K["KEYWORD_META"] : Tables.K["KEYWORD_JUMP"];
        Out.Jump(back, top);
        Out.Mark(end);
    }

    public void For(SFor s)
    {
        string p1 = Label("for");
        string step = Label("step");
        string body = Label("body");
        string end = Label("endfor");
        Block(s.Init);
        string test = Label("fortest");
        Out.Mark(p1);
        ExprOf(s.Cond);
        Out.Mark(test);
        Out.Jump(Tables.K["KEYWORD_JUMPFALSESP"], end);
        Out.Jump(Tables.K["KEYWORD_JUMP"], body);
        Out.Mark(step);
        Block(s.Step);
        Out.Jump(Tables.K["KEYWORD_JUMP"], p1);
        Out.Mark(body);

        string tail = Label("fortail");
        _loops.Add((tail, test));
        Block(s.Body);
        _loops.RemoveAt(_loops.Count - 1);
        Out.Mark(tail);
        Out.Jump(Tables.K["KEYWORD_JUMP"], step);
        Out.Mark(end);
    }
}

public static class Comp
{

    public static int OpId(string op, string kind)
    {
        if (kind == "binary")
        {
            foreach (KeyValuePair<int, (string Op, int Prec)> kv in Tables.BinaryOpsOrdered)
                if (kv.Value.Op == op)
                    return kv.Key;
        }
        else
        {
            KeyValuePair<int, string>[] table = kind switch
            {
                "unary" => Tables.UnaryOpsOrdered,
                "assign" => Tables.AssignOpsOrdered,
                "incdec" => Tables.IncDecOpsOrdered,
                _ => throw new CompileError($"no {kind} keyword for {Fct.Repr(op)}"),
            };
            foreach (KeyValuePair<int, string> kv in table)
                if (kv.Value == op)
                    return kv.Key;
        }
        throw new CompileError($"no {kind} keyword for {Fct.Repr(op)}");
    }

    public static int PlainKeyword(string word)
    {
        foreach (KeyValuePair<int, string> kv in Tables.PlainKeywordsOrdered)
            if (kv.Value == word)
                return kv.Key;
        throw new CompileError($"no keyword for {Fct.Repr(word)}");
    }

    public static List<NodeTriple> CompileFunction(Function fn, Script? script = null)
    {
        var c = new Compiler(script);

        foreach (Decl decl in fn.Decls)
            c.DeclOf(decl);
        c.Block(fn.Body);
        return c.Out.Finish();
    }
}
