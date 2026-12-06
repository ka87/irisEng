using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Security.Cryptography;
using System.Text;
using BgeAi.Core;
using BgeAi.Compiler;
using BgeAi.VarCompiler;

namespace BgeAi.Cli;

/// <summary>
/// One process, many files. compile_ai_sources used to spawn the
/// published exe once per .var/.fct; this command keeps the CLR warm
/// and reuses the parsed model cache in Sources.
/// </summary>
internal static class Batch
{
    public static int Run(string[] args)
    {
        string? varDir = null;
        string? keyTable = null;
        string? varOut = null;
        string? fctDir = null;
        string? ofcOut = null;
        string? planPath = null;
        string? logPath = null;
        string? failPath = null;
        string? builtPath = null;
        bool skipVars = false;
        bool verify = false;
        int progressEvery = 100;

        for (int i = 1; i < args.Length; i++)
        {
            string a = args[i];
            if (a == "--skip-vars") { skipVars = true; continue; }
            if (a == "--verify") { verify = true; continue; }
            if (i + 1 >= args.Length)
            {
                Console.Error.WriteLine("irisEngAiCompiler: {0} needs a value", a);
                return 2;
            }
            switch (a)
            {
                case "--vars": varDir = args[++i]; break;
                case "--keys": keyTable = args[++i]; break;
                case "--var-out": varOut = args[++i]; break;
                case "--fct-dir": fctDir = args[++i]; break;
                case "--ofc-out": ofcOut = args[++i]; break;
                case "--plan": planPath = args[++i]; break;
                case "--log": logPath = args[++i]; break;
                case "--fail-log": failPath = args[++i]; break;
                case "--built-list": builtPath = args[++i]; break;
                case "--progress":
                    if (!int.TryParse(args[++i], NumberStyles.Integer,
                            CultureInfo.InvariantCulture, out progressEvery)
                        || progressEvery < 1)
                    {
                        Console.Error.WriteLine(
                            "irisEngAiCompiler: --progress wants a count >= 1");
                        return 2;
                    }
                    break;
                default:
                    Console.Error.WriteLine(
                        "irisEngAiCompiler: unknown batch option '{0}'", a);
                    return 2;
            }
        }

        if (!string.IsNullOrEmpty(varDir))
            Sources.VarDir = varDir;
        if (!string.IsNullOrEmpty(keyTable))
            Sources.KeyTablePath = keyTable;

        StreamWriter? log = OpenAppend(logPath);
        StreamWriter? fail = OpenAppend(failPath);
        try
        {
            int varsBuilt = 0, varsBad = 0, funcsOk = 0, funcsBad = 0, hashBad = 0;
            var built = new List<string>();

            if (!skipVars)
            {
                if (string.IsNullOrEmpty(varDir) || string.IsNullOrEmpty(varOut))
                {
                    Console.Error.WriteLine(
                        "irisEngAiCompiler: batch vars need --vars and --var-out (or --skip-vars)");
                    return 2;
                }
                Directory.CreateDirectory(varOut);
                string[] files = Directory.GetFiles(varDir, "*.var");
                Array.Sort(files, StringComparer.OrdinalIgnoreCase);
                Note(log, fail, Console.Out,
                    string.Format("compiling {0} variable tables", files.Length));
                for (int n = 0; n < files.Length; n++)
                {
                    string src = files[n];
                    string key = Strip0x(Path.GetFileNameWithoutExtension(src));
                    string dst = Path.Combine(varOut, key + ".ova");
                    if (CompileVar(src, dst, key, log, fail))
                        varsBuilt++;
                    else
                        varsBad++;
                    Progress("vars", n + 1, files.Length, varsBad, progressEvery, n + 1 == files.Length);
                }
            }
            else
            {
                Note(log, fail, Console.Out,
                    "only the named keys, so the variable tables are left alone");
            }

            if (string.IsNullOrEmpty(planPath))
            {
                Console.Error.WriteLine("irisEngAiCompiler: batch needs --plan");
                return 2;
            }
            if (string.IsNullOrEmpty(fctDir) || string.IsNullOrEmpty(ofcOut))
            {
                Console.Error.WriteLine(
                    "irisEngAiCompiler: batch funcs need --fct-dir and --ofc-out");
                return 2;
            }
            Directory.CreateDirectory(ofcOut);

            List<PlanRow> rows = ReadPlan(planPath);
            if (rows.Count == 0)
            {
                Console.Error.WriteLine("irisEngAiCompiler: no behaviours selected");
                return 1;
            }
            Note(log, fail, Console.Out,
                rows.Count == 1
                    ? "compiling 1 behaviour"
                    : string.Format("compiling {0} behaviours", rows.Count));

            for (int n = 0; n < rows.Count; n++)
            {
                PlanRow row = rows[n];
                string src = Path.Combine(fctDir, row.SourceFile);
                string dst = Path.Combine(ofcOut, row.Key + ".ofc");
                if (!CompileFunc(src, dst, row, log, fail, out int nodes, out byte[]? blob))
                {
                    funcsBad++;
                }
                else
                {
                    funcsOk++;
                    built.Add(row.Key);
                    if (verify && blob != null && !HashMatches(blob, row.Sha256))
                    {
                        hashBad++;
                        string msg = string.Format(
                            "HASH {0} want={1}", row.Key, row.Sha256);
                        Console.WriteLine("  " + msg);
                        Note(log, fail, null, "FAIL " + msg);
                    }
                }
                Progress("func", n + 1, rows.Count, funcsBad, progressEvery, n + 1 == rows.Count);
            }

            if (!string.IsNullOrEmpty(builtPath))
            {
                string? dir = Path.GetDirectoryName(Path.GetFullPath(builtPath));
                if (!string.IsNullOrEmpty(dir))
                    Directory.CreateDirectory(dir);
                File.WriteAllLines(builtPath, built, new UTF8Encoding(false));
            }

            Note(log, fail, Console.Out, string.Format(
                "batch summary: vars {0} built, {1} failed; behaviours {2} built, {3} failed; hash mismatches {4}",
                varsBuilt, varsBad, funcsOk, funcsBad, hashBad));

            return (varsBad == 0 && funcsBad == 0 && hashBad == 0) ? 0 : 1;
        }
        finally
        {
            log?.Dispose();
            fail?.Dispose();
        }
    }

