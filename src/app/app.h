// app: glue between the emulator (zx), the host (backend, video) and the UI

#include "gallery/app_lib.h"
#include "app/shader.h"
#include "app/load.h"
#include "app/host.h"
#include "app/media.h"
#define NETPLAY_C
#include "net/netplay.h"
#include "app/netgame.h"
#include "net/avatar.h"
#include "net/lobby.h"
