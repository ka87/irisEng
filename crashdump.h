#ifndef CRASHDUMP_H
#define CRASHDUMP_H

/* Writes a crash dump and a backtrace beside debug.log when the game
   dies of something it cannot handle.

   Install this before anything else can fault, and only once. The
   paths it writes to are worked out here, at install time, because the
   handler itself runs with almost nothing available to it and must not
   go looking for a directory while the process is coming apart. */
void CRD_InitModule(void);

/* The directory the dumps go to, for whoever wants to tell the player
   where to look. Empty before CRD_InitModule, and never null. */
const char* CRD_pc_DumpDir(void);

#endif
