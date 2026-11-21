#pragma once
// core: everything that does not know about windows, GPUs, sound cards, networks or the ZX Spectrum.
// all other modules include this one; this one includes none of them.

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#  define WIN32_LEAN_AND_MEAN
#  endif
#  include <winsock2.h> // must precede windows.h
#  include <ws2tcpip.h>
#  include <windows.h>
#  include <shellapi.h>
#  include <commdlg.h>
#  include <objbase.h> // CoInitializeEx. left out by WIN32_LEAN_AND_MEAN
#endif
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// audio format shared by the emulator (which renders samples) and the backend (which plays them)
#define AUDIO_FREQUENCY     44100
#define AUDIO_CHANNELS          2 // 1=Mono, 2=stereo

#include "core/keys.h"
#define run run2       // names used by its inflate/png code
#define border border2
#include "core/canvas.h"
#undef border
#undef run
#include "core/3rd_wchar.h"
#define DEFLATE_C
#include "core/3rd_deflate.h"
#include "core/3rd_zlib.h" // for zlib streams, like CSW2
#include "core/3rd_gz.h" // gunzip
#define ZIP_C
#include "core/3rd_zip.h"
#include "core/3rd_rar.h"
#define DIR_C
#define DIR_EXCLUDED(folder) (!strcmp(folder, ".Spectral"))
#include "core/3rd_dir.h"
#define STB_IMAGE_IMPLEMENTATION
#include "core/3rd_stbimage.h"
#define STBIR__HEADER_FILENAME "3rd_stbimage_resize2.h"
#define STB_IMAGE_RESIZE_IMPLEMENTATION
#include "core/3rd_stbimage_resize2.h"
#define THREAD_IMPLEMENTATION
#include "core/3rd_thread.h"
#include "core/3rd_bin.h"
#pragma push_macro("printf")
#undef printf
#define STB_SPRINTF_IMPLEMENTATION
#include "core/3rd_stb_sprintf.h"
#pragma pop_macro("printf")
#include "core/3rd_arc4.h"
#include "core/3rd_ands.h"

#include "core/sys_xplat.h"
#include "core/sys_db.h"
#include "core/sys_file.h"
#include "core/sys_string.h"
#include "core/sys_sleep.h"
#include "core/sys_color.h"
#include "core/sys_ansi.h"
#include "core/sys_embed.h"
#define VALNEW(v) v
#define VALDEL(v) 0
#include "core/sys_map.h"
#include "core/sys_zip.h"
