#!/bin/bash 2>nul || goto :windows
# run `sh MAKE.bat` to compile Spectral

# linux + osx -----------------------------------------------------------------
cd `dirname $0`

# update to latest ------------------------------------------------------------
#git reset --hard HEAD~1
#git pull

#echo $*

# static SDL3. gets built from sources once, into .sdl3/ folder. set SDL3 env var to use your own prefix instead.
SDL3_VERSION=3.4.18
SDL3_COMMIT=829a65d769d935c4852f8159e964312c0957260a
if [ "$1" = "server" ]; then # community server (chat, rankings). see src/net/server.c
    cc src/net/server.c -o ./spectral-server -O2; exit $?
fi

sdl3() {
    [ -n "$SDL3" ] && return
    SDL3="$PWD/.sdl3"
    [ -f "$SDL3/lib/libSDL3.a" ] && return
    [ -d "$SDL3/src" ] || git clone --depth 1 -b release-$SDL3_VERSION https://github.com/libsdl-org/SDL "$SDL3/src" || exit 1
    [ "$(git -C "$SDL3/src" rev-parse HEAD)" = "$SDL3_COMMIT" ] || { echo "unexpected SDL3 sources"; exit 1; }
    cmake -S "$SDL3/src" -B "$SDL3/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$SDL3" -DCMAKE_INSTALL_LIBDIR=lib -DSDL_STATIC=ON -DSDL_SHARED=OFF -DSDL_TEST_LIBRARY=OFF $* || exit 1
    cmake --build "$SDL3/build" --config Release --parallel && cmake --install "$SDL3/build" --config Release || exit 1
}

if [ "$(uname)" != "Darwin" ]; then

# setup (ArchLinux) ----------------------------------------------------------
[ ! -f ".setup" ] && [ -x "$(command -v pacman)"  ] && sudo pacman -Sy && sudo pacman -Sy --noconfirm gcc upx cmake ninja pkgconf libx11 libxext libxrandr libxcursor libxfixes libxi libxss libxtst libxkbcommon wayland wayland-protocols libdecor mesa alsa-lib libpulse pipewire dbus ibus && echo>.setup
# setup (Debian, Ubuntu, etc)
[ ! -f ".setup" ] && [ -x "$(command -v apt-get)" ] && sudo apt-get -y update && sudo apt-get -y install gcc g++ upx cmake ninja-build pkg-config libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols libdecor-0-dev libgl1-mesa-dev libegl1-mesa-dev libasound2-dev libpulse-dev libpipewire-0.3-dev libdbus-1-dev libibus-1.0-dev libudev-dev && echo>.setup

sdl3

# compile -------------------------------------------------------------------- do not use -O3 below. zxdb cache will contain 0-byte files otherwise.
echo gcc src/app.c -I src -I "$SDL3/include" -o ./Spectral.linux -O2 -DNDEBUG=3 -D_GNU_SOURCE -Wno-unused-result -Wno-unused-value -Wno-format -Wno-multichar -Wno-pointer-sign -Wno-string-plus-int -Wno-empty-body "$SDL3/lib/libSDL3.a" -lm -lpthread -ldl $* || exit
     gcc src/app.c -I src -I "$SDL3/include" -o ./Spectral.linux -O2 -DNDEBUG=3 -D_GNU_SOURCE -Wno-unused-result -Wno-unused-value -Wno-format -Wno-multichar -Wno-pointer-sign -Wno-string-plus-int -Wno-empty-body "$SDL3/lib/libSDL3.a" -lm -lpthread -ldl $* || exit

cp ./Spectral.linux SpectralNoZXDB.linux

# build polyfill and patch glibc, so our binary works in older linux distros as well
# git clone https://github.com/corsix/polyfill-glibc && cd polyfill-glibc && ninja polyfill-glibc && cd ..
# ./polyfill-glibc/polyfill-glibc --target-glibc=2.17 Spectral.linux

# compress executable
upx -9 Spectral.linux

