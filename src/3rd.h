//-----------------------------------------------------------------------------
// 3rd party libs. see also core/core.h, zx/emu.h

#include "core/core.h"

#define SDL_MAIN_HANDLED // we provide our own main()/WinMain()
#ifdef __clang__ // folder may be named sdl3 on disk
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wnonportable-include-path"
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>
#ifdef __clang__
#pragma clang diagnostic pop
#endif

#if 0
#define LUA_IMPL                              // lua544
#define TK_END TK_END2
#define TK_RETURN TK_RETURN2
#define block block2
#include "core/3rd_lua.h"
#undef TK_END
#undef TK_RETURN
#endif

#include "video/3rd_jompeg.h"

// network. uudp.h and monocypher are unmodified copies from https://github.com/r-lyeh (udp2 project)
#pragma push_macro("printf")
#ifdef printf
#undef printf
#endif
#ifdef _WIN32
#pragma comment(lib, "ws2_32")
#pragma comment(lib, "bcrypt")
#pragma comment(lib, "iphlpapi")
#endif
#define UUDP_IMPLEMENTATION
#include "net/uudp.h"
#include "net/monocypher.c"
#define IRC_C
#include "net/irc.h"
#pragma pop_macro("printf")

#define DR_MP3_IMPLEMENTATION
#include "backend/3rd_drmp3.h"
