using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using BgeAi.Core;
using BgeAi.Compiler;
using BgeAi.VarCompiler;

namespace BgeAi.Cli;

public static class Program
{
    private const string Usage =
        "irisEngAiCompiler -- the AI script and variable compilers\n"
        + "\n"
        + "  irisEngAiCompiler var  <in.var> <out.ova>\n"
        + "  irisEngAiCompiler func <in.fct> <out.ofc> [options]\n"
        + "  irisEngAiCompiler batch [options]\n"
        + "\n"
        + "options for func:\n"
        + "  --model <key>        the model whose variable table this\n"
        + "                       behaviour's own names resolve against\n"
        + "  --ref <key>=<model>  an object this behaviour reaches names\n"
        + "                       through, and the model it uses; repeatable\n"
        + "  --vars <dir>         the directory holding the .var sources\n"
        + "                       (IRISENG_AI_VARS)\n"
        + "  --keys <file>        a table whose first column lists the\n"
        + "                       behaviour keys (IRISENG_AI_KEYS)\n"
        + "\n"
        + "batch compiles many files in one process (the fast path):\n"
        + "  --vars <dir> --var-out <dir> --fct-dir <dir> --ofc-out <dir>\n"
        + "  --plan <behaviours.txt> --keys <file>\n"
        + "  --skip-vars --verify --log <file> --fail-log <file>\n"
        + "  --built-list <file> --progress <n>\n"
        + "\n"
        + "A key is eight hex digits, with or without a 0x prefix.\n";

    public static int Main(string[] args)
    {
        if (args.Length == 0 || args[0] == "-h" || args[0] == "--help")
        {
            Console.Write(Usage);
            return args.Length == 0 ? 2 : 0;
        }

        try
        {
            switch (args[0])
            {
                case "var":
                    return Var(args);
                case "func":
                    return Func(args);
                case "batch":
                    return Batch.Run(args);
                default:
                    Console.Error.WriteLine(
                        "irisEngAiCompiler: unknown command '{0}'", args[0]);
                    Console.Error.Write(Usage);
                    return 2;
            }
        }
        catch (VarParseError ex)
        {
            return Failed(ex.Message);
        }
        catch (FctParseError ex)
        {
            return Failed(ex.Message);
        }
        catch (CompileError ex)
        {
            return Failed(ex.Message);
        }
        catch (ParseError ex)
        {
            return Failed(ex.Message);
        }
        catch (IOException ex)
        {
            return Failed(ex.Message);
        }
        catch (UnauthorizedAccessException ex)
        {
            return Failed(ex.Message);
        }
        catch (InvalidOperationException ex)
        {
            return Failed(ex.Message);
        }
    }

    private static int Failed(string message)
    {
        Console.Error.WriteLine("irisEngAiCompiler: {0}", message);
        return 1;
    }

    private static int Var(string[] args)
    {
        if (args.Length != 3)
        {
            Console.Error.Write(Usage);
            return 2;
        }
        string src = args[1];
        string dst = args[2];
        VarFile vf = VarParse.Parse(Cp1252.ReadFileText(src),
                                    Path.GetFileNameWithoutExtension(src));
        byte[] blob = OvaFmt.Write(vf);
        WriteOut(dst, blob);
        Console.WriteLine("{0}: {1} variable(s), {2} bytes",
                          dst, vf.Variables.Count, blob.Length);
        return 0;
    }

    private static int Func(string[] args)
    {
        if (args.Length < 3)
        {
            Console.Error.Write(Usage);
            return 2;
        }
        string src = args[1];
        string dst = args[2];
        int? ownModel = null;
        var others = new Dictionary<int, int>();

        for (int i = 3; i < args.Length; i++)
        {
            string a = args[i];
            if (a == "--model" && i + 1 < args.Length)
            {
                ownModel = Key(args[++i]);
                continue;
            }
            if (a == "--vars" && i + 1 < args.Length)
            {
                Sources.VarDir = args[++i];
                continue;
            }
            if (a == "--keys" && i + 1 < args.Length)
            {
                Sources.KeyTablePath = args[++i];
                continue;
            }
            if (a == "--ref" && i + 1 < args.Length)
            {
                string pair = args[++i];
                int eq = pair.IndexOf('=');
                if (eq <= 0)
                {
                    Console.Error.WriteLine(
                        "irisEngAiCompiler: --ref wants <key>=<model>, not '{0}'",
                        pair);
                    return 2;
                }
                others[Key(pair.Substring(0, eq))] =
                    Key(pair.Substring(eq + 1));
                continue;
            }
            Console.Error.WriteLine(
                "irisEngAiCompiler: unknown option '{0}'", a);
            Console.Error.Write(Usage);
            return 2;
        }

        string? dir = Path.GetDirectoryName(Path.GetFullPath(dst));
        if (!string.IsNullOrEmpty(dir))
            Directory.CreateDirectory(dir);
        (int nodes, byte[] blob) = Sources.Build(src, dst, ownModel, others);
        Console.WriteLine("{0}: {1} node(s), {2} bytes", dst, nodes, blob.Length);
        return 0;
    }

    private static void WriteOut(string path, byte[] blob)
    {
        string? dir = Path.GetDirectoryName(Path.GetFullPath(path));
        if (!string.IsNullOrEmpty(dir))
            Directory.CreateDirectory(dir);
        File.WriteAllBytes(path, blob);
    }

    private static int Key(string text)
    {
        string s = text.Trim();
        if (s.Length > 1 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X'))
            s = s.Substring(2);
        if (!uint.TryParse(s, NumberStyles.HexNumber,
                           CultureInfo.InvariantCulture, out uint value))
            throw new InvalidOperationException(
                string.Format("'{0}' is not a hex key", text));
        return unchecked((int)value);
    }
}