# embed zxdb -----------------------------------------------------------------
#src/res/embed.linux Spectral.linux @SpectralEmBeDdEd
#src/res/embed.linux Spectral.linux src/res/zxdb/Spectral.db.gz
#src/res/embed.linux Spectral.linux @SpectralEmBeDdEd
#cat Spectral.linux src/res/embed src/res/zxdb/Spectral.db.gz src/res/embed > Spectral.linux
dd if=src/res/embed >> Spectral.linux
dd if=src/res/zxdb/Spectral.db.gz >> Spectral.linux
#dd if=src/res/embed >> Spectral.linux

fi

if [ "$(uname)" = "Darwin" ]; then

# compile --------------------------------------------------------------------
export SDKROOT=$(xcrun --show-sdk-path)
[ -x "$(command -v cmake)" ] || brew install cmake
sdl3
# frameworks that SDL3 needs come from its .pc file. they are in "Libs:" if it is static only, or in "Libs.private:" otherwise
gcc src/app.c -I src -I "$SDL3/include" -o ./Spectral.osx -O3 -DNDEBUG=3 -Wno-unused-result -Wno-unused-value -Wno-format -Wno-multichar -Wno-pointer-sign -Wno-string-plus-int -Wno-empty-body -Wno-dangling-else "$SDL3/lib/libSDL3.a" $(grep '^Libs' "$SDL3/lib/pkgconfig/sdl3.pc" | grep -oE -- '-Wl,-(weak_)?framework,[A-Za-z]+|-l[A-Za-z0-9]+' | grep -v SDL3) -lobjc -lm $* || exit

# embed zxdb
#src/res/embed.osx Spectral.osx @SpectralEmBeDdEd
#src/res/embed.osx Spectral.osx src/res/zxdb/Spectral.db.gz
#src/res/embed.osx Spectral.osx @SpectralEmBeDdEd
#cat Spectral.osx src/res/embed src/res/zxdb/Spectral.db.gz src/res/embed > Spectral.osx
dd if=src/res/embed >> Spectral.osx
dd if=src/res/zxdb/Spectral.db.gz >> Spectral.osx
#dd if=src/res/embed >> Spectral.osx

# embed icon and make .app
test -d Spectral.app && rm -rf Spectral.app
sh src/res/img/appify.sh --script ./Spectral.osx --name "Spectral" --icons src/res/img/noto_1f47b_1k.icns

# make .dmg from .app
test -f Spectral.dmg && rm Spectral.dmg
sh src/res/img/create-dmg/create-dmg \
    --volname "Spectral" \
    --window-pos 200 120 \
    --window-size 800 400 \
    --icon Spectral 200 190 \
    --app-drop-link 600 185 \
    --background src/res/img/dmg_background0.png \
    --no-internet-enable Spectral.dmg Spectral.app

fi

exit

:windows

@echo off

for /f "tokens=1,* delims= " %%a in ("%*") do set ALL_FROM_2ND=%%b

if "%1"=="" (
    make rel
)

if "%1"=="-h" (
    echo make [asan^|dev^|opt^|rel^|suite^|server^|mcpb] [compiler-flags]
    exit /b
)

if "%1"=="cmd" (
    %ALL_FROM_2ND%
    exit /b
)

if "%1"=="suite" (
    rem headless regression tests. see src\MODULES.md
    cl /nologo src\tests\harness.c -I src /O2 /MT /DNDEBUG=3 /Feharness.exe || goto error
    harness --suite src\tests\suite.txt
    exit /b
)

if "%1"=="server" (
    rem community server (chat, rankings). see src\net\server.c
    cl /nologo src\net\server.c /O2 /MT /Fespectral-server.exe
    exit /b
)

if "%1"=="mcpb" (
    rem Spectral.mcpb is an extension for Claude desktop: Settings ^> Extensions, and drag it there. see src\app\mcp.h
    if not exist Spectral.exe call make rel || goto error
    if not exist .mcpb\server mkdir .mcpb\server
    copy /y Spectral.exe .mcpb\server > nul || goto error
    copy /y src\res\mcp\manifest.json .mcpb > nul || goto error
    copy /y src\res\img\noto_1f47b.png .mcpb\icon.png > nul || goto error
    tar -a -c -f Spectral.zip -C .mcpb manifest.json icon.png server || goto error
    move /y Spectral.zip Spectral.mcpb > nul || goto error
    echo Spectral.mcpb is ready
    exit /b 0
)

