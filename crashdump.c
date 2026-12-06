/* The crash handler.
 *
 * When the game dies of something it cannot handle, this writes what a
 * debugger needs beside debug.log: a minidump on Windows, a backtrace
 * and a core on Linux.
 *
 * Everything that can be decided in advance is decided in
 * CRD_InitModule, while the process is healthy -- the directory, the
 * file names, the stamp in them. A handler runs on a process that has
 * already gone wrong, so it does as little as it can get away with:
 * no allocation, no formatting, no asking the system where anything
 * lives.
 */
#include "crashdump.h"

/* The engine's headers first. <string.h> pulls in <strings.h>, which
   on this include path is the engine's own, and that wants the common
   types to have been declared already. */
#include "datapath.h"
#include "dbg.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* Both halves write here. Filled by CRD_InitModule and read by a
   handler, so neither grows nor moves after that. */
static char CRD_gst_dir[512];
static char CRD_gst_dump[640];  /* the minidump, or the backtrace */
static char CRD_gst_note[640];  /* the one-line summary beside it */
/* Read and cleared inside a handler, so it is the one type the
   standard says a handler may touch. */
static volatile sig_atomic_t CRD_gb_ready;

const char* CRD_pc_DumpDir(void)
{
    return CRD_gst_dir;
}

/* The run's stamp, as the screenshots spell it: YYYYMMDD_HHMMSS.
 *
 * The run's and not the crash's. Working out the time of day needs
 * localtime(), which a handler may not call, and the two are the same
 * run either way -- the name only has to tell one run's dump from
 * another's, and to sort beside the debug.log it belongs to. */
static void CRD_l_Stamp(char* out, size_t n)
{
    time_t     secs = time(NULL);
    struct tm* local = localtime(&secs);

    if (!local || strftime(out, n, "%Y%m%d_%H%M%S", local) == 0)
        snprintf(out, n, "unknown");
}

/* ---------------------------------------------------------- Windows */

#ifdef _WIN32

#include <windows.h>
#include <dbghelp.h>

/* Written straight out with WriteFile rather than through stdio: the
   CRT may be the thing that died. */
static void CRD_l_Note(const char* line)
{
    HANDLE h = CreateFileA(CRD_gst_note, GENERIC_WRITE, FILE_SHARE_READ,
                           NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD  wrote;

    if (h == INVALID_HANDLE_VALUE)
        return;
    WriteFile(h, line, (DWORD)strlen(line), &wrote, NULL);
    CloseHandle(h);
}

static const char* CRD_l_pc_Reason(DWORD code)
{
    switch (code)
    {
    case EXCEPTION_ACCESS_VIOLATION:      return "access violation";
    case EXCEPTION_STACK_OVERFLOW:        return "stack overflow";
    case EXCEPTION_ILLEGAL_INSTRUCTION:   return "illegal instruction";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:    return "integer divide by zero";
    case EXCEPTION_FLT_DIVIDE_BY_ZERO:    return "float divide by zero";
    case EXCEPTION_PRIV_INSTRUCTION:      return "privileged instruction";
    case EXCEPTION_IN_PAGE_ERROR:         return "in-page error";
    case EXCEPTION_DATATYPE_MISALIGNMENT: return "misaligned access";
    default:                              return "unhandled exception";
    }
}

static LONG WINAPI CRD_l_Filter(EXCEPTION_POINTERS* info)
{
    HANDLE file;
    char   line[768];

    if (!CRD_gb_ready)
        return EXCEPTION_CONTINUE_SEARCH;
    /* Once. A fault inside the handler must not come back around and
       start overwriting the dump it was in the middle of. */
    CRD_gb_ready = 0;

    file = CreateFileA(CRD_gst_dump, GENERIC_WRITE, 0, NULL,
                       CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE)
    {
        MINIDUMP_EXCEPTION_INFORMATION mei;

        mei.ThreadId = GetCurrentThreadId();
        mei.ExceptionPointers = info;
        mei.ClientPointers = FALSE;

        /* The globals and the thread state, but not the whole address
           space: this has to be small enough that a player will
           actually send it. */
        MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), file,
                          (MINIDUMP_TYPE)(MiniDumpWithDataSegs
                                          | MiniDumpWithHandleData
                                          | MiniDumpWithThreadInfo
                                          | MiniDumpWithUnloadedModules),
                          info ? &mei : NULL, NULL, NULL);
        CloseHandle(file);
    }

    if (info && info->ExceptionRecord)
        snprintf(line, sizeof(line),
                 "%s (0x%08lX) at 0x%p\r\nminidump: %s\r\n",
                 CRD_l_pc_Reason(info->ExceptionRecord->ExceptionCode),
                 (unsigned long)info->ExceptionRecord->ExceptionCode,
                 info->ExceptionRecord->ExceptionAddress,
                 CRD_gst_dump);
    else
        snprintf(line, sizeof(line), "crashed\r\nminidump: %s\r\n",
                 CRD_gst_dump);
    CRD_l_Note(line);

    /* Let the system close the process. Returning
       EXECUTE_HANDLER would skip whatever else is installed. */
    return EXCEPTION_EXECUTE_HANDLER;
}

/* abort() and the CRT's own checks do not raise a structured
   exception, so the filter above never sees them. */
static void CRD_l_OnAbort(int sig)
{
    (void)sig;
    CRD_l_Filter(NULL);
    _exit(3);
}

static void CRD_l_Install(void)
{
    SetUnhandledExceptionFilter(CRD_l_Filter);
    signal(SIGABRT, CRD_l_OnAbort);
    /* Otherwise Windows puts up its own dialog and takes the process
       before the filter runs. */
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
}

