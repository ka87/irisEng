#include "common.h"
#include "memory.h"
#include "math.h"
#include "time.h"
#include "sound.h"
#include "engine.h"
#include "bigfiles.h"
#include "world.h"
#include "sideload.h"
#include "settings.h"
#include "font.h"
#include "loading.h"
#include "crashdump.h"
#include "dbg.h"
#include "platform.h"
#include "profiler.h"
#include "gdi.h"
#include "datapath.h"
#include "platform/syscompat.h"


/* The window, the display and the renderer's device.
 *
 * The window's own procedure used to do the second and third of these
 * on WM_CREATE, which meant the startup order was decided by when
 * Windows chose to send a message. The window is SDL's now and there
 * is no such message, so it is said here -- in the order it always
 * happened in, and in the place that already sequences the startup. */
static int MAI_l_b_DisplayOpen(void)
{
    void* window;
    int   width = 0;
    int   height = 0;
    int   windowed = 0;

    PLT_WindowSettings(&width, &height, &windowed);
    /* The settings' windowed value is the engine's flag and not a
       property of the window: it is what the renderer reads when it
       decides whether to take an exclusive display mode. The window
       creation used to set it here itself, and it only ever turns it
       on, which is what the command line does too. */
    if (windowed)
        ENG_WindowedMode = 1;
    if (!PLT_b_Open("IRISEngine", width, height))
        return 0;

    window = PLT_p_NativeWindow();
    MAI_gh_MainWindow = (HWND)window;
    MAI_gst_MainHandles.hwnd = (HWND)window;
    MAI_gst_MainHandles.hwndSetAfterCreateWindow = (HWND)window;

    fbss = GDI_fnpst_CreateDisplayData();
    MAI_gst_MainHandles.displayData = fbss;
    GDI_fnl_InitInterface(fbss);
    fbss->rendererState = fbss->CreateDevice();
    PRO_InitRasters(fbss->rasters, "Display Data");
    GDI_AttachDisplayAndReadaptDisplay(fbss, (HWND)window);
    return 1;
}

/* And what it did on the way out, which was WM_CLOSE and WM_DESTROY. */
static void MAI_l_DisplayClose(void)
{
    if (MAI_gst_MainHandles.displayData)
    {
        GDI_DetachDisplay(MAI_gst_MainHandles.displayData);
        MAI_gst_MainHandles.displayData->DestroyDevice(
            MAI_gst_MainHandles.displayData->rendererState);
        GDI_DestroyDisplayData(MAI_gst_MainHandles.displayData);
        MAI_gst_MainHandles.displayData = NULL;
    }
    PLT_Close();
}

/* Everything the game does, from the first line in the log to the
   last, with the one argument a program gets from the system that the
   engine cares about: its command line.

   Out of the entry point so that the entry point can be whatever the
   platform calls for. Windows hands a program its command line as one
   string and calls WinMain; everywhere else hands it argv and calls
   main. Both are thin wrappers below, and neither does anything this
   function could have done. */