if "%1"=="deps" (
    rem Spectral.exe is meant to be shared as it is: fail if it needs any dll that is not part of windows
    dumpbin /nologo /dependents Spectral.exe || goto error
    dumpbin /nologo /dependents Spectral.exe | findstr /i "SDL vcruntime msvcp ucrtbase api-ms-win-crt" && goto error
    echo ok: no external dlls
    exit /b 0
)

if "%1"=="test" (
    call make opt -DPRINTER -DTESTS %ALL_FROM_2ND% || goto error
    pause

    rem Z80------------------------------------------

    rem spectral "tests\z80\rak\z80test-1.0\z80ccf.tap"
    rem spectral "tests\z80\rak\z80test-1.0\z80doc.tap"
    rem spectral "tests\z80\rak\z80test-1.0\z80docflags.tap"
    rem spectral "tests\z80\rak\z80test-1.0\z80flags.tap"
    rem spectral "tests\z80\rak\z80test-1.0\z80full.tap"
    rem spectral "tests\z80\rak\z80test-1.0\z80memptr.tap"
    rem spectral "tests\z80\rak\z80test-1.2a\z80ccf.tap"
    rem spectral "tests\z80\rak\z80test-1.2a\z80ccfscr.tap"
    rem spectral "tests\z80\rak\z80test-1.2a\z80doc.tap"
    rem spectral "tests\z80\rak\z80test-1.2a\z80docflags.tap"
    rem spectral "tests\z80\rak\z80test-1.2a\z80flags.tap"
    rem spectral "tests\z80\rak\z80test-1.2a\z80full.tap"
    rem spectral "tests\z80\rak\z80test-1.2a\z80memptr.tap"
    rem spectral "tests\z80\woodster\z80tests.tap"
    rem spectral "tests\z80\zexall\zexall.tap"
    rem spectral "tests\z80\zexall\zexall2.tap"
    rem spectral "tests\z80\zexall\zexbit.tap"
    rem spectral "tests\z80\zexall\zexdoc.tap"
    rem spectral "tests\z80\zexall\zexfix.tap"

    rem spectral "tests\z80\redcode\Z80 XCF Flavor.tap"

    rem https://github.com/redcode/Z80/wiki/Z80-Block-Flags-Test
    rem spectral "tests\z80\z80bltst.tap"

    rem https://github.com/redcode/Z80/wiki/Z80-INT-Skip
    spectral "tests\z80\int_skip.tap"

    exit /b
)

if "%1"=="tidy" (
    del *.res
    del *.obj
    del *.exe
    del *.pdb
    del *.ilk
    del *.zip
    del *.exp
    del *.lib
    del src\res\zxdb\*.db
    del src\res\zxdb\*.exe
    del src\res\zxdb\*.sqlite
    exit /b
)

if "%1"=="dev" (
    taskkill /f /im remedybg.exe > nul 2> nul

    call make nil /Zi %ALL_FROM_2ND% || goto error
    rem copy /b/y Spectral.exe+src\res\embed+src\res\zxdb\Spectral.db.gz+src\res\embed Spectral.exe > nul

    exit /b
)

if "%1"=="asan" (
    set cc=cl
    call make dev /fsanitize=address %ALL_FROM_2ND% || goto error

    tasklist /fi "ImageName eq remedybg.exe" 2>NUL | find /I "exe">NUL || (where /q remedybg.exe && start remedybg -q -g Spectral.exe)

    exit /b
)

