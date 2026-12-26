# Texts for the GitHub issues

Nothing has been posted. Copy what you like. "v2.01" is the version in the source: change it if the release gets another number.

## #57 Documentation please

> There is a guide now, in one page: HELP.md. How to load and save, all keys, what to do if something fails, and where your files are. It is linked from the README.
>
> About your two problems: F5 saves and F9 loads by default, and saves are in ESC > Save and load. They are kept in `.Spectral/Spectral.zip`, and are for Spectral only: `.szx` files can be loaded, but not written yet.

## #46 File extensions used by Spectral

> These are the ones that only make sense for Spectral. All of them are in the `.Spectral` folder:
>
> - `Spectral.ini`: options (text)
> - `Spectral.sav`: last session
> - `Spectral.zip`: all saves. A regular zip, with `.sav` files in it
> - `Spectral.fav`: hearts, and what works
> - `Spectral.rec`: recent games (text)
> - `Spectral.photo`, `Spectral.key`: photo and identity for playing together. Do not share the `.key`
> - `Spectral.db`: optional. A newer ZXDB catalog, next to the program
>
> The rest are common formats: `Spectral.pal` (palette), `Spectral.fx` (GLSL shader), and `Spectral.48 .128 .128p .+2 .+3`, which are plain ROM dumps.

## #16 REQUESTS

Same numbers as before, so old comments still make sense.

> **Done**
> - [x] [4] mac m1 binaries
> - [x] [5] netplay
> - [x] [6] MP3s
> - [x] [7] recent games
> - [x] [9] mouse wheel in all lists
> - [x] [10] pan and zoom for maps and inlays
> - [x] [11] word wrap for texts. Tables and drawings are kept
> - [x] [12] search by any part of the name
> - [x] [14] hearts for local files
> - [x] [16] links in game info: year, company, genre, authors, tags
> - [x] [17] everything can be done with a gamepad
> - [x] [19] hearts and compatibility from the page of the game
> - [x] [20] [23] gamepad buttons and joysticks can be chosen, per player
> - [x] [24] guide
> - [x] [28] each menu shows its own keys, at the bottom
> - [x] [30] full screen can be left from the menu, with the mouse
> - [x] [35] filter by typing
> - [x] [38] first launch tells which key opens the menu
> - [x] [41] saves per game, with date and moving pictures
> - [x] [43] menus have names and values now, not only icons
>
> **Partly**
> - [ ] [1] local files are matched by name, and tapes by their own title too. No metadata nor sidecar files
> - [ ] [8] removing a save needs DEL twice, and session is saved on quit. Reset and "Forget all media" do not ask
> - [ ] [15] search has `genre:`, `tag:` and `rzx`, and any year, company or author. No before/after
> - [ ] [25] there is a Quit row in the menu. It does not ask, since the session is saved
> - [ ] [26] TV look can be flat, CRT, PAL or your own shader. No separate switch for the curvature
> - [ ] [39] page of a game has "Continue" if there are saves. Not shown in the list yet
> - [ ] [42] AY and MP3 tracks of a game can be played from its page. No music library
>
> **To do**
> - [ ] [2] win x86 binaries
> - [ ] [3] win arm64 binaries
> - [ ] [13] hashes of local files
> - [ ] [18] smooth size with Ctrl + wheel
> - [ ] [21] Ctrl + A in the search box
> - [ ] [22] own gamecontrollerdb.txt file
> - [ ] [27] check for updates
> - [ ] [29] steam
> - [ ] [31] notes for games
> - [ ] [32] translations of the menus
> - [ ] [33] music goes on while the window is dragged
> - [ ] [34] shell extensions
> - [ ] [36] mirror of the whole catalog
> - [ ] [37] mark games already played
> - [ ] [40] show media types and saves in the list
> - [ ] [44] maps open where you are
> - [ ] [45] automatic mapper
> - [ ] [46] exclusive full screen

## #17 ROADMAP

> **Done since then**
> - [x] gamepad navigation
> - [x] choose any part of a tape
> - [x] animated save states
> - [x] video with sound
> - [x] playing together (netplay)
>
> **Soon**
> - [ ] choose tape or disk within a zip with many files. First one is used
>
> **Some day**
> - [ ] ghost mode
> - [ ] automatic game maps
> - [ ] p2p storage
> - [ ] artwork, underlays and bezels
> - [ ] live assembler
> - [ ] md5 hashes. Not all files in ZXDB have one, and they would make the catalog a lot larger
> - [ ] RZX recording
> - [ ] writing `.szx` and `.z80` files

## #18 FRONTEND ISSUES

> **Fixed**
> - [x] cannot close the app after loading a `.scr` (1.07)
> - [x] digital signature (1.07)
> - [x] mp3s and sound effects depended on speed (1.10)
> - [x] AY core out of tune (1.10)
> - [x] videos had no sound. It needs ffmpeg
> - [x] very large maps: pan and zoom
> - [x] dark theme: menus and messages are drawn by Spectral now, and look the same everywhere
>
> **To be checked again**
> - [ ] TurboSound a bit out of sync: Aliens Neoplasma. It can be enabled in any model now
> - [ ] beeper in the 8 channels demo
> - [ ] pictures and videos with a `.fx` shader applied
>
> **Partly**
> - [ ] running game blinks in the library, but only when it is a list. Not with pictures yet
>
> **By design, or gone**
> - RF does not affect the library, or small pictures would be too blurry
> - right button in the old left bar: that bar is gone

