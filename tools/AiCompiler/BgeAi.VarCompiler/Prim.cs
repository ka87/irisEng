using System;
using System.Collections.Generic;
using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;

namespace BgeAi.VarCompiler;

internal static class Prim
{

    internal static bool IsSpace(char c) =>
        char.IsWhiteSpace(c) || (c >= '\u001C' && c <= '\u001F');

    internal static string Strip(string s)
    {
        int a = 0, b = s.Length;
        while (a < b && IsSpace(s[a])) a++;
        while (b > a && IsSpace(s[b - 1])) b--;
        return s.Substring(a, b - a);
    }

    internal static string Strip(string s, string chars)
    {
        int a = 0, b = s.Length;
        while (a < b && chars.IndexOf(s[a]) >= 0) a++;
        while (b > a && chars.IndexOf(s[b - 1]) >= 0) b--;
        return s.Substring(a, b - a);
    }

    internal static List<string> SplitWhitespace(string s)
    {
        var outList = new List<string>();
        int i = 0;
        while (i < s.Length)
        {
            while (i < s.Length && IsSpace(s[i])) i++;
            int start = i;
            while (i < s.Length && !IsSpace(s[i])) i++;
            if (i > start)
                outList.Add(s.Substring(start, i - start));
        }
        return outList;
    }

    private const string LineBreaks = "\n\r\u000B\u000C\u001C\u001D\u001E"
                                      + "\u0085\u2028\u2029";

    internal static List<string> SplitLines(string text)
    {
        var outList = new List<string>();
        int start = 0, i = 0, n = text.Length;
        while (i < n)
        {
            char ch = text[i];
            if (LineBreaks.IndexOf(ch) < 0)
            {
                i++;
                continue;
            }
            outList.Add(text.Substring(start, i - start));

            if (ch == '\r' && i + 1 < n && text[i + 1] == '\n')
                i++;
            i++;
            start = i;
        }
        if (start < n)
            outList.Add(text.Substring(start));
        return outList;
    }

    internal static Match? FullMatch(Regex rx, string s)
    {
        Match m = rx.Match(s);
        if (!m.Success || m.Index != 0 || m.Length != s.Length)
            return null;
        return m;
    }

    internal static Match? MatchAt(Regex rx, string s)
    {
        Match m = rx.Match(s);
        return m.Success ? m : null;
    }

    internal static Match? Search(Regex rx, string s)
    {
        Match m = rx.Match(s);
        return m.Success ? m : null;
    }

    internal static string GroupOrEmpty(Match m, int n) =>
        m.Groups[n].Success ? m.Groups[n].Value : "";

    internal static string GroupOrEmpty(Match m, string name) =>
        m.Groups[name].Success ? m.Groups[name].Value : "";

    internal static long ParseInt(string s, int radix)
    {
        int i = 0;
        bool neg = false;
        if (i < s.Length && (s[i] == '-' || s[i] == '+'))
        {
            neg = s[i] == '-';
            i++;
        }
        if (radix == 16 && i + 1 < s.Length && s[i] == '0'
            && (s[i + 1] == 'x' || s[i + 1] == 'X'))
            i += 2;
        else if (radix == 2 && i + 1 < s.Length && s[i] == '0'
                 && (s[i + 1] == 'b' || s[i + 1] == 'B'))
            i += 2;
        if (i >= s.Length)
            throw new FormatException($"not an integer literal: '{s}'");

        long acc = 0;
        for (; i < s.Length; i++)
        {
            int d = DigitValue(s[i]);
            if (d < 0 || d >= radix)
                throw new FormatException($"not an integer literal: '{s}'");
            try
            {
                acc = checked(acc * radix + d);
            }
            catch (OverflowException)
            {
                throw new OverflowException(
                    $"integer literal '{s}' does not fit in 64 bits");
            }
        }
        return neg ? Neg(acc) : acc;
    }

    private static int DigitValue(char c)
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    internal static long Neg(long v)
    {
        if (v == long.MinValue)
            throw new OverflowException("negation does not fit in 64 bits");
        return -v;
    }

    internal static long Add(long a, long b)
    {
        try { return checked(a + b); }
        catch (OverflowException)
        {
            throw new OverflowException(
                $"{a} + {b} does not fit in 64 bits");
        }
    }

    internal static long Sub(long a, long b)
    {
        try { return checked(a - b); }
        catch (OverflowException)
        {
            throw new OverflowException(
                $"{a} - {b} does not fit in 64 bits");
        }
    }

    internal static long Mul(long a, long b)
    {
        try { return checked(a * b); }
        catch (OverflowException)
        {
            throw new OverflowException(
                $"{a} * {b} does not fit in 64 bits");
        }
    }