if "%1"=="opt" (
    rem /dynamicdeopt 
    rem do not use /O1 or /O2 below. ayumi drums will be broken in AfterBurner.dsk otherwise (not anymore?)
    rem do not use /O2 below. +3 FDC may behave weirdly otherwise (AfterBurner.dsk/GNG.dsk)
    rem false positives: +1 (vs19) .. +4 (vs22) - secureage (bc of DNDEBUG and optimization flags lol)
    call make nil /Ox /MT /DNDEBUG /GL /GF %ALL_FROM_2ND% || goto error
    rem false positives: +12
    rem where /q upx.exe && upx Spectral.exe

    rem copy /y Spectral.exe SpectralNaked.exe > nul
    rem false positives: +2 - crowdstrike falcon, cylance
    rem copy /b/y SpectralNaked.exe+src\res\embed SpectralNoZXDB.exe > nul
    rem false positives: +1 - microsoft (defender)
    rem copy /b/y SpectralNoZXDB.exe+src\res\zxdb\Spectral.db.gz+src\res\embed Spectral.exe > nul

    exit /b
)

if "%1"=="rel" (
    taskkill /f /im Spectral.exe > nul 2> nul
    call make opt -Dmain=WinMain -DNDEBUG=3 %ALL_FROM_2ND% || goto error

    del *.ilk 1> nul 2> nul
    del *.pdb 1> nul 2> nul
    del *.obj 1>nul 2>nul
    del *.ilk 1>nul 2>nul
    del *.pdb 1>nul 2>nul

    rem extension for Claude desktop has a copy of the .exe: keep both in sync. build is fine even if this fails
    if exist Spectral.exe call make mcpb || echo warning: Spectral.mcpb is not updated

    exit /b 0
)

where /q cl.exe || call "%VS170COMNTOOLS%/../../VC/Auxiliary/Build/vcvarsx86_amd64.bat" >nul 2>nul
where /q cl.exe || call "%VS160COMNTOOLS%/../../VC/Auxiliary/Build/vcvarsx86_amd64.bat" >nul 2>nul
where /q cl.exe || call "%VS150COMNTOOLS%/../../VC/Auxiliary/Build/vcvarsx86_amd64.bat" >nul 2>nul
where /q cl.exe || call "%VS140COMNTOOLS%/../../VC/bin/x86_amd64/vcvarsx86_amd64.bat" >nul 2>nul
where /q cl.exe || call "%VS120COMNTOOLS%/../../VC/bin/x86_amd64/vcvarsx86_amd64.bat" >nul 2>nul
where /q cl.exe || call "%ProgramFiles%/microsoft visual studio/2022/community/VC/Auxiliary/Build/vcvarsx86_amd64.bat" >nul 2>nul
where /q cl.exe || call "%ProgramFiles(x86)%/microsoft visual studio/2019/community/VC/Auxiliary/Build/vcvarsx86_amd64.bat" >nul 2>nul
where /q cl.exe || call "%ProgramFiles(x86)%/microsoft visual studio/2017/community/VC/Auxiliary/Build/vcvarsx86_amd64.bat" >nul 2>nul

setlocal enableDelayedExpansion
if "%cc%"=="" (
set "cc=clang-cl -GS- -Wno-multichar -Wno-unused-value -Wno-macro-redefined -Wno-implicit-function-declaration -Wno-deprecated-declarations -Wno-empty-body -Wno-pointer-sign -Wno-dangling-else -Wno-string-plus-int"
(where /q clang-cl || set "cc=cl" >nul 2>nul)
)

rem X86 use /arch:SSE2 to maximize performance
rem X64 do not use /arch:AVX2 to maximize compatibility. see issue #4
if "%__DOTNET_PREFERRED_BITNESS%"=="32" (set ARCH=/arch:SSE2) else (set ARCH=/arch:AVX)