#else

/* ------------------------------------------------------------ Linux */

#include <execinfo.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>

/* The handler may not call anything that allocates or takes a lock,
   which rules out snprintf and fopen. write() on a descriptor it
   opened itself is allowed, and so is backtrace_symbols_fd -- the fd
   form exists precisely because the string form allocates. */
static void CRD_l_Write(int fd, const char* s)
{
    size_t left = strlen(s);

    while (left > 0)
    {
        ssize_t n = write(fd, s, left);

        if (n <= 0)
            return;
        s += n;
        left -= (size_t)n;
    }
}

static const char* CRD_l_pc_Signal(int sig)
{
    switch (sig)
    {
    case SIGSEGV: return "SIGSEGV, a bad memory access\n";
    case SIGBUS:  return "SIGBUS, a misaligned or unmapped access\n";
    case SIGFPE:  return "SIGFPE, an arithmetic fault\n";
    case SIGILL:  return "SIGILL, an illegal instruction\n";
    case SIGABRT: return "SIGABRT, the program aborted itself\n";
    default:      return "a fatal signal\n";
    }
}

static void CRD_l_OnSignal(int sig, siginfo_t* info, void* context)
{
    void* frames[64];
    int   depth;
    int   fd;

    (void)info;
    (void)context;

    if (CRD_gb_ready)
    {
        CRD_gb_ready = 0;

        fd = open(CRD_gst_dump, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0)
        {
            CRD_l_Write(fd, "irisEng crashed with ");
            CRD_l_Write(fd, CRD_l_pc_Signal(sig));
            CRD_l_Write(fd,
                        "\nThe frames below are this thread's, innermost "
                        "first. Addresses resolve against irisEng.debug,\n"
                        "which ships beside the game.\n\n");
            depth = backtrace(frames, (int)(sizeof(frames) / sizeof(frames[0])));
            backtrace_symbols_fd(frames, depth, fd);
            CRD_l_Write(fd,
                        "\nA core file, if the system kept one, is wherever "
                        "/proc/sys/kernel/core_pattern says:\n"
                        "often a systemd journal, which `coredumpctl debug` "
                        "will open.\n");
            close(fd);
        }
    }

    /* Back to the default and round again, so the kernel does what it
       would have done: writes the core and sets the exit status the
       shell reports. Doing it here rather than _exit() is the only way
       the process still counts as having died of this signal. */
    signal(sig, SIG_DFL);
    raise(sig);
}

static void CRD_l_Install(void)
{
    /* A stack overflow faults with no stack left to handle it on, so
       the handler gets one of its own. A fixed size: SIGSTKSZ stopped
       being a constant expression in glibc 2.34, so it cannot size an
       array any more, and 64k is well over what it ever named. */
    static char      stack[65536];
    stack_t          alt;
    struct sigaction sa;
    struct rlimit    core;
    int              i;
    static const int fatal[] = { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT };

    alt.ss_sp = stack;
    alt.ss_size = sizeof(stack);
    alt.ss_flags = 0;
    sigaltstack(&alt, NULL);

    /* Ask for a core. The hard limit is the system's business and this
       cannot raise it, so a system that forbids cores still gets the
       backtrace above. */
    if (getrlimit(RLIMIT_CORE, &core) == 0)
    {
        core.rlim_cur = core.rlim_max;
        setrlimit(RLIMIT_CORE, &core);
    }

    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = CRD_l_OnSignal;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_RESETHAND;
    sigemptyset(&sa.sa_mask);
    for (i = 0; i < (int)(sizeof(fatal) / sizeof(fatal[0])); i++)
        sigaction(fatal[i], &sa, NULL);
}

#endif

/* ------------------------------------------------------------ common */

void CRD_InitModule(void)
{
    char stamp[32];
    char probe[512];

    if (CRD_gb_ready)
        return;

    /* Beside debug.log, which is what a player will be asked for in
       the same breath. DPT_b_UserPath makes the directory. */
    if (DPT_b_UserPath("debug.log", probe, sizeof(probe)))
    {
        char* cut;

        snprintf(CRD_gst_dir, sizeof(CRD_gst_dir), "%s", probe);
        cut = strrchr(CRD_gst_dir, '/');
#ifdef _WIN32
        {
            char* back = strrchr(CRD_gst_dir, '\\');

            if (back && (!cut || back > cut))
                cut = back;
        }
#endif
        if (cut)
            cut[1] = 0;
        else
            CRD_gst_dir[0] = 0;
    }
    else
    {
        /* The working directory, for the same reason debug.log falls
           back to it: a dump in the wrong place beats none. */
        CRD_gst_dir[0] = 0;
    }

    CRD_l_Stamp(stamp, sizeof(stamp));
#ifdef _WIN32
    snprintf(CRD_gst_dump, sizeof(CRD_gst_dump), "%scrash_%s.dmp",
             CRD_gst_dir, stamp);
#else
    snprintf(CRD_gst_dump, sizeof(CRD_gst_dump), "%scrash_%s.txt",
             CRD_gst_dir, stamp);
#endif
    snprintf(CRD_gst_note, sizeof(CRD_gst_note), "%scrash_%s.what",
             CRD_gst_dir, stamp);

    CRD_gb_ready = 1;
    CRD_l_Install();

    DBG_OutputDebugString("crash dumps go to %s\n",
                          CRD_gst_dir[0] ? CRD_gst_dir : "the working directory");
}
