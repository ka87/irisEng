using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace BgeAi.Core;

public sealed class Cp1252Exception : Exception
{
    public Cp1252Exception(string message) : base(message) { }
}

public static class Cp1252
{

    private const char Undefined = '￾';

    private const char DecodeReplacement = '�';

    private const byte EncodeReplacement = (byte)'?';

    private static readonly char[] HighRange =
    {
        '€',
        Undefined,
        '‚',
        'ƒ',
        '„',
        '…',
        '†',
        '‡',
        'ˆ',
        '‰',
        'Š',
        '‹',
        'Œ',
        Undefined,
        'Ž',
        Undefined,
        Undefined,
        '‘',
        '’',
        '“',
        '”',
        '•',
        '–',
        '—',
        '˜',
        '™',
        'š',
        '›',
        'œ',
        Undefined,
        'ž',
        'Ÿ',
    };

    private static readonly char[] ByteToChar = BuildByteToChar();
    private static readonly Dictionary<char, byte> CharToByte = BuildCharToByte();

    private static char[] BuildByteToChar()
    {
        var map = new char[256];

        for (int i = 0; i < 256; i++)
            map[i] = (char)i;
        for (int i = 0; i < HighRange.Length; i++)
            map[0x80 + i] = HighRange[i];
        return map;
    }

    private static Dictionary<char, byte> BuildCharToByte()
    {

        var map = new Dictionary<char, byte>(256);
        for (int i = 0; i < 256; i++)
        {
            char c = ByteToChar[i];
            if (c != Undefined)
                map[c] = (byte)i;
        }
        return map;
    }

    public static byte[] GetBytes(string text)
    {
        var outBytes = new byte[text.Length];
        for (int i = 0; i < text.Length; i++)
        {
            if (!CharToByte.TryGetValue(text[i], out byte b))
                throw new Cp1252Exception(
                    $"character '\\u{(int)text[i]:x4}' has no code-page mapping "
                    + $"in position {i}: character maps to <undefined>");
            outBytes[i] = b;
        }
        return outBytes;
    }

    public static byte[] GetBytesReplace(string text)
    {
        var outBytes = new byte[text.Length];
        for (int i = 0; i < text.Length; i++)
            outBytes[i] = CharToByte.TryGetValue(text[i], out byte b)
                ? b
                : EncodeReplacement;
        return outBytes;
    }

    public static byte[] GetBytesLatin1Fallback(string text)
    {
        bool mappable = true;
        for (int i = 0; i < text.Length && mappable; i++)
            mappable = CharToByte.ContainsKey(text[i]);
        if (mappable)
            return GetBytes(text);

        var outBytes = new byte[text.Length];
        for (int i = 0; i < text.Length; i++)
            outBytes[i] = text[i] <= 'ÿ'
                ? (byte)text[i]
                : EncodeReplacement;
        return outBytes;
    }

    public static string GetString(byte[] data) => GetString(data, 0, data.Length);

    public static string GetString(byte[] data, int offset, int count)
    {
        var sb = new StringBuilder(count);
        for (int i = 0; i < count; i++)
        {
            char c = ByteToChar[data[offset + i]];
            if (c == Undefined)
                throw new Cp1252Exception(
                    $"byte 0x{data[offset + i]:x2} is undefined in the code page "
                    + $"in position {i}: character maps to <undefined>");
            sb.Append(c);
        }
        return sb.ToString();
    }

    public static string GetStringReplace(byte[] data) =>
        GetStringReplace(data, 0, data.Length);

    public static string GetStringReplace(byte[] data, int offset, int count)
    {
        var sb = new StringBuilder(count);
        for (int i = 0; i < count; i++)
        {
            char c = ByteToChar[data[offset + i]];
            sb.Append(c == Undefined ? DecodeReplacement : c);
        }
        return sb.ToString();
    }

    public static string GetStringLatin1Fallback(byte[] data) =>
        GetStringLatin1Fallback(data, 0, data.Length);

    public static string GetStringLatin1Fallback(byte[] data, int offset, int count)
    {
        for (int i = 0; i < count; i++)
        {
            if (ByteToChar[data[offset + i]] != Undefined)
                continue;

            var sb = new StringBuilder(count);
            for (int j = 0; j < count; j++)
                sb.Append((char)data[offset + j]);
            return sb.ToString();
        }
        return GetString(data, offset, count);
    }

    public static string ReadFileText(string path) =>
        NormalizeNewlines(GetString(File.ReadAllBytes(path)));

    public static void WriteFileText(string path, string text) =>
        File.WriteAllBytes(path, GetBytes(text));

    public static string NormalizeNewlines(string text)
    {
        if (text.IndexOf('\r') < 0)
            return text;
        var sb = new StringBuilder(text.Length);
        for (int i = 0; i < text.Length; i++)
        {
            if (text[i] == '\r')
            {
                sb.Append('\n');
                if (i + 1 < text.Length && text[i + 1] == '\n')
                    i++;
            }
            else
            {
                sb.Append(text[i]);
            }
        }
        return sb.ToString();
    }
}
