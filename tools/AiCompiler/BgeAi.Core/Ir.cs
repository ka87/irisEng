using System;
using System.Collections.Generic;

namespace BgeAi.Core;

public static class Ir
{

    public const int P_OR = 1;
    public const int P_AND = 2;
    public const int P_BITOR = 3;
    public const int P_BITAND = 4;
    public const int P_CMP = 5;
    public const int P_SHIFT = 6;
    public const int P_ADD = 7;
    public const int P_MUL = 8;
    public const int P_UNARY = 9;
    public const int P_POSTFIX = 10;
    public const int P_ATOM = 11;
}

public abstract class Expr
{
    public int Prec = Ir.P_ATOM;

    public (int CType, int LParam, int WParam)? Raw;

    public string Name = "";

    public string? TypeName;

    public int? Key;

    public int? Offset;

    public bool IsGlobal;

    public int FoldedZeros;

    public List<Expr> FoldedIdx = new List<Expr>();

    public string? Spelling;
}

public sealed class RawExpr : Expr
{
    public string Text;

    public RawExpr(string text, int prec = Ir.P_ATOM,
                   (int CType, int LParam, int WParam)? raw = null)
    {
        Text = text;
        Prec = prec;
        Raw = raw;
    }
}

public sealed class Const : Expr
{

    public object? Value;

    public Const(object? value, string? typeName = "", int prec = Ir.P_ATOM,
                 int? key = null,
                 (int CType, int LParam, int WParam)? raw = null)
    {
        Value = value;
        TypeName = typeName;
        Prec = prec;
        Key = key;
        Raw = raw;
    }
}

public sealed class Var : Expr
{
    public Var(string name, int prec = Ir.P_ATOM, int? offset = null,
               bool isGlobal = false,
               (int CType, int LParam, int WParam)? raw = null,
               int foldedZeros = 0, List<Expr>? foldedIdx = null)
    {
        Name = name;
        Prec = prec;
        Offset = offset;
        IsGlobal = isGlobal;
        Raw = raw;
        FoldedZeros = foldedZeros;
        if (foldedIdx != null) FoldedIdx = foldedIdx;
    }
}

public sealed class Index : Expr
{
    public Expr Base;
    public List<Expr> Indices;

    public Index(Expr @base, List<Expr> indices, int prec = Ir.P_POSTFIX)
    {
        Base = @base;
        Indices = indices;
        Prec = prec;
    }
}

public sealed class Field : Expr
{
    public Expr Owner;

    public Field(Expr owner, string name, int prec = Ir.P_POSTFIX,
                 (int CType, int LParam, int WParam)? raw = null)
    {
        Owner = owner;
        Name = name;
        Prec = prec;
        Raw = raw;
    }
}

public sealed class UltraVar : Expr
{
    public Expr Receiver;

    public UltraVar(Expr receiver, string name, int prec = Ir.P_POSTFIX,
                    (int CType, int LParam, int WParam)? raw = null,
                    int foldedZeros = 0, List<Expr>? foldedIdx = null)
    {
        Receiver = receiver;
        Name = name;
        Prec = prec;
        Raw = raw;
        FoldedZeros = foldedZeros;
        if (foldedIdx != null) FoldedIdx = foldedIdx;
    }
}

public sealed class Unary : Expr
{

    public string Op;

    public Expr Operand;
    public int? Kid;

    public Unary(string op, Expr operand, int prec = Ir.P_UNARY, int? kid = null,
                 string? spelling = null)
    {
        Op = op;
        Operand = operand;
        Prec = prec;
        Kid = kid;
        Spelling = spelling;
    }
}

public sealed class Binary : Expr
{

    public string Op;

    public Expr Left;
    public Expr Right;
    public int? Kid;

    public bool Branch;

    public Binary(string op, Expr left, Expr right, int prec = Ir.P_CMP,
                  int? kid = null, bool branch = false, string? spelling = null)
    {
        Op = op;
        Left = left;
        Right = right;
        Prec = prec;
        Kid = kid;
        Branch = branch;
        Spelling = spelling;
    }
}

public sealed class Call : Expr
{
    public List<Expr> Args;

    public Expr? Receiver;

    public int? Fid;

    public Call(string name, List<Expr> args, Expr? receiver = null,
                int prec = Ir.P_POSTFIX, int? fid = null)
    {
        Name = name;
        Args = args;
        Receiver = receiver;
        Prec = prec;
        Fid = fid;
    }
}