static int MAI_l_i_Run(const char* commandLine)
{
	if (!PLT_b_OnlyInstance())
	{
		/* Not through the log: a second copy opens the log for
		   writing and would empty the running copy's. This goes
		   where a debugger sees it and nowhere else. */
		OutputDebugStringA("Another instance of the game is already running.");
		return 0;
	}
	/* First thing into the log, so a run can be told from the one
	   before it and the version is never a question. */
	DBG_LogBanner();

	/* And straight after it, so that everything below is covered.
	   This only needs the user directory, which the banner has just
	   used, so there is nothing to wait for. */
	CRD_InitModule();

	ENG_InitApplication();

	// engine.ini, if there is one, then the command line over
	// the top of it: ENG_ParseCommandLine only ever sets the
	// flags it finds and only writes the big file name when the
	// line actually carries one, so whatever is given there wins
	// and whatever is not falls back to the ini.
	SET_InitModule();
	if (SET_b_Binarized())
		LOA_gb_SpeedMode = 1;
	if (SET_pc_BigFile())
		strcpy(MAI_gst_BIGFileName, SET_pc_BigFile());

	/* Bounded, because what arrives here is the system's
	   string on one platform and a line this file built on
	   the other. */
	snprintf(cmdLine, sizeof(cmdLine), "%s", commandLine ? commandLine : "");
	ENG_ParseCommandLine(cmdLine);

	// The big file is part of the install, so a bare name is looked
	// for beside the executable rather than in whatever working
	// directory the game was started from. A name that already
	// carries a directory or a drive is taken as given: that is
	// somebody naming a file on the command line, and second-
	// guessing it would make an absolute path unusable.
	if (!strchr(MAI_gst_BIGFileName, '\\') && !strchr(MAI_gst_BIGFileName, '/')
	    && !strchr(MAI_gst_BIGFileName, ':'))
	{
		// Sized to the name it goes back into, so a path too
		// long is reported as a failure here rather than
		// overrunning on the way back.
		char bigPath[sizeof(MAI_gst_BIGFileName)];

		if (DPT_b_ExePath(MAI_gst_BIGFileName, bigPath, sizeof(bigPath)))
			strcpy(MAI_gst_BIGFileName, bigPath);
	}
	BIG_Open(MAI_gst_BIGFileName);
	SIDE_InitModule();
	FNT_InitModule();
	if (!MAI_l_b_DisplayOpen())
	{
		DBG_OutputDebugString("the window would not open; stopping\n");
		DBG_LogExit();
		return 0;
	}
	ENG_InitEngine();
	ENG_Loop();
	WOR_Universe_Close();
	// before the engine closes, while the renderer's device is
	// still there to hand the glyph atlases back to
	FNT_CloseModule();
	ENG_CloseEngine();
	MAI_l_DisplayClose();
	BIG_Close();
	SIDE_CloseModule();
	ENG_CloseApplication();

	/* And the last. A log without this line stopped somewhere
	   else. */
	DBG_LogExit();
	return 0;
}

#ifdef _WIN32

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd)
{
	(void)hPrevInstance;
	(void)nShowCmd;
	ENG_bgeModuleHandle = hInstance;
	return MAI_l_i_Run(lpCmdLine);
}

#else

int main(int argc, char** argv)
{
	/* argv back into the one string the engine's parser reads. The
	   program's own name is left out, because that is what Windows
	   hands a program as its command line and the parser is written
	   against that.

	   Joined with a single space and nothing else: the parser reads
	   the line the way a command line gives it, so an argument with
	   a space inside it was never recoverable on either platform. */
	char   line[1024];
	size_t len = 0;
	int    i;

	line[0] = 0;
	for (i = 1; i < argc; i++)
	{
		size_t want = strlen(argv[i]);

		/* The space, the argument and its terminator. An argument
		   that will not fit stops the line rather than being cut in
		   half, which would leave half a parameter for the parser to
		   make something of. */
		if (len + (len ? 1 : 0) + want + 1 > sizeof(line))
			break;
		if (len)
			line[len++] = ' ';
		memcpy(line + len, argv[i], want + 1);
		len += want;
	}
	return MAI_l_i_Run(line);
}

#endif

