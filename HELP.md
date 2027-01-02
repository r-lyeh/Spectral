# Spectral in one page

**Press ESC.** Everything is in that menu, and it works with mouse, keyboard and gamepad. Bottom line always tells what the selected row does.

## Load a game
- **Drop a file** on the window, or ESC > *Open a file*, or `Spectral game.tap` in a console. It selects the model, loads and starts on its own.
- ESC > *Library*: type to search. Left to right: *All* (online catalog), *Like* (with your hearts), *Recent*, and *Files* (your own folder, see ESC > *More* > *My games folder*).
- ZIP, RAR and GZ files are fine. No need to extract them.

| What | Files |
|:-|:-|
| Tapes | `.tap .tzx .pzx .csw` |
| Disks | `.dsk .mgt .img .trd .scl .fdi .$b .$c .$d` |
| Snapshots, recordings, ROMs | `.z80 .sna .szx .rzx .rom` |
| Others | `.ay` music, `.scr` screens, `.pok` cheats, `.pal .gpl .hex` palettes, `.fx` shaders |

## Save and go on later
- **F5** saves and **F9** loads the last one. All of them, with moving pictures, are in ESC > *Save and load*. DEL removes one.
- When you quit, your session is saved, and it goes on next time. See ESC > *More* > *Carry on next time*.
- Those saves are for Spectral only. To go on in other emulators, use the *.szx* button in that page. Tape and disk are not in that file, so keep them at hand if the game loads more parts.
- Pictures and videos have clean pixels. Turn *Crisp* off, in that page, to have the CRT or PAL look in them, and *UI* on to have the menus too.

## Keys
| Key | What it does | Key | What it does |
|:-|:-|:-|:-|
| ESC | Menu, and back | F6 | Less input lag |
| F1 | Instructions of the game | F7 | TV look: flat, CRT, PAL... |
| F2 | Play or stop the tape | F8 | Fast forward |
| F3 | Turn over: other side, or next tape or disk | F9 | Load |
| F4 | Map of the game | F10 | Record a video. Again to stop |
| F5 | Save | F11, ALT+ENTER | Full screen |
| Cursors, TAB | Joystick, and fire | F12 | Take a picture |

- F1..F12 can be changed: keep one pressed, or ESC > *Controls* > *Function keys*.
- SHIFT is CAPS SHIFT and CTRL is SYMBOL SHIFT. Hold right SHIFT to go faster.
- In the Library: ENTER plays, TAB changes the size of the pictures, SPACE gives hearts, CTRL+ENTER tells more about a game (cheats, maps, versions, replays), and CTRL+TAB goes to next list.
- Try also `genre:puzzle`, `tag:...`, `author:...`, `press:8.11`, a year, a company, an author, or `rzx` for games with replays.

## If something goes wrong
- **It does not load**: set *Fast forward* and *Turbo ROM* to off, in ESC > *Tape* > *Loading*. Or try another model, in ESC > *Machine*, or another version of it (CTRL+ENTER in the Library).
- **Gamepad buttons are wrong for a game**: ESC > *Controls* > *Gamepad buttons*, and choose *Only for this game* before changing them.
- **Joystick does nothing**: choose *Kempston* or *Sinclair* in the game, or another one in ESC > *Controls*.
- **Recreated ZX Spectrum keyboard**: set it in game mode (layer A), and turn on ESC > *Controls* > *Recreated Spectrum*. CAPS SHIFT + 5678, 0 and SPACE are cursors, delete and back in the menus.
- **Videos are too big**: put [ffmpeg](https://ffmpeg.org/) next to Spectral, or anywhere in your PATH.

## Where your files are
Next to the program. In macOS: `~/Library/Application Support/Spectral`, and pictures and videos go to your own *Pictures* and *Movies* folders.

| File | What it is |
|:-|:-|
| `Spectral *.png .scr .mp4` | Pictures and videos |
| `.Spectral/Spectral.ini` | Your options. Remove it to start again |
| `.Spectral/Spectral.zip` | **Your saves**, by game |
| `.Spectral/Spectral.sav` | Last session |
| `.Spectral/Gamepads.ini` | Gamepad buttons of each game |
| `.Spectral/Spectral.fav`, `.rec` | Hearts, and recent games |
| `.Spectral/Spectral.pal`, `.fx` | Last palette and shader in use |
| `.Spectral/Spectral.photo`, `.key` | Your photo and your identity in *Play together*. Keep `.key` private |
| `.Spectral/Spectral.48 .128 .128p .+2 .+3` | ROMs. Replace them, if you want to use other ones |
| `.Spectral/A` .. `Z`, `#` | Downloads. They can be removed |

To move to another computer, copy the `.Spectral` folder. It is a hidden one in Linux and macOS.

## With Claude
Drag `Spectral.mcpb` to Settings > Extensions, in Claude desktop. Then ask it to play a game, to write some BASIC, or to look inside a program. It uses its own Spectrum, with no window: yours is not touched.
Other AI assistants: run `Spectral --mcp`. It is a MCP server over stdio.

## A game in a single file
ESC > *More* > *Make a game .exe* writes a player with your game and your current options in it. Name of the file matters: `-CRT`, `-PAL` and `-RF` select the TV look.