public sealed class DuringFlag : Expr
{
    public Expr? Duration;

    public DuringFlag(Expr? duration = null, int prec = Ir.P_ATOM)
    {
        Duration = duration;
        Prec = prec;
    }
}

public abstract class Stmt
{
}

public sealed class SExpr : Stmt
{
    public Expr Expr;
    public string Comment;

    public SExpr(Expr expr, string comment = "")
    {
        Expr = expr;
        Comment = comment;
    }
}

public sealed class SAssign : Stmt
{
    public string Op;
    public Expr Target;

    public Expr? Value;

    public string Comment;

    public int? Kid;

    public SAssign(string op, Expr target, Expr? value = null,
                   string comment = "", int? kid = null)
    {
        Op = op;
        Target = target;
        Value = value;
        Comment = comment;
        Kid = kid;
    }
}

public sealed class SRaw : Stmt
{
    public string Text;

    public SRaw(string text) { Text = text; }
}

public sealed class SComment : Stmt
{
    public string Text;

    public SComment(string text) { Text = text; }
}

public sealed class SLabel : Stmt
{
    public string Name;

    public SLabel(string name) { Name = name; }
}

public sealed class SGoto : Stmt
{
    public string Label;

    public int? Kid;

    public SGoto(string label, int? kid = null)
    {
        Label = label;
        Kid = kid;
    }
}

public sealed class SKeyword : Stmt
{
    public string Word;

    public SKeyword(string word) { Word = word; }
}

public sealed class SIf : Stmt
{
    public Expr Cond;
    public List<Stmt> ThenBody;
    public List<Stmt> ElseBody;

    public int? Kid;

    public string Comment;

    public SIf(Expr cond, List<Stmt> thenBody, List<Stmt>? elseBody = null,
               int? kid = null, string comment = "")
    {
        Cond = cond;
        ThenBody = thenBody;
        ElseBody = elseBody ?? new List<Stmt>();
        Kid = kid;
        Comment = comment;
    }
}

public sealed class SWhile : Stmt
{
    public Expr Cond;
    public List<Stmt> Body;

    public string Keyword;

    public string Comment;

    public SWhile(Expr cond, List<Stmt> body, string keyword = "while",
                  string comment = "")
    {
        Cond = cond;
        Body = body;
        Keyword = keyword;
        Comment = comment;
    }
}

public sealed class SFor : Stmt
{
    public List<Stmt> Init;
    public Expr Cond;
    public List<Stmt> Step;
    public List<Stmt> Body;

    public SFor(List<Stmt> init, Expr cond, List<Stmt> step, List<Stmt> body)
    {
        Init = init;
        Cond = cond;
        Step = step;
        Body = body;
    }
}

public sealed class SCase : Stmt
{

    public object? Value;

    public SCase(object? value) { Value = value; }
}

public sealed class SSwitch : Stmt
{
    public Expr Value;
    public List<Stmt> Body;
    public string Comment;

    public SSwitch(Expr value, List<Stmt> body, string comment = "")
    {
        Value = value;
        Body = body;
        Comment = comment;
    }
}

public sealed class Decl : Stmt
{
    public string TypeName;
    public string Name;
    public List<int> Dims;

    public string? Init;

    public List<string> Modifiers;
    public string Comment;

    public (int Offset, int TypeId)? Slot;

    public Decl(string typeName, string name, List<int>? dims = null,
                string? init = "", List<string>? modifiers = null,
                string comment = "", (int Offset, int TypeId)? slot = null)
    {
        TypeName = typeName;
        Name = name;
        Dims = dims ?? new List<int>();
        Init = init;
        Modifiers = modifiers ?? new List<string>();
        Comment = comment;
        Slot = slot;
    }
}

public sealed class Function
{
    public string Name;
    public List<Stmt> Body;

    public List<object> Locals;

    public int StackSize;
    public List<string> Notes;
    public List<Decl> Decls;

    public byte[] Strings = Array.Empty<byte>();

    public Function(string name, List<Stmt> body, List<object>? locals = null,
                    int stackSize = 0, List<string>? notes = null,
                    List<Decl>? decls = null)
    {
        Name = name;
        Body = body;
        Locals = locals ?? new List<object>();
        StackSize = stackSize;
        Notes = notes ?? new List<string>();
        Decls = decls ?? new List<Decl>();
    }
}
