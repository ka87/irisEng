using System;
using System.Collections.Generic;
using BgeAi.Core;

namespace BgeAi.VarCompiler;

public sealed class VecValue
{
    public double X;
    public double Y;
    public double Z;

    public VecValue(double x, double y, double z)
    {
        X = x;
        Y = y;
        Z = z;
    }
}

public sealed class TextValue
{
    public long Key;
    public long Index;

    public TextValue(long key, long index)
    {
        Key = key;
        Index = index;
    }
}

public sealed class Info2Row
{
    public long Offset;
    public long Cst;
    public long Help;
    public long F1;
    public long F2;
    public long P2;
    public string EnumText;
    public string HelpText;

    public Info2Row(long offset, long cst, long help, long f1, long f2,
                    long p2, string enumText, string helpText)
    {
        Offset = offset;
        Cst = cst;
        Help = help;
        F1 = f1;
        F2 = f2;
        P2 = p2;
        EnumText = enumText;
        HelpText = helpText;
    }
}

public sealed class GlobalVar
{
    public long Offset;

    public long Count;

    public int Dims;

    public long TypeId;
    public int Flags;
    public string Name = "";

    public object? Init;

    public List<long> DimSizes = new List<long>();
    public string EnumText = "";
    public string HelpText = "";

    public (long F1, long F2, long P2) RawInfo2 = (0, 0, 0);

    public (long Cst, long Help) RawPtrs = (0, 0);

    public byte[] RawName = Array.Empty<byte>();

    public GlobalVar(long offset, long count, int dims, long typeId, int flags)
    {
        Offset = offset;
        Count = count;
        Dims = dims;
        TypeId = typeId;
        Flags = flags;
    }

    public string TypeName =>
        TypeId >= int.MinValue && TypeId <= int.MaxValue
        && Tables.TypeSrcById.TryGetValue((int)TypeId, out string? t)
            ? t
            : $"type{TypeId}";

    public bool IsArray => Dims > 0;

    public List<long> Sizes
    {
        get
        {
            if (DimSizes.Count > 0)
            {
                bool allPositive = true;
                foreach (long n in DimSizes)
                    if (n <= 0)
                    {
                        allPositive = false;
                        break;
                    }
                if (allPositive)
                    return DimSizes;
            }
            if (Dims == 1)
                return new List<long> { Count };
            return DimSizes;
        }
    }
}

public sealed class VarFile
{
    public List<GlobalVar> Variables = new List<GlobalVar>();
    public List<long> InitFunctions = new List<long>();
    public List<long> InstanceFunctions = new List<long>();
    public string Name = "";

    public byte[] NameTail = Array.Empty<byte>();

    public List<Info2Row> Info2 = new List<Info2Row>();

    public byte[] Info2Strings = Array.Empty<byte>();

    public long Info2StringsLen = -1;

    public long InitLen = -1;

    public bool HasInstanceBlock;

    public long OverridesModel;

    public VarFile(string name = "")
    {
        Name = name;
    }
}

public static class VarFileFormat
{
    public const int VAR_ENTRY = 12;
    public const int NAME_ENTRY = 30;
    public const int INFO2_ENTRY = 20;

    public const int MAX_TRACKS = 5;

    public const int VF_PRIVATE = 0x0001;
    public const int VF_ENUM = 0x0002;
    public const int VF_SEP = 0x0004;
    public const int VF_HELP = 0x0008;
    public const int VF_SAVE = 0x0010;
    public const int VF_REINIT = 0x0020;
    public const int VF_SAVEAL = 0x0040;
    public const int VF_BYREF = 0x0080;
    public const int VF_POINTER = 0x0100;

    public const int TYPE_MESSAGE = 41;
    public const int TYPE_VECTOR = 37;

    private static readonly Dictionary<long, int> WideTypes = new()
    {
        [37] = 12,
        [44] = 8,
    };

    public static int ElemWidth(long typeId)
    {
        if (typeId == TYPE_MESSAGE)
            return Tables.MessageSize;
        return WideTypes.TryGetValue(typeId, out int w) ? w : 4;
    }
}
