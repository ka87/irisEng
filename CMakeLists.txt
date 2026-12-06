# irisEng, built with CMake.
#
# The engine was a 32-bit program and builds at both widths now. The
# 32-bit build is the one that has been run; the pointer-width section
# below is the ledger of what the 64-bit port has and has not
# established.
#
# What this links today is the Windows game. Off Windows it builds
# every engine source but the Direct3D renderer's six, which are left
# out at the foot of this file, and draws through OpenGL instead. The
# window, the input, the paths, the file reads and the clocks had all
# left Windows already; what remained was that gdi.c filled the
# renderer table with Direct3D entries itself, and that is in
# platform/d3drow.c now.
#
#   cmake -S . -B build -A Win32            Visual Studio, 32-bit
#   cmake -S . -B build -A x64              Visual Studio, 64-bit
#   cmake -S . -B build                     Linux, the machine's width
#   cmake --build build --config Release
#
cmake_minimum_required(VERSION 3.21)
project(irisEng C)

# ----------------------------------------------------------- debug info
#
# An empty CMAKE_BUILD_TYPE on a single-config generator means no -g and
# no optimisation flags at all, which is the worst of both: slow and
# impossible to debug. Default to Debug instead. Pass
# -DCMAKE_BUILD_TYPE=RelWithDebInfo (or Release) to override.
get_property(IRIS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(NOT IRIS_MULTI_CONFIG AND NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING
        "Debug, Release, RelWithDebInfo or MinSizeRel" FORCE)
    message(STATUS "irisEng: no build type given, defaulting to Debug")
endif()

# --------------------------------------------------------- pointer width
#
# Both widths configure and build. The engine was a 32-bit program and
# the 64-bit port is what the ledger below is about.
#
#   cmake -S . -B build -A Win32            Visual Studio, 32-bit
#   cmake -S . -B build -A x64              Visual Studio, 64-bit
#   cmake -S . -B build                     Linux, the machine's width
#   cmake -S . -B build --toolchain cmake/linux-i386.cmake
#                                           Linux, 32-bit
#
# Use that toolchain file for a 32-bit Linux build rather than passing
# -m32 by hand: -m32 moves the compiler and leaves CMake's library
# search and pkg-config on the 64-bit paths, which shows up as a
# library that cannot be found with the file in plain sight. The
# toolchain file sets all three together, and its header says what
# each one is for and which packages have to be the i386 ones.
#
# An earlier version of this file refused a 64-bit configure outright.
# It rested on two grounds, and the project's own checks now answer
# both of them:
#
#   - that addresses were still being kept in four-byte slots, each
#     one waiting to go onto the handle layer.
#     tests/run_ptrcast.sh is the ratchet on exactly that: it compiles
#     every one of the 181 built sources at -m64 with the
#     pointer-to-integer cast warnings as errors, and its list of
#     sources still to convert is empty. It ratchets both ways, so a
#     new cast is a build failure rather than a line in a report;
#   - that nothing had been linked into a running program at 64 bits.
#     The differential tests are 64-bit programs. They compile the
#     engine's own sources and run them against the frozen copies, so
#     the engine's code has been running at this width throughout.
#
# The rest of what the port established, which has not changed:
#
#   - all 181 engine sources compile at -m64, none failing, and the
#     181 objects relocatably link with nothing engine-internal
#     unresolved (tests/run_wholelink.sh);
#   - a world file does not depend on a struct's layout. It is read
#     field by field, through about 1,700 typed LOA_ReadLong,
#     LOA_ReadFloat, LOA_ReadChar and LOA_ReadShort calls, so only a
#     cursor's step could carry a width -- and no cursor steps over a
#     type that changes size. The one that does walks an in-memory
#     array of profiler rasters, through a fault the original had and
#     this keeps, which ends that loop after one pass either way;
#   - the only structs a file is read into whole are the .bf archive's
#     header, file table and FAT, and all three are plain integer
#     fields that measure the same at both widths.
#
# What is still not established:
#
#   - no 64-bit build has been played. Nothing here has drawn a frame
#     or loaded a save at this width. A 64-bit build is the untested
#     one, and the 32-bit build is still the one that has been run.
#
# An earlier figure in this comment -- 65 places advancing a load
# cursor by the sizeof of a struct -- was a grep rather than a
# finding, and reading the list took it apart: 45 are write-only
# memory tallies nothing ever reads, one is commented out, and of the
# 19 real cursors exactly one strides over a type that changes size.
# It is the raster walk named above.
if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(STATUS
        "irisEng: configuring 64-bit. The sources compile, link and run "
        "at this width in the differential tests, but no 64-bit build "
        "has been played -- this file's pointer-width section says what "
        "is and is not established.")
endif()

# IRIS_CONFIGURE_ONLY_64 was how a 64-bit configure got past that
# refusal. It is accepted and does nothing, so a script that still
# passes it keeps working. Naming it here is also what stops CMake
# reporting it as an unused variable.
if(DEFINED IRIS_CONFIGURE_ONLY_64)
    message(STATUS
        "irisEng: IRIS_CONFIGURE_ONLY_64 is no longer needed and is "
        "ignored; 64-bit configures on its own now.")
endif()

# ------------------------------------------------------- what to compile
#
# The file list comes out of irisEng.vcxproj rather than being written
# again here. That is deliberate: the project file is already the one
# the tests check themselves against -- tests/run.sh fails if a source
# the tests build is missing from it -- so making it the source of
# truth for this build too means the two cannot drift apart. A source
# added to the project is in this build the moment it is added.

file(READ "${CMAKE_CURRENT_SOURCE_DIR}/irisEng.vcxproj" IRIS_VCXPROJ)
string(REGEX MATCHALL "ClCompile Include=\"[^\"]+\\.c\"" IRIS_ENTRIES "${IRIS_VCXPROJ}")

set(IRIS_ENGINE_SOURCES "")
set(IRIS_FREETYPE_SOURCES "")
set(IRIS_VENDOR_SOURCES "")
foreach(entry IN LISTS IRIS_ENTRIES)
    string(REGEX REPLACE "ClCompile Include=\"([^\"]+)\"" "\\1" one "${entry}")
    string(REPLACE "\\" "/" one "${one}")
    if(one MATCHES "^thirdparty/freetype/")
        list(APPEND IRIS_FREETYPE_SOURCES "${one}")
    elseif(one MATCHES "^thirdparty/")
        list(APPEND IRIS_VENDOR_SOURCES "${one}")
    else()
        list(APPEND IRIS_ENGINE_SOURCES "${one}")
    endif()
endforeach()

# The Direct3D renderer, which only a machine with Direct3D can build.
# Everything else in the engine is portable now, including gdi.c, which
# holds the table these fill a row of: the row itself is in
# platform/d3drow.c and goes with them. What is left draws through the
# OpenGL renderer.
if(NOT WIN32)
    set(IRIS_D3D_SOURCES
        "platform/d3drender.c"
        "platform/d3daftereffects.c"
        "platform/d3dsun.c"
        "platform/d3dtex.c"
        "platform/d3dvideo.c"
        "platform/d3drow.c")
    foreach(one IN LISTS IRIS_D3D_SOURCES)
        list(FIND IRIS_ENGINE_SOURCES "${one}" IRIS_FOUND_AT)
        if(IRIS_FOUND_AT EQUAL -1)
            message(FATAL_ERROR
                "${one} is not in irisEng.vcxproj, so this build cannot "
                "be leaving it out -- the list above has gone stale")
        endif()
        list(REMOVE_ITEM IRIS_ENGINE_SOURCES "${one}")
    endforeach()
endif()

list(LENGTH IRIS_ENGINE_SOURCES IRIS_ENGINE_COUNT)
if(IRIS_ENGINE_COUNT LESS 100)
    message(FATAL_ERROR
        "only ${IRIS_ENGINE_COUNT} engine sources were read out of "
        "irisEng.vcxproj, which cannot be right -- the project file has "
        "moved on and the regular expression above has not")
endif()
message(STATUS "irisEng: ${IRIS_ENGINE_COUNT} engine sources from irisEng.vcxproj")

foreach(one IN LISTS IRIS_ENGINE_SOURCES IRIS_FREETYPE_SOURCES IRIS_VENDOR_SOURCES)
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${one}")
        message(FATAL_ERROR "irisEng.vcxproj names ${one}, which is not there")
    endif()
endforeach()

# ------------------------------------------------------------------ SDL3
#
# Vendored and built from source, so the game and the engine agree on
# which SDL they are talking about. Static, because the game ships as
# one executable.

# What SDL needs from the window system, named before SDL asks.
#
# SDL stops the configure when a window-system development package is
# missing, which is the right way round -- an earlier SDL quietly
# turned the feature off instead, and the game then played as though
# the hardware were at fault. Two that were lost that way:
#
#   - XInput2, without which relative mouse mode is refused on X11 and
#     an XWayland session, so the camera stops turning once the cursor
#     is against the edge of the screen;
#   - libdecor, without which a Wayland window has no decorations at
#     all, since there a client draws its own -- no title bar and no
#     close button, while the same build under X11 looks normal.
#
# This says which package each one is, because SDL's own message gives
# a wiki link rather than a name, and it runs first so that the names
# are on screen above whatever SDL then stops for. It only warns: it
# is SDL's refusal that decides, and a build that deliberately turns
# one off with -DSDL_X11_XCURSOR=OFF and the like should not be nagged
# about it twice.
if(NOT WIN32 AND NOT APPLE)
    find_package(PkgConfig QUIET)
    find_program(IRIS_WAYLAND_SCANNER wayland-scanner)
    include(CheckIncludeFile)

    # Header to look for, the option that turns it off, the package.
    # Separated by bars and not semicolons: a semicolon inside a list
    # element is what CMake splits a list on, so three fields in one
    # element arrive as three elements.
    set(IRIS_WS_WANTED
        "X11/extensions/XInput2.h|SDL_X11_XINPUT|libxi-dev"
        "X11/Xcursor/Xcursor.h|SDL_X11_XCURSOR|libxcursor-dev"
        "X11/extensions/Xfixes.h|SDL_X11_XFIXES|libxfixes-dev"
        "X11/extensions/Xrandr.h|SDL_X11_XRANDR|libxrandr-dev"
        "X11/extensions/scrnsaver.h|SDL_X11_XSCRNSAVER|libxss-dev"
        "X11/extensions/XTest.h|SDL_X11_XTEST|libxtst-dev")
    set(IRIS_WS_MISSING "")
    foreach(one IN LISTS IRIS_WS_WANTED)
        string(REPLACE "|" ";" parts "${one}")
        list(GET parts 0 header)
        list(GET parts 1 switch)
        list(GET parts 2 package)
        string(MAKE_C_IDENTIFIER "IRIS_HAVE_${header}" cached)
        check_include_file("${header}" ${cached})
        if(NOT ${cached} AND NOT DEFINED ${switch})
            list(APPEND IRIS_WS_MISSING "${package} (${header})")
        endif()
    endforeach()

    if(PkgConfig_FOUND)
        pkg_check_modules(IRIS_WAYLAND QUIET wayland-client)
        pkg_check_modules(IRIS_LIBDECOR QUIET libdecor-0)
    endif()
    if(NOT DEFINED SDL_WAYLAND)
        if(NOT IRIS_WAYLAND_FOUND OR NOT IRIS_WAYLAND_SCANNER)
            list(APPEND IRIS_WS_MISSING
                 "libwayland-dev and wayland-protocols (the Wayland backend)")
        elseif(NOT IRIS_LIBDECOR_FOUND)
            list(APPEND IRIS_WS_MISSING
                 "libdecor-0-dev (window decorations on Wayland)")
        endif()
    endif()

    if(IRIS_WS_MISSING)
        string(REPLACE ";" "\n  " IRIS_WS_LIST "${IRIS_WS_MISSING}")
        message(WARNING
            "Development files SDL wants are not installed:\n"
            "  ${IRIS_WS_LIST}\n"
            "SDL stops the configure for most of these rather than "
            "building without them. Relative mouse mode needs XInput2, "
            "and window decorations on Wayland need libdecor; without "
            "either, the game runs and the mouse or the window is wrong "
            "with nothing to say why.")
    endif()
endif()

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON  CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
add_subdirectory(thirdparty/SDL3 EXCLUDE_FROM_ALL)

# -------------------------------------------------------------- FreeType
#
# The thirteen amalgamations the project compiles, each of which pulls
# in its own siblings. They need two defines of their own and none of
# the engine's headers, which is why they are a target rather than part
# of the engine's.

# These libraries exist outside this program as well, and the game
# loads code that uses them: a Wayland desktop's window decorations are
# drawn by a libdecor plugin the system loads into this process, and
# that plugin's GTK pulls in a libpng and a freetype of its own. Two
# copies of libpng in one process is not a cosmetic problem -- a call
# from one can land in the other's code, with the other's idea of a
# struct and the other's allocator.
#
# libdecor checks for exactly that and refuses a plugin whose symbols
# are already taken, which arrives as
#
#   Plugin "GTK3 plugin" uses conflicting symbol "png_free"
#   No plugins found, falling back on no decorations
#
# so the first thing it costs is the title bar. Keeping these symbols
# out of the program's dynamic symbol table settles both: the copies
# cannot be confused for each other, and the plugin has nothing to
# conflict with. Hidden is about what leaves the executable, so the
# engine goes on calling them as before.
#
# Hidden visibility settles libpng, zlib and jpeg. It does not settle
# freetype, which marks its own exports
# __attribute__((visibility("default"))) and so cannot be hidden by a
# compiler switch -- for that the archive is excluded from the
# executable's exports at the link instead. Measured rather than
# assumed: with -rdynamic, a hidden symbol stays out of the dynamic
# table and an explicitly-default one does not, and --exclude-libs
# removes it.
#
# Only these two targets. The engine's own symbols are no risk, and
# SDL builds itself.
set(IRIS_HIDE_VENDOR_SYMBOLS OFF)
if(NOT WIN32 AND NOT MSVC)
    set(IRIS_HIDE_VENDOR_SYMBOLS ON)
endif()

add_library(irisEngFreeType STATIC ${IRIS_FREETYPE_SOURCES})
if(IRIS_HIDE_VENDOR_SYMBOLS)
    set_target_properties(irisEngFreeType PROPERTIES
        C_VISIBILITY_PRESET hidden)
endif()
target_compile_definitions(irisEngFreeType PRIVATE
    FT2_BUILD_LIBRARY
    "FT_CONFIG_MODULES_H=<ftmodule.h>")
target_include_directories(irisEngFreeType PRIVATE
    thirdparty/freetype/iriseng
    thirdparty/freetype/include)
if(MSVC)
    target_compile_options(irisEngFreeType PRIVATE /w)
else()
    target_compile_options(irisEngFreeType PRIVATE -w)
endif()

# --------------------------------------------- libpng, zlib and jpeg-6b
#
# Upstream source, built with warnings off for the same reason: it is
# not ours to tidy and its warnings would bury the engine's.

# One of these is not upstream: thirdparty/jpeg-6b/jmemjade.c is
# jpeg's memory manager written against this engine's allocator, and
# it reaches back up into common.h for it. It builds with the rest
# because that is where the project keeps it, and it is the only file
# here that the warnings-off below is hiding engine code from.
add_library(irisEngVendor STATIC ${IRIS_VENDOR_SOURCES})
if(IRIS_HIDE_VENDOR_SYMBOLS)
    set_target_properties(irisEngVendor PROPERTIES
        C_VISIBILITY_PRESET hidden)
endif()
target_include_directories(irisEngVendor PRIVATE
    thirdparty/zlib thirdparty/libpng thirdparty/jpeg-6b)
if(MSVC)
    target_compile_options(irisEngVendor PRIVATE /w)
else()
    target_compile_options(irisEngVendor PRIVATE -w)
endif()

# minilzo 2.01 copies matches four bytes at a time through a uint32
# pointer at any alignment. GCC may assume such a pointer is aligned,
# and at -O3 it vectorises that copy with an overlap check counted in
# whole words, which is wrong when the match is not a multiple of four
# bytes behind: the big file decompresses into garbage and the loader
# goes on to read game objects as AI functions. Debug builds and -O2
# do not vectorise it. This is minilzo's own switch for the case; it
# falls back to byte copies, and word copies only where both ends are
# aligned.
set_source_files_properties(thirdparty/minilzo/minilzo.c PROPERTIES
    COMPILE_DEFINITIONS LZO_CFG_NO_UNALIGNED)

# ---------------------------------------------------------------- ffmpeg
#
# Two sources, because there is only one of them to be had on each
# side. The Windows libraries are in the tree, prebuilt, with the
# headers they belong to; off Windows the distribution's ffmpeg is
# used, headers and all.
#
# The two are not the same version and the headers have to travel with
# the libraries, so the vendored include directory is Windows' alone.
# Mixing them -- this tree's headers against a distribution's
# libraries -- would compile and then misbehave at run time, which is
# the worst of the three outcomes.
#
# What that costs is that video.c has to build against whatever
# version is installed. Its calls are the AVChannelLayout generation
# of the API and nothing newer, so the floor below is where it sits;
# a version under it fails here rather than at the first unresolved
# symbol.

add_library(irisEngFFmpeg INTERFACE)

if(WIN32)
    # The vendored tree is split by pointer width: the libraries and the
    # headers they belong to differ between the two, and a header that
    # does not match its DLL goes wrong at run time rather than at the
    # link. Each directory's README says what goes in it.
    if(CMAKE_SIZEOF_VOID_P EQUAL 8)
        set(IRIS_FFMPEG_DIR thirdparty/ffmpeg/x64)
        set(IRIS_FFMPEG_WIN win64)
    else()
        set(IRIS_FFMPEG_DIR thirdparty/ffmpeg/x32)
        set(IRIS_FFMPEG_WIN win32)
    endif()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${IRIS_FFMPEG_DIR}/include/libavcodec/avcodec.h")
        message(FATAL_ERROR
            "${IRIS_FFMPEG_DIR} has no libav headers. Put a "
            "${IRIS_FFMPEG_WIN} LGPL shared build's include, lib and "
            "bin there, laid out as thirdparty/ffmpeg/x32 is; that "
            "directory's README.md says which build and what goes where.")
    endif()
    # The headers can be there without the import libraries, which is
    # what the x64 directory holds today: include and bin, no lib. Said
    # here it names the directory and what is missing; left to the link
    # it arrives as avcodec not being found, with nothing to say why.
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${IRIS_FFMPEG_DIR}/lib")
        message(FATAL_ERROR
            "${IRIS_FFMPEG_DIR} has the libav headers but no lib "
            "directory, so this would configure and then fail at the "
            "link. The import libraries belonging to those headers go "
            "there -- avcodec.lib and the other four for Visual Studio, "
            "libavcodec.dll.a and its four otherwise -- laid out as "
            "thirdparty/ffmpeg/x32/lib is. They come with the same "
            "${IRIS_FFMPEG_WIN} LGPL shared build as the headers and "
            "the DLLs already there; taking them from a build of "
            "another version is what the split by width is there to "
            "prevent.")
    endif()
    target_include_directories(irisEngFFmpeg INTERFACE ${IRIS_FFMPEG_DIR}/include)
    # These libraries are not built by this project and not built by
    # MSVC, and a good deal of them is hand-written assembly, so their
    # objects carry no safe exception handler table. On x86 the linker
    # marks the image as having one and then refuses any object that
    # cannot contribute to it:
    #
    #   swresample.lib(...) : error LNK2026: module unsafe for SAFESEH image
    #
    # The table is image-wide, so the only answer is to not ask for one.
    # It goes here, on the libraries that need it, rather than on the
    # engine, and only where it means anything: the option is x86's.
    #
    # It only ever showed up in Release because the project file's
    # Release|Win32 link turns on /OPT:REF and /OPT:ICF, which rule out
    # an incremental link -- and an incremental link, which is what
    # Debug gets, builds no table to fail in the first place. So this
    # goes on every configuration rather than one.
    if(MSVC AND CMAKE_SIZEOF_VOID_P EQUAL 4)
        target_link_options(irisEngFFmpeg INTERFACE /SAFESEH:NO)
    endif()
    foreach(lib avcodec avformat avutil swscale swresample)
        if(MSVC)
            target_link_libraries(irisEngFFmpeg INTERFACE
                "${CMAKE_CURRENT_SOURCE_DIR}/${IRIS_FFMPEG_DIR}/lib/${lib}.lib")
        else()
            target_link_libraries(irisEngFFmpeg INTERFACE
                "${CMAKE_CURRENT_SOURCE_DIR}/${IRIS_FFMPEG_DIR}/lib/lib${lib}.dll.a")
        endif()
    endforeach()
else()
    find_package(PkgConfig REQUIRED)
    # libavutil 57.28 is ffmpeg 5.1, which is where AVChannelLayout and
    # swr_alloc_set_opts2 arrive. video.c uses both.
    pkg_check_modules(IRIS_FFMPEG IMPORTED_TARGET
        libavcodec libavformat "libavutil>=57.28" libswscale libswresample)
    if(NOT IRIS_FFMPEG_FOUND)
        # The advice has to match the width being configured: telling a
        # 64-bit build to install the i386 packages sends it after the
        # wrong ones, and they would not be found either.
        if(CMAKE_SIZEOF_VOID_P EQUAL 4)
            set(IRIS_APT_ARCH ":i386")
            # One string, not several arguments: set() with more than one
            # makes a list, and a list interpolates with semicolons
            # through the middle of the sentence.
            string(CONCAT IRIS_APT_TAIL
                "\nBuild with --toolchain cmake/linux-i386.cmake, which "
                "points pkg-config at the i386 directory. Without it the "
                "64-bit ones are found here and the link fails later.")
        else()
            set(IRIS_APT_ARCH "")
            set(IRIS_APT_TAIL "")
        endif()
        message(FATAL_ERROR
            "ffmpeg's development files were not found for this "
            "architecture. The runtime packages are not enough -- the "
            ".pc files and the headers come with -dev:\n"
            "  sudo apt install "
            "libavcodec-dev${IRIS_APT_ARCH} "
            "libavformat-dev${IRIS_APT_ARCH} "
            "libavutil-dev${IRIS_APT_ARCH} "
            "libswscale-dev${IRIS_APT_ARCH} "
            "libswresample-dev${IRIS_APT_ARCH}\n"
            "${IRIS_APT_TAIL}"
            "\nffmpeg 5.1 or newer is needed, for AVChannelLayout.")
    endif()
    target_link_libraries(irisEngFFmpeg INTERFACE PkgConfig::IRIS_FFMPEG)
    message(STATUS "ffmpeg: the distribution's, libavutil ${IRIS_FFMPEG_libavutil_VERSION}")
endif()

# ------------------------------------------------------------ the engine

add_executable(irisEng WIN32 ${IRIS_ENGINE_SOURCES})

# And freetype's exports, which the compiler switch above cannot reach.
# Whether the executable exports anything at all depends on the link --
# CMake passes -rdynamic in some versions and not others -- so this is
# asked for rather than relied upon being unnecessary.
if(IRIS_HIDE_VENDOR_SYMBOLS)
    include(CheckLinkerFlag)
    check_linker_flag(C "-Wl,--exclude-libs,libirisEngFreeType.a"
                      IRIS_HAVE_EXCLUDE_LIBS)
    if(IRIS_HAVE_EXCLUDE_LIBS)
        target_link_options(irisEng PRIVATE
            "-Wl,--exclude-libs,libirisEngFreeType.a"
            "-Wl,--exclude-libs,libirisEngVendor.a")
    endif()
endif()

# The source directory is deliberately NOT here, and the project file
# does not have it either. The engine keeps a header called strings.h,
# which is a name POSIX owns: with the source directory on the include
# path, the C library's own string.h -- which includes <strings.h> --
# reaches the engine's instead, and the engine's reaches back into
# common.h while common.h is still being read. Every engine include is
# quoted and relative, so none of them needs this.
# ffmpeg is not here: its headers come with its libraries, through
# irisEngFFmpeg, because which ones they are depends on the platform.
target_include_directories(irisEng PRIVATE
    thirdparty/SDL3/include
    thirdparty/freetype/include
    thirdparty/zlib
    thirdparty/libpng
    thirdparty/jpeg-6b)

target_link_libraries(irisEng PRIVATE
    SDL3::SDL3-static
    irisEngFreeType
    irisEngVendor
    irisEngFFmpeg)

if(WIN32)
    # The two renderers and the sound: Direct3D 9, OpenGL and the
    # multimedia timer. SDL brings its own.
    target_link_libraries(irisEng PRIVATE winmm dxguid d3d9 opengl32)
    target_compile_definitions(irisEng PRIVATE
        _CRT_SECURE_NO_WARNINGS WIN32 _CONSOLE)
else()
    # The big file is bigger than two gigabytes, and this is a 32-bit
    # build: without this, off_t is 32 bits wide and the wide seek in
    # fileio.c would reach the first two gigabytes of the file and
    # fail past them. fileio.c refuses to compile without it rather
    # than let that happen.
    target_compile_definitions(irisEng PRIVATE _FILE_OFFSET_BITS=64)

    # OpenGL needs no library named here: every entry point this
    # renderer uses is resolved at run time through SDL, so there is
    # no -lGL and no -ldl to add.

    message(STATUS
        "This is not a Windows build: the Direct3D renderer is left "
        "out and the game draws through OpenGL. Every other engine "
        "source is built, and nothing in them refers to the renderer "
        "that was left out -- its row in the table is in "
        "platform/d3drow.c, which goes with it.")
endif()

if(MSVC)
    # /W3 is what the warning sweep in tests/ is written against.
    target_compile_options(irisEng PRIVATE /W3)
else()
    target_compile_options(irisEng PRIVATE -fms-extensions)
endif()

# Symbols and frame pointers in every configuration, so a crash in a
# Release build still produces a usable backtrace. -g does not change
# the generated code, only what is kept beside it.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(irisEng PRIVATE -g -fno-omit-frame-pointer)
    # backtrace_symbols_fd reads the *dynamic* symbol table, so without
    # this the crash handler prints `irisEng(+0x1765)` and nothing else.
    # The addresses still resolve against irisEng.debug either way; this
    # is what puts a function name next to them in the file itself.
    target_link_options(irisEng PRIVATE -rdynamic)
elseif(MSVC)
    target_compile_options(irisEng PRIVATE /Zi)
    target_link_options(irisEng PRIVATE /DEBUG)
    # MiniDumpWriteDump, for the handler in crashdump.c.
    target_link_libraries(irisEng PRIVATE dbghelp)
endif()

# No type-based alias analysis. The engine reads floats as ints and
# ints as floats through cast pointers -- *(float*)&bits, f2iMagic in
# math.h, the UV transforms in MAT_UVDecompress -- some four hundred
# times, which is what MSVC, the compiler it was written for, has
# always allowed. GCC and Clang at -O2 and above assume a float* never
# reads an int, drop the store as dead, and the read comes back with
# whatever was on the stack: garbage UVs on textures, garbage indices,
# a crash. Debug builds hid it, because -O0 does no alias analysis.
# Building with -Wuninitialized at -O3 lists the puns it would break.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(irisEng PRIVATE -fno-strict-aliasing)
endif()

# The memory debugging build. The engine carves everything out of one
# pool, where AddressSanitizer sees a single 40 MB block and nothing in
# it; with this on, memory.c hands every allocation to malloc instead
# (memdebug.inc), so an overrun or a use after free is reported where it
# happens. -fsanitize-recover lets a run report everything rather than
# stop at the first. Use its own build directory: the binary it writes
# is the same ./irisEng.
option(IRIS_MEM_DEBUG "Replace the pool allocator with one malloc a block" OFF)
# IRIS_MEM_SANITIZE adds AddressSanitizer on top, which is where the red
# zone, the quarantine and the three stacks come from. It is separate
# because the separation alone -- one malloc a block -- is most of the
# value and needs no sanitizer, and because MSVC's sanitizer will not
# stand beside the edit-and-continue and runtime checks a Debug
# configuration turns on, so asking for both at once stops the build
# that most needs the first.
option(IRIS_MEM_SANITIZE "Add AddressSanitizer to IRIS_MEM_DEBUG" ON)
if(IRIS_MEM_DEBUG)
    target_compile_definitions(irisEng PRIVATE IRIS_MEM_DEBUG)
    if(IRIS_MEM_SANITIZE AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(irisEng PRIVATE
            -fsanitize=address -fsanitize-recover=address)
        target_link_options(irisEng PRIVATE -fsanitize=address)
        message(STATUS "irisEng: memory debugging build (pool replaced, AddressSanitizer on)")
    elseif(IRIS_MEM_SANITIZE AND MSVC)
        target_compile_options(irisEng PRIVATE /fsanitize=address)
        message(STATUS "irisEng: memory debugging build (pool replaced, AddressSanitizer on)")
    else()
        message(STATUS "irisEng: memory debugging build (pool replaced, no sanitizer)")
    endif()
endif()

# The engine declares its globals in headers without extern. In C that
# is a tentative definition, so every file that includes one gets
# storage of its own and the linker is expected to merge them -- which
# is what it did until GCC 10 and Clang 11 made -fno-common the
# default. Today it is 545 symbols and 46,543 definitions of them;
# engine.h alone puts 157 copies of each of its globals into the
# build, one per file that includes it.
#
# -fcommon asks for the old behaviour so the engine links. It is a
# crutch: the fix is extern in the header and one definition in a
# file, which is what aemaster.h and platform.h already do for the
# ones that have been through here. The numbers above are what the
# work should be measured against.
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(irisEng PRIVATE -fcommon)
endif()

# Beside the sources by default, because that is where data/ is and the
# game looks for its shaders and fonts next to the executable. A build
# that is going somewhere else -- publish.sh, which assembles an
# install -- says so rather than having its binary land in the working
# tree and sit on whatever was there.
if(NOT IRIS_RUNTIME_OUTPUT_DIRECTORY)
    set(IRIS_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
endif()

set_target_properties(irisEng PROPERTIES
    C_STANDARD 11
    RUNTIME_OUTPUT_DIRECTORY "${IRIS_RUNTIME_OUTPUT_DIRECTORY}")

# A multi-config generator puts the configuration's own name under
# whatever it is given, which would bury the binary one level down from
# where the script is told to look. Pinned per configuration so it does
# not.
foreach(cfg ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER "${cfg}" cfgUpper)
    set_target_properties(irisEng PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${cfgUpper} "${IRIS_RUNTIME_OUTPUT_DIRECTORY}")
endforeach()