/*
int main()
{
	int holesNum;
	int sizeOfHoles;

	int i;

	MEM_InitModule();
	MATH_InitModule();
	TIM_InitModule();
	TIM_MeasureTicksPerSecond();

	printf("elapsedtimeTR=%f\n", TIM_f_Clock_TrueRead());
	printf("elapsedtime=%f\n", TIM_f_Clock_ElapsedTime());

	void* v = MEM_p_Alloc(100);
	void* v2 = MEM_p_Alloc(4096);
	void* v4 = MEM_p_Alloc(100);
	printf("v=%p\n", v);
	printf("v2=%p\n", v2);
	printf("v4=%p\n", v4);
	MEM_Free(v);
	MEM_Free(v2);
	MEM_GetHolesStat(&holesNum, &sizeOfHoles);
	printf("hn: %u, soh: %u\n", holesNum, sizeOfHoles);
	void* v3 = MEM_p_Alloc(100);
	printf("v3=%p\n", v3);
	MEM_GetHolesStat(&holesNum, &sizeOfHoles);
	printf("hn: %u, soh: %u\n", holesNum, sizeOfHoles);
	void* v5 = MEM_p_Alloc(100);
	void* v5a = MEM_p_Alloc(100);
	void* v6 = MEM_p_Alloc(4096);
	void* v7 = MEM_p_Alloc(4096);
	void* v8 = MEM_p_Alloc(100);
	printf("v5=%p\n", v5);
	printf("v5a=%p\n", v5a);
	printf("v6=%p\n", v6);
	printf("v7=%p\n", v7);
	printf("v8=%p\n", v8);
	MEM_GetHolesStat(&holesNum, &sizeOfHoles);
	printf("hn: %u, soh: %u\n", holesNum, sizeOfHoles);
	MEM_Free(v6);
	MEM_Free(v5);
	MEM_Free(v5a);
	MEM_Free(v7);
	MEM_Free(v8);
	MEM_GetHolesStat(&holesNum, &sizeOfHoles);
	printf("before defrag hn: %u, soh: %u\n", holesNum, sizeOfHoles);
	MEM_Defrag(0);
	MEM_GetHolesStat(&holesNum, &sizeOfHoles);
	printf("after defrag hn: %u, soh: %u\n", holesNum, sizeOfHoles);
	void* vend = MEM_p_AllocFromEnd(100);
	void* vend2 = MEM_p_AllocFromEnd(100);
	printf("vend=%p\n", vend);
	printf("vend2=%p\n", vend2);
	MEM_FreeFromEnd(vend2);
	void* vend3 = MEM_p_AllocFromEnd(100);
	printf("vend3=%p\n", vend3);
	void* valigned1 = MEM_p_AllocAligned(100, 16);
	MEM_FreeAlign(valigned1);
	void* valigned2 = MEM_p_AllocAligned(100, 16);
	//MEM_FreeAlign(valigned2);
	void* valigned3 = MEM_p_AllocAligned(100, 16);
	//MEM_FreeAlign(valigned3);
	printf("valigned1=%p\n", valigned1);
	printf("valigned2=%p\n", valigned2);
	printf("valigned3=%p\n", valigned3);

	printf("elapsedtimeTR=%f\n", TIM_f_Clock_TrueRead());
	Sleep(200);
	printf("elapsedtimeTR+200us=%f\n", TIM_f_Clock_TrueRead());

	printf("elapsedtime=%f\n", TIM_f_Clock_ElapsedTime());
	printf("JadeRand %d\n", JADErand());
	printf("JadeRand %d\n", JADErand());
	Sleep(200);
	printf("JadeRand %d\n", JADErand());

	char a[4] = { 0x11,0x22,0x33,0x44 };
	int b = *((int*)a);
	printf("b=%x\n", b);

	SND_l_InitVolumeTable();
	for (i = 0; i < 256; i++) {
		printf("%0.2f ", SND_af_VolTable[i]);
		if (i % 16 == 0 && i != 0) printf("\n");
	}
	printf("\n");
	for (i = 0; i < 256; i++) {
		printf("%d ", SND_al_AttTable[i]);
		if (i % 16 == 0 && i != 0) printf("\n");
	}
	printf("D3DOK_NOAUTOGEN 0x%x\n", D3DOK_NOAUTOGEN);
	printf("D3DERR_DEVICEREMOVED 0x%x\n", D3DERR_DEVICEREMOVED);
	printf("D3DERR_DEVICELOST 0x%x\n", D3DERR_DEVICELOST);
	printf("D3DERR_DEVICENOTRESET 0x%x\n", D3DERR_DEVICENOTRESET);	
	printf("stride 0x204: %d\n", D3D_CalculateStride(0x204));
	printf("QS %x\n", MY_QS_ALLINPUT_COMPATIBLE);

	uint32_t test = 5;
	uint8_t test2 = *(uint8_t *)&test;
	printf("test2 %d\n", test2);
	test = 0xaabbccdd;
	test2 = *(uint8_t*)&test;
	printf("test2 %x\n", test2);
	printf("log(2): %f\n", log(2));
	printf("log2(2): %f\n", log2(2));
	printf("log10(2): %f\n", log10(2));
	printf("\n");

}
*/