    internal static bool Truth(object? v) => v switch
    {
        null => false,
        bool b => b,
        long n => n != 0,
        double d => d != 0.0,
        byte[] a => a.Length > 0,
        List<object?> l => l.Count > 0,
        _ => true,
    };

    internal static object Or0(object? v) => Truth(v) ? v! : 0L;

    internal static long ToLong(object? v)
    {
        switch (v)
        {
            case bool b:
                return b ? 1L : 0L;
            case long n:
                return n;
            case double d:
                if (double.IsNaN(d))
                    throw new InvalidOperationException(
                        "cannot convert float NaN to integer");
                if (double.IsInfinity(d))
                    throw new InvalidOperationException(
                        "cannot convert float infinity to integer");
                if (d >= 9.2233720368547758e18 || d <= -9.2233720368547758e18)
                    throw new OverflowException(
                        $"float {d} does not fit in 64 bits");
                return (long)Math.Truncate(d);
            default:
                throw new InvalidOperationException(
                    $"cannot read an integer from {TypeName(v)}");
        }
    }

    internal static double ToDouble(object? v) => v switch
    {
        bool b => b ? 1.0 : 0.0,
        long n => n,
        double d => d,
        _ => throw new InvalidOperationException(
            $"cannot read a float from {TypeName(v)}"),
    };

    private static string TypeName(object? v) => v switch
    {
        null => "None",
        bool => "bool",
        long => "int",
        double => "float",
        byte[] => "bytes",
        VecValue => "a vector",
        TextValue => "a text value",
        List<object?> => "list",
        _ => v!.GetType().Name,
    };

    internal static double ParseDouble(string s)
    {
        int dot = s.IndexOf('.');
        if (dot >= 0
            && (dot + 1 == s.Length || s[dot + 1] < '0' || s[dot + 1] > '9'))
            s = s.Substring(0, dot + 1) + "0" + s.Substring(dot + 1);
        return double.Parse(s, NumberStyles.Float, CultureInfo.InvariantCulture);
    }

    internal static void PackI32(List<byte> dst, long v)
    {
        if (v < int.MinValue || v > int.MaxValue)
            throw new OverflowException(
                $"{v} is out of range for a signed 32-bit field");
        WriteLow32(dst, unchecked((uint)v));
    }

    internal static void PackU32(List<byte> dst, long v)
    {
        if (v < 0 || v > 0xFFFFFFFFL)
            throw new OverflowException(
                $"{v} is out of range for an unsigned 32-bit field");
        WriteLow32(dst, unchecked((uint)v));
    }

    internal static void PackU16(List<byte> dst, long v)
    {
        if (v < 0 || v > 0xFFFFL)
            throw new OverflowException(
                $"{v} is out of range for an unsigned 16-bit field");
        dst.Add((byte)(v & 0xFF));
        dst.Add((byte)((v >> 8) & 0xFF));
    }

    internal static void PackF32(List<byte> dst, double x)
    {
        int bits = BitConverter.SingleToInt32Bits((float)x);
        WriteLow32(dst, unchecked((uint)bits));
    }

    private static void WriteLow32(List<byte> dst, uint u)
    {
        dst.Add((byte)(u & 0xFF));
        dst.Add((byte)((u >> 8) & 0xFF));
        dst.Add((byte)((u >> 16) & 0xFF));
        dst.Add((byte)((u >> 24) & 0xFF));
    }

    internal static int UnpackI32(byte[] data, long at)
    {
        if (at < 0)
            at += data.Length;
        if (at < 0 || at + 4 > data.Length)
            throw new ArgumentOutOfRangeException(
                nameof(at),
                $"reading a 32-bit word at {at} needs a buffer of at least {at + 4} bytes "
                + $"for unpacking 4 bytes at offset {at} "
                + $"(actual buffer size is {data.Length})");
        return unchecked(data[at] | (data[at + 1] << 8)
                         | (data[at + 2] << 16) | (data[at + 3] << 24));
    }

    internal static long FloorDiv(long a, long b)
    {
        long q = a / b;
        if ((a % b != 0) && ((a < 0) != (b < 0)))
            q -= 1;
        return q;
    }

    internal static string Repr(string s)
    {
        var sb = new StringBuilder(s.Length + 2);
        sb.Append('\'');
        foreach (char c in s)
        {
            switch (c)
            {
                case '\\': sb.Append("\\\\"); break;
                case '\'': sb.Append("\\'"); break;
                case '\n': sb.Append("\\n"); break;
                case '\r': sb.Append("\\r"); break;
                case '\t': sb.Append("\\t"); break;
                default: sb.Append(c); break;
            }
        }
        sb.Append('\'');
        return sb.ToString();
    }
}