    private readonly struct PlanRow
    {
        public readonly string Key;
        public readonly string SourceFile;
        public readonly string Sha256;
        public readonly int? Model;
        public readonly Dictionary<int, int> Refs;

        public PlanRow(string key, string sourceFile, string sha256,
            int? model, Dictionary<int, int> refs)
        {
            Key = key;
            SourceFile = sourceFile;
            Sha256 = sha256;
            Model = model;
            Refs = refs;
        }
    }

    private static List<PlanRow> ReadPlan(string path)
    {
        var rows = new List<PlanRow>();
        foreach (string raw in File.ReadAllLines(path))
        {
            string line = raw.TrimEnd('\r');
            if (line.Length == 0)
                continue;
            string[] parts = line.Split(';');
            if (parts.Length < 2)
                continue;
            string extra = parts.Length >= 4 ? parts[3] : "";
            ParseFuncOptions(extra, out int? model, out Dictionary<int, int> refs);
            rows.Add(new PlanRow(
                parts[0].Trim(),
                parts[1].Trim(),
                parts.Length >= 3 ? parts[2].Trim() : "",
                model,
                refs));
        }
        return rows;
    }

    private static void ParseFuncOptions(string extra, out int? model,
        out Dictionary<int, int> refs)
    {
        model = null;
        refs = new Dictionary<int, int>();
        string[] tok = extra.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries);
        for (int i = 0; i < tok.Length; i++)
        {
            if (tok[i] == "--model" && i + 1 < tok.Length)
            {
                model = Key(tok[++i]);
                continue;
            }
            if (tok[i] == "--ref" && i + 1 < tok.Length)
            {
                string pair = tok[++i];
                int eq = pair.IndexOf('=');
                if (eq <= 0)
                    continue;
                refs[Key(pair.Substring(0, eq))] = Key(pair.Substring(eq + 1));
            }
        }
    }

    private static bool CompileVar(string src, string dst, string key,
        StreamWriter? log, StreamWriter? fail)
    {
        try
        {
            VarFile vf = VarParse.Parse(Cp1252.ReadFileText(src),
                Path.GetFileNameWithoutExtension(src));
            byte[] blob = OvaFmt.Write(vf);
            Directory.CreateDirectory(Path.GetDirectoryName(Path.GetFullPath(dst))!);
            File.WriteAllBytes(dst, blob);
            Note(log, null, null, string.Format(
                "OK VAR {0} {1} variable(s), {2} bytes",
                key, vf.Variables.Count, blob.Length));
            return true;
        }
        catch (Exception ex) when (IsCompileFailure(ex))
        {
            ReportFail("VAR", key, ex.Message, log, fail);
            return false;
        }
    }

    private static bool CompileFunc(string src, string dst, PlanRow row,
        StreamWriter? log, StreamWriter? fail, out int nodes, out byte[]? blob)
    {
        nodes = 0;
        blob = null;
        try
        {
            (nodes, blob) = Sources.Build(src, dst, row.Model, row.Refs);
            Note(log, null, null, string.Format(
                "OK FUNC {0} {1} node(s), {2} bytes",
                row.Key, nodes, blob.Length));
            return true;
        }
        catch (Exception ex) when (IsCompileFailure(ex))
        {
            ReportFail("FUNC", row.Key, ex.Message, log, fail);
            return false;
        }
    }

    private static bool IsCompileFailure(Exception ex) =>
        ex is VarParseError or FctParseError or CompileError or ParseError
            or IOException or UnauthorizedAccessException
            or InvalidOperationException or DirectoryNotFoundException
            or FileNotFoundException;

    private static void ReportFail(string kind, string key, string message,
        StreamWriter? log, StreamWriter? fail)
    {
        string line = string.Format("FAIL {0} {1}: {2}", kind, key, message);
        Console.WriteLine("  FAILED " + key + "  (" + kind + ")");
        Console.Error.WriteLine("irisEngAiCompiler: " + line);
        Note(log, fail, null, line);
    }

    private static void Progress(string stage, int n, int total, int failed,
        int every, bool force = false)
    {
        if (total <= 0)
            return;
        if (!force && n != total && n % every != 0)
            return;
        int pct = n * 100 / total;
        Console.WriteLine("  {0}/{1}  ({2}%)  {3} failed  [{4}]",
            n, total, pct, failed, stage);
    }

    private static void Note(StreamWriter? log, StreamWriter? fail,
        TextWriter? also, string line)
    {
        string stamped = string.Format("[{0:yyyy-MM-dd HH:mm:ss}] {1}",
            DateTime.Now, line);
        also?.WriteLine(line);
        if (log != null)
        {
            log.WriteLine(stamped);
            log.Flush();
        }
        if (fail != null && line.StartsWith("FAIL", StringComparison.Ordinal))
        {
            fail.WriteLine(stamped);
            fail.Flush();
        }
    }

    private static StreamWriter? OpenAppend(string? path)
    {
        if (string.IsNullOrEmpty(path))
            return null;
        string? dir = Path.GetDirectoryName(Path.GetFullPath(path));
        if (!string.IsNullOrEmpty(dir))
            Directory.CreateDirectory(dir);
        var w = new StreamWriter(new FileStream(path, FileMode.Append,
            FileAccess.Write, FileShare.Read), new UTF8Encoding(false));
        w.AutoFlush = true;
        return w;
    }

    private static bool HashMatches(byte[] blob, string want)
    {
        if (string.IsNullOrEmpty(want))
            return true;
        string got = Convert.ToHexString(SHA256.HashData(blob))
            .ToLowerInvariant();
        return string.Equals(got, want.Trim(), StringComparison.OrdinalIgnoreCase);
    }

    private static string Strip0x(string name)
    {
        if (name.Length > 2 && name[0] == '0' && (name[1] == 'x' || name[1] == 'X'))
            return name.Substring(2);
        return name;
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