rem static SDL3 (headers in %SDL3%\sdl3\*.h, library in %SDL3%\sdl3\x64\SDL3-static.lib). no dll needed.
rem gets built from sources into .sdl3\ folder if there is no ..\sdl3 folder. this is what CI does
set SDL3_VERSION=3.4.18
set SDL3_COMMIT=829a65d769d935c4852f8159e964312c0957260a
if "%SDL3%"=="" (if exist "..\sdl3\sdl3\x64\SDL3-static.lib" (set "SDL3=..\sdl3") else (set "SDL3=.sdl3"))
if not exist "!SDL3!\sdl3\x64\SDL3-static.lib" (
    if not exist "!SDL3!\src" git clone --depth 1 -b release-%SDL3_VERSION% https://github.com/libsdl-org/SDL "!SDL3!\src" || goto error
    git -C "!SDL3!\src" rev-parse HEAD | findstr /b /c:"%SDL3_COMMIT%" || goto error
    cmake -S "!SDL3!\src" -B "!SDL3!\build" -A x64 -DSDL_TEST_LIBRARY=OFF -DSDL_SHARED=OFF -DSDL_STATIC=ON -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded || goto error
    set "CL=/MP"
    cmake --build "!SDL3!\build" --config Release || goto error
    set "CL="
    if not exist "!SDL3!\sdl3\x64" mkdir "!SDL3!\sdl3\x64"
    copy /y "!SDL3!\src\include\SDL3\*.h" "!SDL3!\sdl3" > nul || goto error
    copy /y "!SDL3!\build\Release\SDL3-static.lib" "!SDL3!\sdl3\x64" > nul || goto error
)

rc /fo zxdb.res src\res\zxdb\app.rc

echo !cc! src\app.c src\backend\sys_window.cc zxdb.res "!SDL3!\sdl3\x64\SDL3-static.lib" -I src -I "!SDL3!" /FeSpectral.exe !ARCH! %ALL_FROM_2ND%
     !cc! src\app.c src\backend\sys_window.cc zxdb.res "!SDL3!\sdl3\x64\SDL3-static.lib" -I src -I "!SDL3!" /FeSpectral.exe !ARCH! %ALL_FROM_2ND% || goto error

del zxdb.res



for /f "tokens=1-3 delims=," %%A in ('
    powershell -NoProfile -Command "(Get-Date).ToString('yy,MM,dd')"
') do (
    set "year=%%A"
    set "month=%%B"
    set "today=%%C"
)

rem where /q rcedit-x64 || (git clone https://github.com/electron/rcedit && pushd rcedit && git checkout 28a1319 && rc src\rcedit.rc && cl /Fercedit-x64 src\*.res src\*.c* /EHsc version.lib && copy *.exe /y .. && popd)
rem where /q rcedit-x64 || (git clone https://github.com/electron/rcedit/ && pushd rcedit && cmake . && msbuid rcedit.sln && popd)
rem where /q rcedit-x64 || (
rem git clone https://github.com/electron/rcedit && pushd rcedit && git checkout 28a1319
rem echo cmake_minimum_required^(VERSION 3.15^) > CMakeLists.txt
rem echo set^(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded"^) >> CMakeLists.txt
rem echo project^(rcedit^) >> CMakeLists.txt
rem echo add_executable^(rcedit src/main.cc src/rescle.cc src/rcedit.rc^) >> CMakeLists.txt
rem echo target_link_libraries^(rcedit version.lib^) >> CMakeLists.txt
rem cmake . && msbuild rcedit.sln
rem copy /y Debug\rcedit.exe ..\rcedit-x64.exe
rem popd
rem )

ping -n 2 -w 1500 localhost > nul && rem wait 1s between 2 consecutive pings, so windows defender is able to scan our executable
where /q rcedit-x64 || curl -LO https://github.com/electron/rcedit/releases/download/v2.0.0/rcedit-x64.exe
where /q rcedit-x64 && ^
rcedit-x64 "Spectral.exe" --set-file-version "!year!.!month!.!today!.!today!!month!" && ^
rcedit-x64 "Spectral.exe" --set-product-version "2.03-wip" && ^
rcedit-x64 "Spectral.exe" --set-icon src\res\img\noto_1f47b.ico || goto error

if "%__DOTNET_PREFERRED_BITNESS%"=="32" (
    move /y Spectral.exe Spectral32.exe
)

exit /b 0

rem note to self: how to make a SpectralPlayer.exe version now
rem replace ZX_PLAYER=0 as ZX_PLAYER=1
rem echo.>src\res\zxdb\Spectral.db.gz
rem make
rem copy /y Spectral.exe + src\res\embed SpectralPlayer.exe

:error
@copy , ,, >nul
