#define SPECTRAL "v2.03-wip"

/*
int _getch();
#include <string.h>
#define strdup  _strdup  // fucking m$
#define strcmpi _strcmpi // fucking m$
#include <stdio.h>
#define fileno  _fileno  // fucking m$
*/

/* planned for v2.00

- [*] irc/lobby (mount server)
- [x] <3<3<3 rating system
- [x] standalone .ini options
- [ ] optimize flashload via better rom traps. current CALL (HL) opcode is just expensive
- [ ] P128: ay glitches (ddragon.tap) + robocop in P128 (INT sync?)
- [ ] ps3 gamepad usb (worth?)
- [x] multiface
- [*] multiplayer
- [ ] 57 Documentation please!
- [x] ARM builds (Linux+Win)
- [ ] invert tape polarity (if ZX == 200)
- [ ] pzx: darkstar (PAUSE_REMOVE)

*/

#define CROSSHAIR_STR     "\b\b\b\b\b\b\b"
#define CROSSHAIR2_STR    ""
#define TANK_STR          "𜲟"
#define PLUS_STR          "𜸺" // "+"
#define DOTS3_STR         "…"
#define DASH3_STR         "\bΞ\b\b\b\b\b\b\b–\b\b\b\b\bΞ\b\b\b\b\b\b\b–"
#define AE_STR            "Æ"
#define FL_STR            "ﬂ"
#define SPEED_STR         ""
#define PACMAN_STR        ""
#define PACMAN_ALT_STR    ""
#define WIFI_STR          ""
#define FF_STR            "\b\b" PLAY_STR "\b\b\b" PLAY_STR "\b\b"
#define REWIND_STR        "\b\b" REVPLAY_STR "\b\b\b" REVPLAY_STR "\b\b"
#define DOWNLOAD_STR      "⭣\b\b\b\b\b\b\b_"
#define STOP_STR          "■"
#define RETURN_STR        "↲"
#define CIRCLE_SOLID_STR  ""

#define AUTOFIRE_STR  CROSSHAIR_STR
#define FIRE_STR      CROSSHAIR_STR
#define OPTIONS_STR   DASH3_STR
#define LOAD_STR      FOLDER_STR
#define SAVE_STR      DISK_STR
#define TAPE_STR      FF_STR
#define TRANSLATE_STR AE_STR // FL_STR
#define REC_STR       CIRCLE_SOLID_STR
#define LOBBY_STR2(c) (c ? PACMAN_ALT_STR : PACMAN_STR)

#include <stdio.h>

int dummy1(const char *s) { return 1; }
int dummy0(const char *fmt, ...) { return 0; }

#if !DEV // disable console logging in release builds (needed for linux/osx targets)
int (*putx)(const char *t) = dummy1;
int (*printfx)(const char *fmt, ...) = dummy0;
#else
int (*putx)(const char *t) = puts;
int (*printfx)(const char *fmt, ...) = printf;
#endif

static void loggers_(int m) {
    if(m) {
        putx = puts;
        printfx = printf;
    } else {
        putx = dummy1;
        printfx = dummy0;
    }
}
#define puts putx
#define printf printfx

void loggers(int m);

#define ui_alert(body) do { \
    ui_dialog_new(NULL); \
    ui_dialog_option(0,body,NULL, 0,NULL ); \
    ui_dialog_separator(); \
    ui_dialog_option(1,"OK\n",NULL,0,NULL); \
} while(0)


// # build (windows)
// cl app.c /FeSpectral.exe /O2 /MT /DNDEBUG=3 /GL /GF /arch:AVX
//
// # build (linux, debian)
// sudo apt-get install mesa-common-dev libx11-dev gcc libgl1-mesa-dev libasound2-dev
// gcc app.c -o Spectral -O3 -DNDEBUG=3 -Wno-unused-result -Wno-format -Wno-multichar -lm -ldl -lX11 -lGL -lasound -lpthread
//
// # done
// cpu, ula, mem, rom, 48/128, key, joy, ula+, tap, ay/ym, beep, sna/128, fps, tzx, if2, zip, rf, menu, kms, z80, scr,
// key2/3, +2a/+3, fdc, dsk, autotape, gui, KL modes, load "" code, +3 fdc sounds, +3 speedlock, issue 2/3,
// pentagon, trdos, trdos (boot), translate game menus, 25/30/50/60 hz, game2exe,
// zxdb, custom tiny zxdb fmt, embedded zxdb, zxdb cache, zxdb download on demand, zxdb gallery
// ay player, pzx, rzx (playback), redefineable FN keys, mpg recording, mp4 recording, nmi, zx palettes,
// gamepads, gamepad bindings, turbosound (turboAY), autofire, alt z80 rates, media selector,
// border effects, border overscan, rainbow graphics, multicolor, HAL10H8 bugs, zoom x1..x8,
// lenslok, resizeable, ultrawide ula, host keyboard, custom shaders, screenmate, tape counter,
// stereo ABC/ACB, lobby chat, flashload, gamepad x4, animated savestates,
// glue sequential tzx/taps in zips (side A) -> side 1 etc)
// sequential tzx/taps/dsks do not reset model
// scan folder if dropped or supplied via cmdline

// @todo:
// [ ] if PC on a known poke location (immunity, infinite lives, etc) -> set gamepad rumble
// [ ] X<3<3<3
// [ ] bind all commands to cmdline: spectral -tv:0 --ULA=1 AY2
// [ ] try duimon's bezels
// [ ] audio sn76489
// [ ] audio filters
// [ ] read mags: concatenate all pags, and invoke external pdf viewer since our window resolution forbids reading hq text
// [ ] phantom typist to autoload some .dsks: rex, after the war re-imagined
// [ ] pok: mask menu + undo
// [ ] zx: multiface1, multiface128/genie128, multiface3
// [x] zx: multiface: Cauldron 1 (Silverbird) can reset after NMI + "return". not a bug: ROM of the multiface one takes its IM 1 for an IM 2. see AGENTS.md
// [x] menu: rename "Games" to "Library" in main menu. see: app/menu_pages.h, main menu row + 'GAME' entry in the list of buttons
// [x] menu: safe triangle. moving the mouse diagonally from a row (ie, Machine) to its panel at right should not select the rows in between.
//     triangle is mouse + top-left and bottom-left corners of next panel: while mouse moves inside it, keep the row selected.
//     add a short timeout, so a mouse that stops or goes slowly up/down still selects rows. see: menu_aim() in app/menu_slide.h
//     refs: imgui's BeginMenuEx(), and "Breaking down Amazon's mega dropdown" https://bjk5.com/post/44698559168/breaking-down-amazons-mega-dropdown
// [ ] autofps: exolon/alien8 @ 50fps
// [x] overlay: optimize: clear & redraw only if mouse == mouse_prev
// [*] snow: done, but not checked against these yet: Robocop 3, iLogicAll, Fantasy World Dizzy, Astro Marine Corps, Vectron... https://spectrumcomputing.co.uk/forums/viewtopic.php?p=114970&sid=54c80b833347da3e9f5398d4e9e0a0c5#p114970
// [ ] coop: ghost mode (single player vs ghost) time-based games: outrun, enduro
// [ ] disasm: breakpoint on a source code expression with wildcards. ie, break on "HALT\n*\nJ*\n"
// [ ] beeper: 10khz @dmitryurbanovich4748 "The music sounds harsh only because it was never supposed to be played at such high fidelity. It was expected to be played through low-cost amplifier and a speaker, which can't produce anything above 10kHz. Also, since it is only "full on" and "off", it caused all sorts of subtle distortion in the amplifier, so it actually sounded quite warm and pleasant (in comparison to what we hear in your video)."
// [ ] media: load romtrap $559
// [ ] media: push/pop zx state for thumbnails and miniatures
// [x] zxdb: emit warning on failed game downloads. or, do not proceed into boot() at least
// [ ] tape buttons
// [ ] tape 'tape' wav
// [ ] tape idea: add initial leading blank silence
// [ ] tape idea: do not add mega silence if "side A/1" is first block (HuntForRedOctober, italy1990winnersedition)
// [ ] tape idea: remove most of extremely large ending silences (krakatoa)
// [ ] tape idea: eat contiguous silences while tape polarity does not change and autoplay is on (welcometohollywood)
// [ ] try 48k syntax highlighting: https://github.com/reclaimed/prettybasic
// [ ] gallery: search should use our textinput widget
// [ ] gallery: local favourites not showing up in fav tab
// [ ] gallery: find tab misses key shortcuts, bookmark/issue icons and thumbnails mode, and filtering
// [ ] gallery: normalize zxdb/local tape numbers
// 
//  +-------------- game title: positive for zxdb ids, negative for local file ids in current folder
//  |  +----------- zxdb: 0 or id in case of multiple downloads. local: 0 or id in case of multiple files in zip
//  |  |   +------- zxdb: 0 or id in case of multiple files. local: 0 or id in case of multiple basic programs
//  |  |   |   +--- zxdb: 0 or id in case of multiple basic programs
//  |  |   |   |
// #ID#SEQ#BIN#BAS@MEDIASEEK
// 
// #zxdbID#downloadID#diskID#basID
// #zxdbID#downloadID#tapeID#basID
// 
// #localID#fileID#basID etc

// @fixme:
// [ ] zxdb: afterburner/arkanoid: cheats
// [ ] mp3: @leak
// [ ] .sav: mask3.sav, cybernoid2.sav, jack2.sav
// [ ] .sav: 2bits off for tapes? (close the app while attribs for cauldron2 screen$ being loaded. restart the emulator; tape_ticks/ticks?)
// [x] ui_print(): dims not very accurate when ui_monospaced==0. see chasehq2 instructions boundings
// [x] DEV remove beep during .tzx debugprints to console - Twister(zxdb), LaAbadiaDelCrimen (turbo), AndyCapp(zxdb)

// @fixme
// [ ] la abadia del crimen > maps
// [ ] el cartero > Libreria_de_Software_Spectrum_issue_12 > B-4
// [ ] contention+pzx: lonewolf128k.pzx
// [ ] rzx: recording. szx_save() can make the first snapshot
// [ ] pentagon: INT placement. first pixel is at 17985, but fuse has it at 17988. see: ula_timings[]
// [ ] flashing console window while opening https links (windows, release builds), probably recording too (popen)
// [ ] load snowhold.tap, somehow I==0x40 can last after reset/app restart
// [x] dsk sideB : spaceharrier2 and myth cases
// [ ] tzx sideB : alien syndrome (Dro), alien syndrome (RAD)
// [ ] pzx/csw/gdb + turborom
// [ ] TTRacer WITHOUT turborom
// [ ] combatschool.ay
// [ ] robocop.ay + oscilloscopes in AY2 mode. space harrier 2 is fine (??)
// [ ] p128 bottom line (128 menu)
// [ ] lower bottom megashock/
// [ ] linux polyfill (does not work yet)
// [ ] contention: gauntlet3.dsk
// [x] floating: arkanoid way too fast (waited for the beam twice per frame)
// [x] floating: sidewize too slow and/or blinks (it matched in wrong lines, and missed frames). fixed by the new beam timings
// [x] floating: floatspy. self test is ok (48, 128)
// [x] dsk/corrupt vram: cesare plus3.dsk, italia90.dsk, alien storm.dsk, gng.dsk
// [*] lightgun: billy the kid, rookie #4239, space smugglers
// [ ] audio: after 3 mins of play, user got white noise (jetpac)
// [ ] gallery: wordwrap needed when thumbnail names are too large: "Sherlock Holmes: The Lamberley Mystery (1990)(Zenobi Software)"
// [ ] mouse: wheel linux (@juntelart)
// [ ] mouse: wheel inverted (@hexaee, @korb)
// [x] exploding fist+
// [x] turborom + bleepload (sentinel, sidewize, crosswize, jaws)
// [x] too much audio latency?
// [x] 48irons.trd
// [x] p128 .sna
// [x] KLmode broken
// [x] zxdb platoon.tap.zip with .txt file in zipentry #0
// [x] zxdb: do not infer zxdb model from local files with entries >1 hits. eg, jaws.tap
// [x] zxdb: improve 48/128 model detection
//     1st) read zxdb info (Elite: 48k/128k, so 128k), unless
//     2nd) read filename info (Elite48_2.tzx, so 48k), unless
//     3rd) read basic program "ELITE128", so 128k, unless
//     4th) re-selected model from UI
//     cases: plyuk.zip/plyuk128.bas, ringo.zip/ringo128.bas td128/td128.bas
//     cases: oldtower(48k).tap, oldtower(128k).tap, oldtower(pentagon).tap
//     cases: elite, saboteur2, cabal, narc, nigelmansell, lonewolf3, ...

// @timings
// [ ] overscan/border: sentinel (48), defenders of the earth (+3), dark star (hiscore), gyroscope II (?), super wonder boy (pause)
// [ ] contended mem/multicolor: venom mask3, shock megademo, MDA, action force 2, old tower, hardy
// [x] contended IO/border: aquaplane
// [ ] contended IO/border: venom mask3 (border), olympic games, vectron, jaws, platoon (trainer), treasure island 84
// [ ] contended mem: both venom mask3 + exolon main tunes require contended memory; tempo is wrong otherwise
// [x] floating: arkanoid (original), cobra (original), short circuit
// [x] floating: terra cresta, sidewize
// [x] floating: not used by crosswize, emlyn hughes, wizball. nothing to check
// [x] floating: +2A/+3. same table as a real +2A
// [x] tests: https://github.com/redcode/ZXSpectrum/wiki/Tests. all timing tests match (48/128/+3, early timings)
//     butler's 48k tests 36 and 37 fail because kempston joystick is plugged: they read port 31
// [x] tests: late timings. see: ZX_LATE, src/tests/timing.c
// [ ] detection: borderbreak, overscan demo
// [ ] multicolor title: puzznic, eliminator, cabal, bad dream
//
// title (model)                | detection | contended mem:rainbow/multicolor | contended io:overscan/border effects | flick:floating bus
// defenders of the earth (+3)                                                                                ✓
//

// proposal for game mappings
//
//   [P]lay [K]empston [F]uller Sinclair[1] Sinclair[2] [C]ursor key[B]oard [_]others
//   +
//   KEY
//
// as many times as needed, then default assigned keys in following order:
//
//   UpDownLeftRightFire1Fire2Fire3... Pause Break Resume
//
// Example, atic atac: B1 K2 C3 P0 _456 ERQWTZ Space
// becomes,
//
// aticatac.joy:
// P0B1K2C3_456 ERQWTZ Space

#if 0
// mp3 (see: https://worldofspectrum.net/pub/sinclair/music/bonustracks/)
/sinclair/music/bonustracks/720Degrees.mp3.zip
/sinclair/music/bonustracks/Afterburner.mp3.zip
/sinclair/music/bonustracks/CP-M2.2-ModuloDeEntrenamientoSide1.mp3.zip
/sinclair/music/bonustracks/CP-M2.2-ModuloDeEntrenamientoSide2.mp3.zip
/sinclair/music/bonustracks/CZSpectrum-ProgramaDeIniciacion_SideA(LongVersion).mp3.zip
/sinclair/music/bonustracks/CZSpectrum-ProgramaDeIniciacion_SideA(ShortVersion).mp3.zip
/sinclair/music/bonustracks/CaptainAmericaInTheDoomTubeOfDrMegalomann_Resister-WhosCryingNow.mp3.zip
/sinclair/music/bonustracks/CarrierCommand.mp3.zip
/sinclair/music/bonustracks/ChallengeOfTheGobots.mp3.zip
/sinclair/music/bonustracks/ChallengeOfTheGobots_LoFi.mp3.zip
/sinclair/music/bonustracks/Confuzion.mp3.zip
/sinclair/music/bonustracks/Corruption.mp3.zip
/sinclair/music/bonustracks/CusterdsQuest.mp3.zip
/sinclair/music/bonustracks/DaleyThompsonsOlympicChallenge_TheChallenge.mp3.zip
/sinclair/music/bonustracks/DeseertIsalndFloppies(DanDefoe&TheCastaways).mp3.zip
/sinclair/music/bonustracks/DeusExMachinaPart1.mp3.zip
/sinclair/music/bonustracks/DeusExMachinaPart2.mp3.zip
/sinclair/music/bonustracks/DodgyGeezers.mp3.zip
/sinclair/music/bonustracks/DoomdarksRevenge_TheStory.mp3.zip
/sinclair/music/bonustracks/EnormousTurnipThe.mp3.zip
/sinclair/music/bonustracks/EveryonesAWally.mp3.zip
/sinclair/music/bonustracks/ExtricatorThe.mp3.zip
/sinclair/music/bonustracks/FiveLittleDucks(VijfKleineEendjes)(WoltersSoftware).mp3.zip
/sinclair/music/bonustracks/FiveLittleDucks_Side1.mp3.zip
/sinclair/music/bonustracks/HoldMyHand.mp3.zip
/sinclair/music/bonustracks/InsertCoins2_OriginalSoundtrack.mp3.zip
/sinclair/music/bonustracks/JamesBond007ActionPack.mp3.zip
/sinclair/music/bonustracks/KingdomOfKrellThe.mp3.zip
/sinclair/music/bonustracks/LOKOsoftsBestCrap_BonusTrack.mp3.zip
/sinclair/music/bonustracks/MorrisMeetsTheBikers.mp3.zip
/sinclair/music/bonustracks/MusicMachineThe-DemoSong-SideA.mp3.zip
/sinclair/music/bonustracks/MusicMachineThe-DemoSong-SideB.mp3.zip
/sinclair/music/bonustracks/OutRun.mp3.zip
/sinclair/music/bonustracks/PilandInternationalAnthemThe.mp3.zip
/sinclair/music/bonustracks/SU+QuicksilvaPresentTheMegaTape.mp3.zip
/sinclair/music/bonustracks/Sabrina.mp3.zip
/sinclair/music/bonustracks/SideArms_Resister-RightThisTime.mp3.zip
/sinclair/music/bonustracks/Slingshot.mp3.zip
/sinclair/music/bonustracks/SoftCuddly.mp3.zip
/sinclair/music/bonustracks/SpectrumStarterPack1.mp3.zip
/sinclair/music/bonustracks/Starglider2_ExtendedStereoSoundTrack.mp3.zip
/sinclair/music/bonustracks/SuperBowl.mp3.zip
/sinclair/music/bonustracks/ThompsonTwinsAdventureThe_Introduction.mp3.zip
/sinclair/music/bonustracks/TombOfSyrinx.mp3.zip
/sinclair/music/bonustracks/Trantor-TheLastStormtrooper.mp3.zip
/sinclair/music/bonustracks/UnDosTresRespondaOtraVez(3-2-1)(CheetahsoftLtd).mp3.zip
/sinclair/music/bonustracks/UnDosTresRespondaOtraVez.mp3.zip
/sinclair/music/bonustracks/UncleCroucho(LadyClairSinclive&ThePiman).mp3.zip
/sinclair/music/bonustracks/Valkyrie17.mp3.zip
/sinclair/music/bonustracks/Wriggler.mp3.zip
/sinclair/music/bonustracks/automata/01-AllayPallyWally.mp3.zip
/sinclair/music/bonustracks/automata/02-BankruptStock.mp3.zip
/sinclair/music/bonustracks/automata/03-Dartz.mp3.zip
/sinclair/music/bonustracks/automata/04-DeusExMachinaOuttakes.mp3.zip
/sinclair/music/bonustracks/automata/05-ExtremelySillySong.mp3.zip
/sinclair/music/bonustracks/automata/06-Fertilizer.mp3.zip
/sinclair/music/bonustracks/automata/07-IGotBugs.mp3.zip
/sinclair/music/bonustracks/automata/08-NewWheelsJohn.mp3.zip
/sinclair/music/bonustracks/automata/09-Olympimania.mp3.zip
/sinclair/music/bonustracks/automata/10-Pi-Balled.mp3.zip
/sinclair/music/bonustracks/automata/11-Pi-Eyed.mp3.zip
/sinclair/music/bonustracks/automata/12-PutTheCatOutMother.mp3.zip
/sinclair/music/bonustracks/automata/13-SomePeople.mp3.zip
/sinclair/music/bonustracks/automata/14-ThePiracyTango.mp3.zip
/sinclair/music/bonustracks/automata/15-Angel.mp3.zip
/sinclair/music/bonustracks/automata/16-BitOfACult.mp3.zip
/sinclair/music/bonustracks/automata/17-ComputerAlphabet.mp3.zip
/sinclair/music/bonustracks/automata/18-CountryMusac.mp3.zip
/sinclair/music/bonustracks/automata/19-CrummySong.mp3.zip
/sinclair/music/bonustracks/automata/20-DonkayHotay.mp3.zip
/sinclair/music/bonustracks/automata/21-Groucho.mp3.zip
/sinclair/music/bonustracks/automata/22-LeaderOfThePack.mp3.zip
/sinclair/music/bonustracks/automata/23-Pi-BalledBlues.mp3.zip
/sinclair/music/bonustracks/automata/24-Pimania.mp3.zip
/sinclair/music/bonustracks/automata/25-PompeyRock.mp3.zip
/sinclair/music/bonustracks/automata/26-VideoNasty.mp3.zip

// Missing
// [?] Adidas Championship Football
// [?] Frankie Goes to Hollywood
// [?] Hercules
// [?] Platoon
// [?] The Biz (Virgin)
// [?] Sheepwalk (Virgin)
// [?] Starfire (Virgin)
// [?] Flying Train (RandomRecords)
// [?] The Shaky Game (Olympic)
// [?] Titanic (R&R)
// [?] Power drift
// [ ] Soft Aid (Compilation)
// [ ] SU.92 [Nov.89] Megatape 21 
// [ ] XL1 (Compilation)
#endif


#ifndef DEV
#if NDEBUG >= 2
#define DEV 0
#else
#define DEV 1
#endif
#endif

#if DEV
#define ifdef_DEV(t,...)  t
#define ifndef_DEV(t,...) __VA_ARGS__
#else
#define ifdef_DEV(t,...)  __VA_ARGS__
#define ifndef_DEV(t,...) t
#endif

#define DEV_HIGHLIGHT_VRAM_CHANGES (DEV & 2)


// ref: http://www.zxdesign.info/vidparam.shtml
// https://worldofspectrum.org/faq/reference/48kreference.htm
// https://faqwiki.zxnet.co.uk/wiki/ULAplus
// https://foro.speccy.org/viewtopic.php?t=2319

// @todo:
// [ ] animated states
// [ ] zxdb on hover: show animated state if exists. show loading screen otherwise.
// [ ] auto-saves, then F11 to rewind. use bottom bar. when loading, ask: restart or continue?
// [ ] live coding disasm (like bonzomatic)
// [ ] convert side-b/mp3s into voc/pulses
// [ ] embed torrent server/client to mirror the WOS/ZXDB/NVG/Archive.org distros
//     http://www.kristenwidman.com/blog/33/how-to-write-a-bittorrent-client-part-1/
//     https://wiki.theory.org/BitTorrentSpecification
//     http://bittorrent.org/beps/bep_0003.html
//     https://github.com/willemt/yabtorrent
//     https://github.com/jech/dht
//
// idea: when stop-block is off
// - turn autoplay=off
// - wait silently for any key/joy button to be pressed, then turn autoplay=on again
//
// z80 profiler (auto)
// -           []
// -   []      [][]
// - [][][][][][][][][][] ...
// - 4000 4800 5000 5800  ...
// z80 profiler (instrumented)
// IN TS
// OUT PROFILER+0, COLOR; OUT PROFILER+1, TS_DIFF
// profiler (instrumented, other; ticks get accumulated within a second; border is not rendered as usual)
// OUT 254, COLOR // on
// OUT 254, 0 // off
// analyzer
// https://www.youtube.com/watch?v=MPUL0LAUsck&ab_channel=theALFEST
// "Stuff that uses the keyboard" and "What wrote this pixel/attribute" is just awesome.
//

// todo (tapes)
// [ ] overlay ETA
// [ ] auto rewind
// [ ] auto-rewind at end of tape if multiload found (auto-stop detected)
// [ ] auto-insert next tape at end of tape (merge both during tzx_load! argv[1] argv[2])
// [ ] when first stop-the-tape block is reached, trim everything to the left, so first next block will be located at 0% progress bar
// [ ] trap rom loading, edge detection
// [ ] glue consecutive tzx/taps in disk
// [ ] glue: do not glue two consecutive tapes if size && hash match (both sides are same)
// [ ] glue: if tape1 does not start with a basic block, swap tapes
// [ ] prefer programs in tape with "128" string on them (barbarian 2; dragon ninja)
//     - if not found, and a "48" string is found, switch model to 48k automatically
// score128: 128 in filename + memcmp("19XY") X <= 8 Y < 5 + sizeof(tape) + memfind("in ayffe") + side b > 48k + program name "128" + filename128  -> load as 128, anything else: load as usr0
//      if single bank > 49k (navy seals), if size(tap)>128k multiload (outrun)
// test autotape with: test joeblade2,atlantis,vegasolaris,amc
// find 1bas-then-1code pairs within tapes. provide a prompt() call if there are more than 1 pair in the tape
//     then, deprecate 0x28 block

// notes about TESTS mode:
// - scans src/tests/ folder
// - creates log per test
// - 48k
// - exits automatically
// - 50% frames not drawn
// - 50% drawn in fastest mode
// @todo: tests
// - send keys via cmdline: "--keys 1,wait,wait,2"
// - send termination time "--maxidle 300"

// try
// https://github.com/anotherlin/z80emu
// https://github.com/kspalaiologos/tinyz80/
// https://github.com/jsanchezv/z80cpp/

// try
// https://damieng.com/blog/2020/05/02/pokes-for-spectrum/
// test(48): RANDOMIZE USR 46578
// test(2Aes): RANDOMIZE USR 20000

// try
// rodolfo guerra's roms: https://sites.google.com/view/rodolfoguerra
// paul farrow's zx81 roms: http://www.fruitcake.plus.com/Sinclair/Interface2/Cartridges/Interface2_RC_New_ZX81.htm

#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <ctype.h>
#include <time.h>


extern struct Tigr* app;
#define _319 (_320-1)
#define _320 (app->w)
#define _321 (_320+1)
#define _239 (_240-1)
#define _240 (app->h)
#define _241 (_240+1)

#include "3rd.h"
#include "sys.h"
#include "zx/emu.h"
#include "zx/zx.h"
#undef play // see zx/emu.h
#include "ui/zx_ui.h"
#include "gallery/zx_db.h"
#include "app/app.h"

window *app, *screen, *canvas, *ui, *dbg, *dialog; // see: backend/sys_window.h. `canvas` is what the machine draws

//#include "res/maps/maps.h" // extra gamemap infos from pavero's site



const char ** keyicons() {
    static const char *keyicons[256] = {0};
    do_once {
        static char ascii[256][2] = {0};
        for( int i = 32; i < 128; ++i ) {
            ascii[i][0] = i;
            keyicons[i] = ascii[i];
        }
        keyicons[TK_LEFT] = "⭠";//🮤";
        keyicons[TK_RIGHT] = "⭢";//🮥";
        keyicons[TK_UP] = "⭡";//🮧";
        keyicons[TK_DOWN] = "⭣";//🮦";
        keyicons[TK_TAB] = FIRE_STR; //""; //"";
        keyicons[TK_SPACE] = "□";
        keyicons[TK_RETURN] = RETURN_STR;
        // other keys:
        //    TK_PAD0=128,TK_PAD1,TK_PAD2,TK_PAD3,TK_PAD4,TK_PAD5,TK_PAD6,TK_PAD7,TK_PAD8,TK_PAD9,
        //    TK_PADMUL,TK_PADADD,TK_PADENTER,TK_PADSUB,TK_PADDOT,TK_PADDIV,
        //    TK_F1,TK_F2,TK_F3,TK_F4,TK_F5,TK_F6,TK_F7,TK_F8,TK_F9,TK_F10,TK_F11,TK_F12,
        //    TK_BACKSPACE,TK_TAB,TK_RETURN,TK_SHIFT,TK_CONTROL,TK_ALT,TK_PAUSE,TK_CAPSLOCK,
        //    TK_ESCAPE,TK_SPACE,TK_PAGEUP,TK_PAGEDN,TK_END,TK_HOME,TK_LEFT,TK_UP,TK_RIGHT,TK_DOWN,
        //    TK_INSERT,TK_DELETE,TK_LWIN,TK_RWIN,TK_NUMLOCK,TK_SCROLL,TK_LSHIFT,TK_RSHIFT,
        //    TK_LCONTROL,TK_RCONTROL,TK_LALT,TK_RALT,TK_SEMICOLON,TK_EQUALS,TK_COMMA,TK_MINUS,
        //    TK_DOT,TK_SLASH,TK_BACKTICK,TK_LSQUARE,TK_BACKSLASH,TK_RSQUARE,TK_TICK
        //    ,TK_PRINT //< @r-lyeh
    }
    return keyicons;
}


// while machine is stopped, last picture stays as it was: multicolor and border effects are not in VRAM.
// unless it is another machine by then: a save was loaded, a game was opened...
static void canvas_keep(int running) {
    static rgba *pix, pal[64]; static byte vram[6912]; static uint64_t when; static int ula;
    int now = ZX_ULAPLUS * 2 + !!ulaplus_enabled, len = canvas->w * canvas->h;
    if( running || !pix || when != ticks || ula != now || memcmp(vram, VRAM, 6912) ) {
        if( !pix ) pix = malloc(len * sizeof(rgba));
        memcpy(pix, canvas->pix, len * sizeof(rgba));
        memcpy(pal, ZXPalette, sizeof(pal)), memcpy(vram, VRAM, 6912), when = ticks, ula = now;
        return;
    }
    if( !memcmp(pal, ZXPalette, sizeof(pal)) ) { memcpy(canvas->pix, pix, len * sizeof(rgba)); return; }
    for( int i = 0, k = 0; i < len; ++i ) { // palette was changed in the menu
        if( pix[i] != pal[k] ) for( k = 0; k < 63 && pix[i] != pal[k]; ) ++k;
        canvas->pix[i].rgba = pix[i] == pal[k] ? ZXPalette[k] : pix[i];
    }
}

const char *shot_name(const char *title, const char *ext, const char *ext2) { // first free name for a picture or video, no extension. do not free()
    static char name[MAX_PATH]; char clean[128], dir[MAX_PATH - 160] = "";
    snprintf(clean, sizeof(clean), "%s", title);
    for( char *c = clean; *c; ++c ) if( strchr("<>:\"/\\|?*", *c) || (byte)*c < 32 ) *c = '-'; // not valid in filenames
    if( exe_path[0] ) { // macos bundle. working folder is a hidden one in there
        const char *user = SDL_GetUserFolder(strcmp(ext, "mp4") ? SDL_FOLDER_PICTURES : SDL_FOLDER_VIDEOS);
        if( user && strlen(user) < sizeof(dir) ) strcpy(dir, user);
    }
    for( int i = 0; i < 0x10000; ++i ) { // names used by other sessions are never overwritten
        snprintf(name, sizeof(name), "%s%s-%04x", dir, clean, i);
        if( !is_file(va("%s.%s", name, ext)) && !is_file(va("%s.%s", name, ext2)) ) break;
    }
    return name;
}

int screenshot(const char *title, Tigr *app) {
    const char *filename = shot_name(title, "png", "scr");
    FILE *png = fopen8(va("%s.png", filename), "wb");
    int ok1 = png && tigrSaveImageFile(png, app); if(png) fclose(png);
    int ok2 = writefile(va("%s.scr", filename), VRAM, 6912);

    return ok1 && ok2;
}

int szx_export(const char *title) {
    const char *filename = shot_name(title, "szx", "szx");
    FILE *fp = fopen8(va("%s.szx", filename), "wb"); int major = 0, minor = 0; sscanf(SPECTRAL, "v%d.%d", &major, &minor);
    int ok = szx_save(fp, "Spectral", major, minor); if( fp ) ok &= !fclose(fp);
    return ok;
}

int write_exe(const char *path, const void *blob, int len) {
    int ok = writefile(path, blob, len);
#ifndef _WIN32
    chmod(path, 0755); // or nobody will be able to run it
#endif
    return ok;
}

int save_config() {
    if( ZX_PLAYER ) return 1;

//  char buf[128] = {0}, *ptr = buf;
//  for(int i = 0; i < countof(ZX_PAD); ++i) if(!ZX_PAD[i]) break; else ptr += sprintf(ptr, "%02x", ZX_PAD[i]);
//  puts(buf);

    // convert absolute to relative. so they survive windows/unix cross-saves.
    if(ZX_MEDIA  && ZX_MEDIA[0] ) ZX_MEDIA  = strdup(relpath(ZX_MEDIA,cwd())); // @leak
    if(ZX_FOLDER && ZX_FOLDER[0]) ZX_FOLDER = strdup(relpath(ZX_FOLDER,cwd())); // @leak
    //if(ZX_SHADER && ZX_SHADER[0]) ZX_SHADER = strdup(relpath(ZX_SHADER,cwd())); // @leak

    sys_mkdir(".Spectral", 0777);
    int errors = 0;
    for( FILE *fp = fopen(".Spectral/Spectral.ini", "wt"); fp; fclose(fp), fp = 0 ) {
        #define INI_SAVE_NUM(opt) errors += fprintf(fp, "%s=%d\n", #opt, opt) != 2;
        #define INI_SAVE_STR(opt) errors += fprintf(fp, "%s=%s\n", #opt, opt?opt:"") != 2;
        INI_OPTIONS_NUM(INI_SAVE_NUM)
        INI_OPTIONS_STR(INI_SAVE_STR)
    }

    if( !is_file(".Spectral/Spectral.48") ) errors += writefile(".Spectral/Spectral.48", rom48, 16384) ? 0 : 1;
    if( !is_file(".Spectral/Spectral.128") ) errors += writefile(".Spectral/Spectral.128", rom128, 2*16384) ? 0 : 1;
    if( !is_file(".Spectral/Spectral.128p") ) errors += writefile(".Spectral/Spectral.128p", rompentagon128, 2*16384) ? 0 : 1;
    if( !is_file(".Spectral/Spectral.+2") ) errors += writefile(".Spectral/Spectral.+2", romplus2, 2*16384) ? 0 : 1;
    if( !is_file(".Spectral/Spectral.+3") ) errors += writefile(".Spectral/Spectral.+3", romplus341, 4*16384) ? 0 : 1;

    return !errors;
}
void parse_config(char *ini, int strings) { // text gets modified
    for( char *line = ini, *next; line && *line; line = next ) {
        next = strchr(line, '\n'); if( next ) *next++ = '\0';
        line[strcspn(line, "\r")] = '\0'; // file may come from windows
        char *val = strchr(line, '='); if( !val ) continue;
        *val++ = '\0';
        #define INI_LOAD_NUM(opt) if( strcmpi(line, #opt) == 0 ) opt = atoi(val); else
        INI_OPTIONS_NUM(INI_LOAD_NUM) {}
        #define INI_LOAD_STR(opt) if( strings && strcmpi(line, #opt) == 0 ) opt = STRDUP(val); else
        INI_OPTIONS_STR(INI_LOAD_STR) {}
    }
}
void player_config(char *ini) { // options of a standalone game. those that make no sense in there are skipped
    int model = ZX;
    parse_config(ini, 0);
    ZX = model; // game decides
    ZX_MUTE = ZX_LENSLOK = ZX_FPSCOUNTER = ZX_SHADED = ZX_LOBBY = 0;
    ZX_AUTOLOAD = 1;
    if( ZX_PALETTE < 0 || ZX_PALETTE >= ZX_PALETTE_EXTERNAL ) ZX_PALETTE = ZX_PALETTE_PLAYER; // custom one is in another file
}
int load_config() {
    int errors = 0;
    if( !ZX_PLAYER ) for( char *ini = readfile(".Spectral/Spectral.ini", NULL); ini; free(ini), ini = 0 ) {
        parse_config(ini, 1);
        ZX_PENTAGON = ZX & 1; ZX &= ~1;
    }
    if( !ZX_PLAYER ) {
        for( char *p = readfile(".Spectral/Spectral.48",   NULL); p; rom48 = p, p = NULL); // @leak
        for( char *p = readfile(".Spectral/Spectral.128",  NULL); p; rom128 = p, p = NULL); // @leak
        for( char *p = readfile(".Spectral/Spectral.128p", NULL); p; rompentagon128 = p, p = NULL); // @leak
        for( char *p = readfile(".Spectral/Spectral.+2",   NULL); p; romplus2 = p, p = NULL); // @leak
        for( char *p = readfile(".Spectral/Spectral.+3",   NULL); p; romplus341 = p, p = NULL); // @leak        
    }
    {
        int size;
        // load custom shader. revert option if file cannot be loaded or does not exist
        unsigned char *fx = readfile(".Spectral/Spectral.fx", &size);
        ZX_SHADED *= fx && size ? load_shaderbin(fx, size), free(fx), 1 : 0;
        // load custom palette. revert option if file cannot be loaded or does not exist
        {
        unsigned char *pal = readfile(".Spectral/Spectral.pal", &size);
        int ok = pal && size && pal_loadbin(pal, size); if( pal ) free(pal);
        if( ZX_PALETTE == ZX_PALETTE_EXTERNAL && !ok ) ZX_PALETTE = 0;
        }
    }
    {
        // convert relative to absolute paths
        if( exe_dir[0] && ZX_FOLDER && ZX_FOLDER[0] && !is_folder(ZX_FOLDER) ) { // macos: was relative to the bundle, in older versions
            const char *old = va("%s/%s", exe_dir, ZX_FOLDER); if( is_folder(old) ) ZX_FOLDER = strdup(old); // @leak
        }
        if(ZX_FOLDER && ZX_FOLDER[0])                       ZX_FOLDER = strdup(abspath(ZX_FOLDER)); // @leak
        if(ZX_MEDIA  && ZX_MEDIA[0] && ZX_MEDIA[0] != '#' ) ZX_MEDIA  = strdup(abspath(ZX_MEDIA)); // @leak
        //if(ZX_SHADER && ZX_SHADER[0]) ZX_SHADER = strdup(abspath(ZX_SHADER)); // @leak
    }

    // scan
    // if(!ZX_PLAYER)
    // if(ZX_FOLDER && ZX_FOLDER[0] > 32) rescan(ZX_FOLDER); // cmdkey = 'SCAN', cmdarg = ZX_FOLDER;

    return !errors;
}


static float dt;     // seconds taken by last frame
static double timer; // seconds that tape has been playing
int app_recreate(int gl);
void app_reicon() { // use icon from external file, if any
    window_replace_icons(va("%.*s.ico", (int)strlen(__argv[0])-4*!!strendi(__argv[0], ".exe"), __argv[0]));
}
int app_resize() {
    if(ui) tigrFree(ui);            ui = tigrBitmap(_320, _240);
    if(dbg) tigrFree(dbg);          dbg = tigrBitmap(_320, _240);
    if(dialog) tigrFree(dialog);    dialog = tigrBitmap(_320, _240);
    return 1;
}
static int shader_dirty; void app_apply_shader() { shader_dirty = 1; } // later. it may need another window, and menus are being drawn now
void app_apply_shader_now() {
    shader_dirty = 0;
    if( ZX_CRT > 2 && !ZX_KONAMI ) ZX_CRT = 1;
    if( ZX_SHADED ) ZX_SHADED = shader || is_file(".Spectral/Spectral.fx");
    if( ZX_SHADED && !shader ) ZX_SHADED = load_shader(".Spectral/Spectral.fx");
    int fx = ZX_SHADED ? VIDEO_FX_USER : ZX_CRT >= 3 ? VIDEO_FX_PULP : ZX_CRT == 2 ? VIDEO_FX_PALTV : ZX_CRT ? VIDEO_FX_CRT : VIDEO_FX_PLAIN;

    // user shaders need an OpenGL window
    if( video_needs(fx) == VIDEO_GL && video.api != VIDEO_GL ) app_recreate(1);

    if( !video_effect(fx, shader) ) {
        char *error = va("Cannot use this shader:\n\n%s", video.error);
        ZX_SHADED = 0;
        video_effect(ZX_CRT ? VIDEO_FX_CRT : VIDEO_FX_PLAIN, NULL);
        alert(error);
    }
}
int tv_mode() { // 0:off, 1:crt, 2:rf, 3:rf+crt, 4:external shader, 5:pal composite, 6:pulp, 7:glossy, 8:comic
    return ZX_SHADED ? 4 : ZX_CRT >= 2 ? ZX_CRT + 3 : !!ZX_RF << 1 | ZX_CRT;
}
void tv_setmode(int mode) {
    ZX_SHADED = mode == 4;
    ZX_CRT = mode >= 5 ? mode - 3 : mode < 4 ? mode & 1 : 0;
    ZX_RF = mode < 4 ? mode >> 1 : 0;
    app_apply_shader();
}
void app_plug_multiface() {
    if( multiface_active ) multiface_pageout();
    multiface_reset(1);
}
void app_browse_shader() {
    const char *file = app_loadfile(ZX_FOLDER);
    if( file && strendi(file, ".fx") ) {
        if( load_shader(file) ) {
            ZX_SHADED = 1;
            app_apply_shader();
        }
    }
}
int app_recreate(int gl) { // same window, different video driver
    int x, y, fs = window_fullscreen(), placed = SDL_GetWindowPosition(os.win, &x, &y);
    char *title = strdup(window_title(NULL));
    window_destroy(app);
    app = window_create(title, fs, gl);
    if( !app ) die("cannot create app window");
    if( placed && !fs ) SDL_SetWindowPosition(os.win, x, y);
    free(title);
    app_reicon();
    return app_resize();
}
int app_create(const char *title, int fs) {
    window_picture(_256, _192, 256 + 16*2, 192 + 16*2); // all the paper, and 2 chars of border at least
    window_zoom(ZX_SCALEUI, ZX_SCALE);

    if( !app || fs != ZX_FULLSCREEN ) {
        // force change view
        if( app ) window_destroy(app);
        app = window_create(title, fs, 0);
        if( !app ) return 0;
        app_reicon();
        app_resize();
        app_apply_shader();
    }

    return !!app;
}


// x1 Beeper (+ x3 AY1 (+ x3 AY2)) oscilloscopes
void draw_audio(Tigr *ui, int CHANNELS, float *channels[7], int count) {
    // based on code by SteveJohn (Zen emulator)
    // MIT licensed, https://github.com/stevehjohn/Zen/blob/master/LICENSE
    // see: https://www.youtube.com/watch?v=EXFngtcADc8

    static dcr_t dc[1+3+3];
    do_once
        dcr_init(&dc[0], 44100, 100.0f), // 44.1KHz samplerate, 100Hz cutoff
        dcr_init(&dc[1], 44100, 100.0f), // 44.1KHz samplerate, 100Hz cutoff
        dcr_init(&dc[2], 44100, 100.0f), // 44.1KHz samplerate, 100Hz cutoff
        dcr_init(&dc[3], 44100, 100.0f), // 44.1KHz samplerate, 100Hz cutoff
        dcr_init(&dc[4], 44100, 100.0f), // 44.1KHz samplerate, 100Hz cutoff
        dcr_init(&dc[5], 44100, 100.0f), // 44.1KHz samplerate, 100Hz cutoff
        dcr_init(&dc[6], 44100, 100.0f); // 44.1KHz samplerate, 100Hz cutoff

    unsigned white = tigrRGBA(255,255,255,32).rgba; //ui_colors[1]; //RGB(255,0,0); //ui_colors[1];
    unsigned paper = ZXPalette[ZXBorderColor];

    for( int ch = 0; ch < CHANNELS; ++ch ) {
        float *sample = channels[ch];
        dcr_t* D = &dc[ch];

#if 1
        int beginX = 0;
#else
        // find max/min sample in stream
        // display wave so max is in middle of wave
        int maxp = 0; float maxv = -1000;
        int minp = 0; float minv = 1000;
        for( int p = 0; p < count; ++p ) {
            if( sample[p] > maxv ) maxv = sample[p], maxp = p;
            if( sample[p] < minv ) minv = sample[p], minv = p;
        }
        int beginX = maxp - (maxp-minp) / 2; 
        beginX += (beginX < 0) * count;
#endif

        enum { GAIN = 4*2*2 };
        int yOff = (ch+1) * (_240 / (CHANNELS+1));
        int y0 = yOff;

        for( int x = 0; x < _320; x++ ) {
            float v = sample[(beginX + x) % count];
#if 0
            v = dcr_filter(D, v);
#endif
            int y = yOff - v * GAIN;

            if( y >= 0 && y < _240 ) {
                unsigned *dst = (unsigned *)&ui->pix[x + y * _320];
                *dst++ = white;
            }

            // draw vertical line (y0..y)
            for( int inc = y0 < y ? 1 : -1; y0 != y; y0 += inc ) {
                if( y0 >= 0 && y0 < _240 ) {
                    unsigned *dst = (unsigned *)&ui->pix[x + y0 * _320];
                    *dst++ = white;
                }
            }
        }
    }
}

// command keys: sent either physically (user) or virtually (ui)
int cmdkey;
const char *cmdarg;

const char *commands[] = {
    "♬",
    "  AY:Toggle AY core\n0:off, 1:fast, 2:accurate",
    "",
    "BOOT:Restart Game",
    "🗲",
    " CPU:Toggle Z80 speed\n0:25Hz, 1:30Hz, 2:50Hz, 3:60Hz, 4:75Hz, 5:7MHz, 6:14MHz",
    "",
    " DEV:Debugger",
    "d",
    "DEVT:Toggle DevTools",
    "",
    "FAST:Toggle FastLoad\n0:off, 1:faster loading speed",
    "",
    "FIRE:Toggle Autofire\n0:off, 1:slow, 2:fast, 3:faster",
    PLAY_STR, //PAUSE_STR,
    "GAME:Game Browser",
    "\xB",
    "GUNS:Toggle Lightgun\n0:off, 1:lightgun+gunstick",
    "i",
    "HELP:About Dialog",
    JOYSTICK_STR,
    " JOY:Toggle Joysticks\n0:off, 1:cursor, 2:kempston, 3:custom",
    "k",
    "KEYB:Toggle Keyboard Issue 2/3\n2:earlier, 3:classic keyboard",
    "L",
    "  KL:Toggle 48-BASIC input mode\nK:token based, L:letter based",
    "⭡",
    "LOAD:Load savegame",
    "\x9",
    "MICE:Toggle Mouse\n0:off, 1:kempston",
    "",
    "MODE:Toggle Model\n16, 48, 128, +2, +2A, +3, Pentagon\n",
    PLAY_STR "\b\b\b" PLAY_STR "\b\b\b",
    "NEXT:Find next tape block",
    "",
    " NMI:Magic button (NMI)",
    "",
    "PAD0:Gamepad bindings",
    "",
    " PAL:Toggle Palette\n0:own, ...:others",
    SNAP_STR,
    " PIC:Screenshot",
    PLAY_STR,
    "PLAY:Play Tape",
    "+",
    "POLR:Toggle Tape Polarity",
    "\xf\b\b\b\xf\b\b\b",
    "PREV:Find previous tape block",
    "R",
    " REC:VideoREC\nRecords session to mp4 file",
    "🯇",
    " RUN:Toggle Run-Ahead\n0:off, 1:reduced input latency, 2:improved input latency",
    "⭣",
    "SAVE:Save Game",
    FOLDER_STR,
    "SCAN:Scan local folder",
    "■",
    "STOP:Stop Tape",
    "T",
    "TENG:Translate game menu\n0:off, 1:poke game menu into English",
    "",
    "TURB:Toggle TurboROM\n0:off, 1:TurboROM .tap loader",
    "▒",
    "  TV:Toggle TV mode\n0:off, 1:crt, 2:rf, 3:rf+crt, 4:.fx shader, 5:pal composite",
    "U",
    " ULA:Toggle ULAplus\n0:off, 1:on, 2:on+ultrawide",
    "",
    "WIPE:Clear Medias",
    DISK_STR, // add new commands here: positions are saved in .ini file
    "FLIP:Flip disk/tape side",
    TAPE_STR,
    "TLST:Tape contents",
    PACMAN_STR,
    "CHAT:Lobby",
    "i",
    "INST:Instructions",
    "+",
    "MAPS:Map",
    PLAY_STR,
    "TAPE:Play or stop tape",
    FOLDER_STR,
    "INSE:Insert another tape or disk, without a reset",
    DISK_STR,
    "SAVS:Save and load menu",
    "♬",
    "MUTE:Toggle sound\n0:on, 1:off",
    "♬",
    "BEEP:Toggle beeper\n0:off, 1:on",
    "♬",
    "FCPU:Toggle faster Z80\n0:3.5MHz, 1:7MHz, 2:14MHz",
//  "X",
//  "POKE:",
};

int vk_find( int vk ) {
    union { struct { uint8_t d,c,b,a; }; unsigned u; } x; x.u = bswap32(vk);
    x.a += ' ' * !x.a;
    x.b += ' ' * !x.b;
    x.c += ' ' * !x.c;
    x.d += ' ' * !x.d;

    for( int j = 0; j < countof(commands); ++j ) {
        if( memcmp(commands[j], &x.d, 4) == 0 ) {
            return j;
        }
    }
    return -1;
}

void titlebar(const char *filename);
#include "app/menu.h"
#include "app/menu_games.h"

void input() {
    // pc gamepads
    gamepad(0);

    // pc keyboard
    readkeys();
    char* keys = keyboard();
    os.recreated = ZX_RECREATED ? 1 + (browser || num_options) : 0;

    // zx keyboard+joysticks
    ZXKeyboardClear();
    ZXJoysticksClear();

    // zx clipboard
    if(nextkey>0) ZXKey((nextkey&255)-1),nextkey=nextkey>>8;

    if( menu_pad_listening ) return; // menu is waiting for a key

    // zx joysticks: autofire
    static byte frameJ[5] = {0};
    for( int i = 0; i < 5; ++i ) {
    int *A = &ZX_JOYSTICKS_AUTOFIRE_BUTTON[i]; *A = 0;
    /**/ if(ZX_JOYSTICKS_AUTOFIRE[i] == 1) *A |= 1*!!(++frameJ[i] & 0x08);
    else if(ZX_JOYSTICKS_AUTOFIRE[i] == 2) *A |= 1*!!(++frameJ[i] & 0x04);
    else if(ZX_JOYSTICKS_AUTOFIRE[i] == 3) *A |= 1*!!(++frameJ[i] & 0x02);
    }

    // zx mouse: autofire
    static byte frameM = 0;
    ZX_MOUSE_AUTOFIRE_BUTTON = 0;
    /**/ if(ZX_MOUSE_AUTOFIRE == 1) ZX_MOUSE_AUTOFIRE_BUTTON |= 2*!!(++frameM & 0x08);
    else if(ZX_MOUSE_AUTOFIRE == 2) ZX_MOUSE_AUTOFIRE_BUTTON |= 2*!!(++frameM & 0x04);
    else if(ZX_MOUSE_AUTOFIRE == 3) ZX_MOUSE_AUTOFIRE_BUTTON |= 2*!!(++frameM & 0x02);

    // pc keyboard as zx joystick #0
    if( ZX_JOYSTICKS[0] )
    {
    int G=0;
    int L=keys[TK_LEFT], R=keys[TK_RIGHT], U=keys[TK_UP], D=keys[TK_DOWN], F=keys[TK_TAB], A = ZX_JOYSTICKS_AUTOFIRE_BUTTON[G], T = 0;
    ZXJoysticks(G,U,D,L,R,F ^ (F && ZX_JOYSTICKS_AUTOFIRE[G] ? A : 0));
    }

    // pc gamepads as zx joysticks 1-4
    unsigned has_pad = 0;
    for(int i = 0; i < 4; ++i) {
        // zx gamepad id
        int G = i+1;
        if( ZX_JOYSTICKS[G] == 0 ) continue;

        //
        const unsigned pad = gamepad3(G, ZX_JOYSTICKS_DEADZONE[G][0]/100.f, ZX_JOYSTICKS_DEADZONE[G][1]/100.f);
        has_pad |= pad;
        if( !pad || (G == 1 && menu.pad_wait) ) continue; // buttons that were used in the menu

        // set joystick inputs
        //int L = pad&1, R = pad&2, U = pad&4, D = pad&8, F = !!(pad&16), 
        int L = 0, R = 0, U = 0, D = 0, F = 0;
        int A = ZX_JOYSTICKS_AUTOFIRE_BUTTON[G];

        // custom gamepad mappings
        enum { hit = 2 }; // use bitmask that works differently than any of tigr backends: win,osx,linux
        for( int b = 0; b < 16; ++b ) {
            int bit = 1 << b;
            if( pad & bit ) {
                int vk = ZX_GAMEPAD_NOW[G][b];
                if( !vk ) continue;
                /**/ if( vk == TK_LEFT )  L |= 1;
                else if( vk == TK_RIGHT ) R |= 1;
                else if( vk == TK_UP )    U |= 1;
                else if( vk == TK_DOWN )  D |= 1;
                else if( vk == TK_TAB )   F |= 1;
                keys[vk] |= hit;
            }
        }

        ZXJoysticks(G,!!U,!!D,!!L,!!R,F ^ (F && ZX_JOYSTICKS_AUTOFIRE[G] ? A : 0));
    }

    if( !ZX_DEVTOOLS ) {

        // keyboard
        #define KEYS(k) \
            k(0)k(1)k(2)k(3)k(4)k(5)k(6)k(7)k(8)k(9)\
            k(A)k(B)k(C)k(D)k(E)k(F)k(G)k(H)k(I)k(J)\
            k(K)k(L)k(M)k(N)k(O)k(P)k(Q)k(R)k(S)k(T)\
            k(U)k(V)k(W)k(X)k(Y)k(Z)
        #define K(x) if(keys[ 0[#x] ]) ZXKey(ZX_##x);

        int recreated = 0; for( int k = ZX_0; k <= ZX_SYMB; ++k ) if( os.zx[k] ) ZXKey(k), recreated = 1;
        if( recreated ) {} else // real keys: nothing to guess

#if 1 // ZX_USE_HOST_KEYBOARD
        if( PC(cpu) < 0x4000 && is_basic_mode() ) {
            int chr = 0;

            // read clipboard (slowly)
            if( app_clipboard ) {
                static char *utf8 = 0;
                if( !utf8 ) utf8 = app_clipboard;

                static byte delay = 0; delay = (delay+1) & 7; if(!delay)
                while( !chr && *utf8 ) // bypass bad encodings
                    utf8 = (char *)extract_utf32(utf8, &chr), utf8 += !chr;

                if( !*utf8 )
                    free(app_clipboard), app_clipboard = 0, utf8 = 0;
            }
            
            // read keyboard
            if( !chr ) {
                chr = key_char(0);
            }

            // special keys
            if( !chr ) {
                if(keys[TK_SPACE])       ZXKey(ZX_SPACE);
                if(keys[TK_RETURN])      ZXKey(ZX_ENTER);

                //if(keys[TK_ESCAPE])    ZXKey(ZX_SHIFT), ZXKey(ZX_1);
                if(keys[TK_BACKSPACE])   ZXKey(ZX_SHIFT), ZXKey(ZX_0);
                if(keys[TK_CAPSLOCK])    ZXKey(ZX_SHIFT), ZXKey(ZX_2);
                if(keys[TK_SHIFT])       ZXKey(ZX_SHIFT);
                if(keys[TK_CONTROL] && !keys[TK_ALT] ) { // CTRL only, no ALTGR
                    // emulate old zx keyboard with ctrl key
                    // ctrl-1 would edit line, ctrl-2 caps, ctrl-5678 cursor, ctrl-0 backspace, etc
                    // ctrl-p would send quotes, ctrl-j (-), ctrl-k (+), ctrl-l (=), etc.
                    int number = 0;
                    for( int i = 0; i <= 9; ++i )
                        if(keys['0'+i]) ZXKey(ZX_SHIFT), ZXKey(ZX_0+i), number = 1;
                    if( !number ) { ZXKey(ZX_SYMB); KEYS(K); }
                }
                else
                if( has_pad ) {
                    KEYS(K); // for gamepads
                }
            }
            // patch unicode 8220/8221(“”) as \"
            if( chr >= 8220 && chr <= 8221 ) chr = '\"';
            // regular chars
            if( chr ) for( const char *sym = "0123456789abcdefghijklmnopqrstuvwxyz " ifdef(win32, "\n", "\r"), *peek = strchr(sym, chr); peek; peek = 0, chr = 0) {
                ZXKey(ZX_0 + (peek - sym));
            }
            if( chr ) for( const char *sym = "ABCDEFGHIJKLMNOPQRSTUVWXYZ", *peek = strchr(sym, chr); peek; peek = 0, chr = 0) {
                ZXKey(ZX_SHIFT), ZXKey(ZX_A + (peek - sym));
            }
            if( chr ) for( const char *sym = "_!@#$%&'()a*?defg^i-+=.,;\"q<s>u/w$y:", *peek = strchr(sym, chr); peek && !isalpha(*peek); peek = 0, chr = 0) {
                ZXKey(ZX_SYMB), ZXKey(ZX_0 + (peek - sym));
            }
            if( chr ) for( const char *sym = "`bc\\e{}hijklmno\xa9qrst]vwx[z", *peek = strchr(sym, chr); peek && !isalpha(*peek); peek = 0, chr = 0) {
                WRITE8(0x5C41, 1); // MODE, E cursor
                ZXKey(ZX_SYMB), ZXKey(ZX_A + (peek - sym));
            }
        }
        else
#endif
        {
            KEYS(K);
            if(keys[TK_SPACE])       ZXKey(ZX_SPACE);
            if(keys[TK_BACKSPACE])   ZXKey(ZX_SHIFT), ZXKey(ZX_0);
            if(keys[TK_RETURN])      ZXKey(ZX_ENTER);
            if(keys[TK_SHIFT])       ZXKey(ZX_SHIFT);
            if(keys[TK_CONTROL])     ZXKey(ZX_SYMB);
        }
    }

    // z80_opdone() returns 0 indefinitely while z80 is in halt state, often seen during BASIC sessions.
    // hack: force a benign keypress when user wants to close window; so z80_opdone() returns 1 hopefully.
    if( 0 && window_closed() ) {
        static int flip = 0; if( flip ^= 1 ) ZXKey(ZX_SHIFT);
    }

    // prepare command keys

    #define KEYBINDING(N) \
    if( !num_options && !ZX_PLAYER && !key_held(TK_ALT) ) { \
        if( key_longpress( TK_F##N) ) menu.key = N, menu_push(PG_KEY), longpress = N; \
        else if( key_released( TK_F##N) ) { \
            if( longpress == N ) longpress = 0; \
            else if( menu_page() == PG_KEYS ) menu.sel[PG_KEYS] = N-1; \
            else if( N == 2 && menu_page() == PG_GAMES && games_.tab == TAB_FILES ) games_rename(); \
            else if( ZX_FN[N] ) menu.hotkey = cmdkey = ZX_FN[N]; \
            else menu.key = N, menu_push(PG_KEY); \
        } \
    }
    static int longpress = 0; // key that opened its own page, instead of doing whatever it does

    KEYBINDING( 1);
    KEYBINDING( 2);
    KEYBINDING( 3);
    KEYBINDING( 4);
    KEYBINDING( 5);
    KEYBINDING( 6);
    KEYBINDING( 7);
    KEYBINDING( 8);
    KEYBINDING( 9);
    KEYBINDING(10);
    KEYBINDING(11);
    KEYBINDING(12);
}




void titlebar(const char *filename) {
    filename = filename ? filename : "";
    const char *basename = strrchr(filename, '/'); basename += !!basename;
    const char *basename_= strrchr(filename,'\\'); basename_+= !!basename_; if(basename_ > basename) basename = basename_;
    const char *title = basename ? basename : filename;
    const char *models[] = { [1]="16",[3]="48",[8]="128",[9]="P128",[12]="+2",[13]="+2A",[18]="+3" };
    const char *titlebar = ZX_PLAYER ? __argv[0] : va("Spectral%s %s%s%s", DEV ? " DEV" : "", models[(ZX/16)|ZX_PENTAGON], title[0] ? " - " : "", title);
    window_title(titlebar);

    if( ZX_TITLE != title )
    (free(ZX_TITLE), ZX_TITLE = strdup(title));
}

#include "app/menu_tape.h"
#include "app/menu_saves.h"
#include "app/lobby_ui.h"
#include "app/menu_pages.h"
#include "app/mcp.h"

void app_on_hearts(unsigned id, int hearts) { // tell community. only while connected to lobby
    if( lobby.state != LOBBY_ON ) return;
    zxdb z = zxdb_search(va("#%u", id), 0);
    lobby_love(id, hearts, z.tok && z.ids[2] ? z.ids[2] : "");
    if( z.tok ) zxdb_free(z);
}
int app_find_media(const char *id, uint64_t hash) { // guest needs same tape/disk than host: get it from same place
    char media[80]; snprintf(media, sizeof(media), "%s", id); if( strchr(media, '@') ) *strchr(media, '@') = 0;
    if( strspn(media, "#0123456789") != strlen(media) ) return 0;
    if( !load(media, 0) ) return 0;
    if( ZX_MEDIA ) free(ZX_MEDIA); ZX_MEDIA = strdup(media);
    if( ZXDB.ids[0] ) titlebar(ZXDB.ids[2]);
    return netgame_media_hash() == hash;
}

void logo(void) {
    cputs("");
    cputs("\3 \3 \3 \3 \3 \3 \3 \3 \2 \2 \2 \2 \2 \2 \2 \2 \2 \2 \2 \2 \2 \2 \2 \2 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \1 \1 \1 \1 \1█");
    cputs("\3█\3▀\3▀\3▀\3▀\3▀\2▀\2▀\2▀\2▀\2 \2█\2▀\2▀\2▀\2▀\2▀\2▀\2▀\2▀\2█\2 \6█\6▀\6▀\6▀\6▀\6▀\6▀\6▀\6▀\6▀\6 \6█\6▀\4▀\4▀\4▀\4▀\4▀\4▀\4▀\4▀\4 \4▀\4▀\4▀\4▀\4█\4▀\4▀\4▀\4▀\5▀\5 \5█\5▀\5▀\5▀\5▀\5▀\5▀\5▀\5▀\5▀\5 \5▀\5▀\5▀\5▀\5▀\1▀\1▀\1▀\1▀\1█\1 \1█");
    cputs("\3▀\3▀\3▀\3▀\2▀\2▀\2▀\2▀\2▀\2█\2 \2█\2 \2 \2 \2 \2 \2 \2 \2 \6█\6 \6█\6▀\6▀\6▀\6▀\6▀\6▀\6▀\6▀\6▀\6 \4█\4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4█\4 \4 \5 \5 \5 \5 \5█\5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5█\5▀\5▀\1▀\1▀\1▀\1▀\1▀\1▀\1█\1 \1█");
    cputs("\3▀\3▀\2▀\2▀\2▀\2▀\2▀\2▀\2▀\2▀\2 \2█\2▀\2▀\2▀\2▀\2▀\2▀\6▀\6▀\6▀\6 \6▀\6▀\6▀\6▀\6▀\6▀\6▀\6▀\6▀\4▀\4 \4▀\4▀\4▀\4▀\4▀\4▀\4▀\4▀\4▀\4▀\4 \4 \4 \4 \4 \5▀\5 \5 \5 \5 \5 \5 \5▀\5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5▀\1▀\1▀\1▀\1▀\1▀\1▀\1▀\1▀\1▀\1 \1▀" "\007 " SPECTRAL);
    cputs("\3 \2 \2 \2 \2 \2 \2 \2 \2 \2 \2 \2█\2 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \6 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \4 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \5 \1 \1 \1 \1 \1 \1 \1 \1 \1 \1 \1" ANSI_RESET);

    // works on win, lin, osx. wont work on lubuntu/lxterminal, though.
    //cputs("\3┏\2┓\2 \6 \6 \6 \4 \4 \4 \5 \5 \5 \1┓");
    //cputs("\2┗\2┓\6┏\6┓\6┏\4┓\4┏\4╋\5┏\5┓\5┏\1┓\1┃");
    //cputs("\2┗\6┛\6┣\6┛\4┗\4 \4┗\5┗\5┛\5 \1┗\1┻\1┗" "\007" SPECTRAL);
    //cputs("\6 \6 \4┛\4 \4 \4 \5 \5 \5 \1 \1 \1 \1 " ANSI_RESET);

    //puts("┌┐          ┐");
    //puts("└┐┌┐┌┐┌┼┌┐┌┐│");
    //puts("└┘├┘└ └└┘ └┴└");
    //puts("  ┘          ");
    //puts("┏┐          ┐");
    //puts("└┐┏┐┏┐┏┼┏┐┏┐┃");
    //puts("└┛├┛└ └└┛ └┻└");
    //puts("  ┛          ");
    //puts("┏┓          ┓");
    //puts("┗┓┏┓┏┓┏╋┏┓┏┓┃");
    //puts("┗┛┣┛┗ ┗┗┛ ┗┻┗");
    //puts("  ┛          ");
}

int alive = 1;

#if defined _WIN32 && defined NDEBUG && NDEBUG > 0
int WinMain (HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nShowCmd) {
    if( !mcp_begin() ) {
        //NOTE: these calls are the closest i'm aware you can get to /SUBSYSTEM:CONSOLE
        //      in a gui program while cleanly handling existing consoles (cmd.exe),
        //      pipes (ninja) and no console (VS/RemedyBG; double-clicking the game).
        //      the other option is to compile with /SUBSYSTEM:CONSOLE and call FreeConsole()
        //      if no console is needed but it is amateur to flash a console for a second
        if (!AttachConsole(ATTACH_PARENT_PROCESS) && GetLastError() != ERROR_ACCESS_DENIED) assert(AllocConsole());
        printf("\n"); //print >= 1 byte to distinguish empty stdout from a redirected stdout (fgetpos() position <= 0)
        fpos_t pos = {0};
        if (fgetpos(stdout, &pos) != 0 || pos <= 0) {
            assert(freopen("CONIN$" , "r", stdin ));
            assert(freopen("CONOUT$", "w", stderr));
            assert(freopen("CONOUT$", "w", stdout));
        }
    }
#else
int main() {
    mcp_begin();
#endif

#ifdef _WIN32 // file dialogs require this
    HRESULT lHResult = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
#endif

    host_init();
    cache_on_hearts = app_on_hearts;
    netgame_find_media = app_find_media;

    // install icon hooks for any upcoming window or modal creation
    window_override_icons();

    // nag
    int nag = ifdef(DEV, 1, 0) || strstri(SPECTRAL, "wip");
    if( nag && !headless )
        if(!getenv("COMPUTERNAME") || strcmpi(getenv("COMPUTERNAME"), "DESKTOP-GPTNFKB"))
            alert("Spectral " SPECTRAL "\nThis is a private beta.");

    // convert relative paths
    for( int i = 1; i < __argc; ++i ) {
        if( __argv[i][0] != '-' ) {
            char full[MAX_PATH] = {0};
            realpath(__argv[i], full);
            __argv[i] = strdup(full); // @leak
        }
    }

    // initialize tests
    printer = stdout;
#if TESTS
    {
        if( __argc <= 1 ) die("error: no test file provided");
        printer = fopen(va("%s.txt", __argv[1]), "wt"); //"a+t");
        if(!printer) die("cant open file for logging");

        ZX_FASTCPU = 1;
    }
#endif

    // relocate to exedir
    cwdexe();
    // normalize argv[0] extension
#ifdef _WIN32
    __argv[0] = strdup(va("%s%s", __argv[0], strendi(__argv[0], ".exe") ? "" : ".exe" ));
#endif
    // normalize argv[0] path
    if( strrchr(__argv[0], '/') ) __argv[0] = strdup(va("%s", strrchr(__argv[0], '/')+1));
    if( strrchr(__argv[0],'\\') ) __argv[0] = strdup(va("%s", strrchr(__argv[0],'\\')+1));

    // init external zxdb (high priority)
    zxdb_init("Spectral.db");

    // init embedded zxdb (medium priority)
    // also change app behavior to ZX_PLAYER if embedded games are detected.
    char *player_ini = NULL;
    if( !ZX_PLAYER )
    {
        int embedlen; char *embed;
        for( unsigned id = 0; (embed = embedded(id, &embedlen)); ++id ) {
            if(!memcmp(embed + 0000, "\x1f\x8b\x08",3))
            if(!memcmp(embed + 0x0A, "Spectral.db",11)) {
                //tinyARC4(embed + 72, embed + 72, embedlen - 72, "FuckM$Defender");
                zxdb_initmem(embed, embedlen);
                continue;
            }
            if(!memcmp(embed + 0000, "Rar!",4))
            if(!memcmp(embed + 0x38, "Spectral.db",11)) {
                //tinyARC4(embed + 72, embed + 72, embedlen - 72, "FuckM$Defender");
                zxdb_initmem(embed, embedlen);
                continue;
            }
            if( embedlen ) ZX_PLAYER |= 1;
            if( embedlen > 6 && !memcmp(embed, "ZXINI\n", 6) ) player_ini = STRDUP(embed + 6);
        }
    }

    // init embedded zxdb as resource (low priority)
    #if _WIN32
    if( !ZX_PLAYER )
    {
        HMODULE hModule = NULL;
        HRSRC resourceInfo = FindResourceA(hModule, "ZXDBData", "CUSTOMDATA");
        if (resourceInfo) {
            HGLOBAL resource = LoadResource(hModule, resourceInfo);
            if (resource) {
                DWORD resourceSize = SizeofResource(hModule, resourceInfo);
                zxdb_initmem(resource, resourceSize);
            }
        }
    }
    #endif

    if( headless ) return mcp_main();

    // import config
    if(!ZX_PLAYER)
    load_config();
    menu_fn_init();
    ifdef(win32, if(GetConsoleWindow()) ZX_CONSOLE=1);

    // fixed settings on zxplayer builds
    if( ZX_PLAYER ) {
        ZX_HORACE = 0;
        ZX_PALETTE = ZX_PALETTE_PLAYER; // vivid
        ZX_CONSOLE = 0;
        ZX_ULAPLUS = 0; // no ula+
        ZX_RF = ZX_CRT = 0;
        ZX_SHADED = 0;
        // options that user had when the game was made. then, those in a .ini file next to it
        if( player_ini ) player_config(player_ini);
        char *ini = readfile(va("%.*s.ini", (int)strlen(__argv[0])-4*!!strendi(__argv[0], ".exe"), __argv[0]), NULL);
        if( ini ) player_config(ini), free(ini);
        int rf = !!strstri(__argv[0], "-rf"), crt = !!strstri(__argv[0], "-crt");
        const char *pal = strstri(__argv[0], "-pal"); if( pal && (pal[4] == '.' || pal[4] == '-' || !pal[4]) ) crt = 2; // but not -palace
        if( rf || crt ) ZX_RF = rf, ZX_CRT = crt; // name wins
    }

    // console and logo
    loggers(ZX_CONSOLE);

    // prepare title based on argv[0]
    char *apptitle = va("%s", __argv[0]);
    while( strrchr(apptitle,'\\') ) apptitle = strrchr(apptitle,'\\') + 1;
    while( strrchr(apptitle, '/') ) apptitle = strrchr(apptitle, '/') + 1;
    if( strrchr(apptitle, '.') ) *strrchr(apptitle, '.') = '\0';
    apptitle = va("%s%s", apptitle, DEV ? " DEV" : "");

    // main app and bitmap layers
    if( !app_create(apptitle,ZX_FULLSCREEN) ) die("cannot create app window");
    canvas = tigrBitmap(_256, _192);

    // disable win key
    // disable nag window after holding shift for 8s (windows)
    // ensure this is called after win32 handles are created
    enable_os_keys(0);

    // must be as close to frame() as possible
    audio_init();

    // zx
    boot(ZX|ZX_PENTAGON/*128*/, 0);

    // load embedded games (if any)
    {
        int embedlen; const char *embed;
        for( unsigned id = 0; (embed = embedded(id, &embedlen)); ++id ) {
            // skip spectral.db.gz
            if(!memcmp(embed + 0000, "\x1f\x8b\x08",3))
            if(!memcmp(embed + 0x0A, "Spectral.db",11))
                continue;
            // skip spectral.db.rar
            if(!memcmp(embed + 0000, "Rar!",4))
            if(!memcmp(embed + 0x38, "Spectral.db",11))
                continue;
            // skip options
            if( embedlen > 6 && !memcmp(embed, "ZXINI\n", 6) )
                continue;
            int hint4 =
                strstr(__argv[0], "48") ? 48 :
                strstr(__argv[0], "128") ? 128 :
                guess_v1(embed, embedlen);
            if( hint4 ) {
                ZX = hint4 & ~1;
                ZX_PENTAGON = hint4 & 1;
                boot(ZX|ZX_PENTAGON, 0);
            }
            loadbin(embed, embedlen, 1);
        }
    }

    // zxplayer does not load/save state
    if(!ZX_PLAYER)
    {
        titlebar(ZX_RESUME ? ZX_TITLE : NULL);
        if( !ZX_RESUME && ZX_MEDIA ) free(ZX_MEDIA), ZX_MEDIA = 0; // it belongs to last session

        if(ZX_RESUME)
        {
            int seekpos = 0;
            int shaded = ZX_SHADED;

            // restore media: almost same than reload(ZX);
            if( ZX_MEDIA ) {
                char *at = strrchr(ZX_MEDIA, '@'); if(at) *at = 0, seekpos = atoi(at+1);
                if( !load(ZX_MEDIA, ZX)) {} // @fixme: emit warning
            }

            // import state; do not clear medias we just loaded 3 lines ago
            FILE *sav = fopen(".Spectral/Spectral.sav","rb"); if( !sav ) sav = fopen("Spectral.sav","rb"); // older versions left it there
            for( FILE *state = sav; state; fclose(state), state = 0) {
                RZX_reset(); // media could be a replay. play from where it was
                if( import_state(state, 0|KEEP_MEDIA) ) import_disciple(state);
            }

            tape_seeki(seekpos);

            ZX_SHADED = shaded;
        }
    }

    // refresh postfx + user shader too
    app_apply_shader();

    // main loop
    do {

        // flush
        if( window_closed() )
            break;
        window_update();

        // force pause when blurred
        static int paused = 0;
        int running = tape_playing() || window_focused() || lobby.gstate != GAME_NONE;
        static int paused_player = 0; if( ZX_PLAYER ) paused_player ^= key_down(TK_ESCAPE);
        if( ZX_PLAYER ) running = !paused_player;
        paused = (paused + 1) * !running;
#if DEV
        ifdef(win32, paused *= !IsDebuggerPresent());
#endif
        if( (ZX_PLAYER|ZX_PAUSE) && paused ) {
            if( paused > 1 ) {
                ifdef(win32, Sleep(500), sys_sleep(500));
            } else {
                tigrClear(app, tigrRGBA(0,0,0,0));
                for( TPixel *ix = screen->pix, *ixend = ix+screen->w*screen->h; ix < ixend; ++ix ) {
                    ix->rgba = ( ix->rgba & 0x00f8f8f8 ) >> 3 | 0xff000000;
                }
                ui_monospaced = 1;
                ui_print(app, (_320-12*8)/2, _240/2, ui_colors, "- P A U S E -" );
            }
            continue;
        }

        if( shader_dirty ) app_apply_shader_now();

        // parameters for shaders. we use parameters[0] to track time
        float bloom = ZX_BLOOM/100.; bloom = bloom * bloom + 1;
        os.params.parameters[0] = ticks / (69888 * 50.);
        os.params.parameters[1] = -mouse_offsets()[0];
        os.params.parameters[2] = -mouse_offsets()[1];
        os.params.parameters2[0] = bloom;
        os.params.parameters2[1] = ZX_BLUR/100.;
        os.params.parameters2[3] = ZX_CRT - 2; // kind of paper

        key_read();
        ui_frame_begin();
        lobby_playing(ZXDB.ids[0] ? ZXDB.ids[0] : "", ZXDB.ids[0] ? ZXDB.ids[2] : ""); // local files are not told to anybody
        lobby_update();
        input();

        // monitor connected gamepads
        static int prev_gamepads = 0;
        int num_gamepads = 0;
        num_gamepads += !!gamepad(1);
        num_gamepads += !!gamepad(2);
        num_gamepads += !!gamepad(3);
        num_gamepads += !!gamepad(4);
        do_once prev_gamepads = num_gamepads;
        if( num_gamepads  > prev_gamepads && !ZX_PLAYER ) menu_tell(va("Gamepad %d is here. Set it up in ESC, Controls.", num_gamepads));
        if( num_gamepads != prev_gamepads ) prev_gamepads = (ZX_PLAYERNUM = num_gamepads);

        // ESC, or START button: open the menu, or go back. see also: menu_input()
        int padesc = key_trigger(PADVK_ST) && !menu.pad_wait && (browser || ZX_GAMEPAD_NOW[1][15] == TK_ESCAPE || !ZX_GAMEPAD_NOW[1][15]);
        int escape = (key_trigger(TK_ESCAPE) || padesc) && !ZX_PLAYER;
        static int rmb = 0; int cancel = rmb && !mouse().rb; rmb = mouse().rb;
        if( num_options ) { // messages
            if( escape || cancel || key_trigger(TK_RETURN) || key_trigger(PADVK_A) || key_trigger(PADVK_B) ) ui_dialog_new(NULL), window_keys_clear();
        }
        else if( menu_pad_listening ) { if( escape ) menu.press = 1, menu_back(); }
        else if( escape ) { if( browser ) menu_escape(); else if( menu_fetch_cancel() ) menu_tell("Cancelled."); else menu_open(PG_ROOT); }

        // fast forward. "loading" mode is on only while a loader reads the tape, or while bytes come from disk. see: frame_new()
        int fast_forward = ZX_FASTCPU || (ZX_PLAYER ? 0 : key_held(TK_RSHIFT));
        #define MEDIA_BUSY_() (ZX_FASTTAPE && ((tape_busy() && tape_peek() != 'o') || disk_busy()))
        int media_accelerated = fast_forward || MEDIA_BUSY_();

        if( browser ) media_accelerated = 0;
        int together = lobby_playing_together(); // both machines have to run at same speed
        if( together ) media_accelerated = 0;

        // z80, ula, audio, etc
        // static int frame = 0; ++frame;
        int do_sim = browser ? 0 : 1;
        int do_drawmode = 1; // no render (<0), full frame (0), scanlines (1)
        int do_flashbit = media_accelerated ? 0 : 1;
        int do_runahead = media_accelerated || rzx.mode == RZX_PLAYBACK ? 0 : ZX_RUNAHEAD;

#if TESTS
        // be fast. 50% frames not drawn. the other 50% are drawn in the fastest mode
        static byte even = 0; ++even;
        do_drawmode = even & 1; 

        // monitor test for completion
        static byte check_tests = 0;
        if( !check_tests++ )
        {
            static unsigned prev = 0;
            static unsigned stalled = 0;

            struct stat st;
            if( fstat(fileno(printer), &st) == 0 ) {
                if( prev == st.st_size ) ++stalled;
                else prev = st.st_size, stalled = 0;
            }

            // finish test after being idle for 15,000,000 frames
            if( stalled >= (50*300000/256) ) {
                fprintf(printer, "Quitting test because of inactivity.\n");
                exit(0);
            }
        }
#endif

        if( !together ) {
        if( ZX_TURBOROM )
        rom_patch_turbo();
        rom_patch_klmode(PC(cpu));
        }
        //printf("%X\n",PC(cpu));

        static byte counter = 0; // flip flash every 16 frames @ 50hz
        if( !((++counter) & 15) ) if(do_flashbit) ZXFlashFlag ^= 1;


#if 0 // needed for outlines, attrib clash removal and/or to highlight vram changes
static char VRAM0[6912];
static unsigned *r0, *r1;
r0 = realloc(r0, _256 * _192 * 4);
r1 = realloc(r1, _256 * _192 * 4);
int cond = key_pressed('X'); static int counter_ = 0; cond |= counter_++ < 10;
if(cond)
memcpy(VRAM0, VRAM, 6912),
memcpy(r0, canvas->pix, _256*_192*4);
#endif


        // emulate
        zx_fb = (rgba*)canvas->pix;
        pads_frame();
        host_input(browser);
        int burst = 0; // frames that nobody sees

if( together ) {
        do_audio = 1;
        lobby_frame(browser || num_options);
} else if( do_runahead == 0 ) {
        // full throttle: run as many frames as possible, and draw just the last one. screens are not that fast.
        // loaders are checked in every frame: game may be ready
        if( media_accelerated && do_sim && !ZX_PLAYER )
        for( uint64_t until = time_ns() + 12000000; time_ns() < until && nextkey <= 0; ++burst ) {
            if( !fast_forward && !MEDIA_BUSY_() ) break;
            do_audio = 0;
            frame(-1, 1);
            if( ZX_TURBOROM ) rom_patch_turbo();
            rom_patch_klmode(PC(cpu));
        }

        do_audio = 1;
        frame(do_drawmode, do_sim); //media_accelerated ? (frame%50?0:1) : 1 );
} else {
        // runahead:
        // - https://near.sh/articles/input/run-ahead 
        // - https://web.archive.org/web/20200322151707/https://byuu.net/input/run-ahead
        // https://www.youtube.com/watch?v=_qys9sdzJKI 
        // https://docs.libretro.com/guides/runahead/

        do_audio = 0;
        int do_video = -1;

        frame(do_video, do_sim);

        quicksave(10);

        if( do_runahead > 1 )
           frame(do_video, do_sim); // repeat for 2-frame runaheads, ...
        // frame(do_video, do_sim); // repeat for 3-frame runaheads, ...
        // frame(do_video, do_sim); // repeat for 4-frame runaheads, etc.

        do_audio = 1;
        do_video = do_drawmode;
        frame(do_video, do_sim); // final frame does video+audio

        quickload(10);
}
        canvas_keep(do_sim);
        if( !do_sim ) audio_idle();

        // tv look
        if( do_drawmode > 0 ) {
            video_grain(canvas, ZX_GRAIN);
            int odd = rzx.mode == RZX_PLAYBACK ? rzxp.frames & 1 : !((beam.frames + beam_is_last(&beam)) & 1); // either way is fine: it depends on when a real one was switched on
            video_pal_signal(ZX >= 128 && !ZX_PENTAGON ? 1 : 2, odd);
            int after = video_pal_rf(ZX_RF, _32,_24); // PAL needs a clean picture
            video_rf(canvas, ZX_RF && !after, _32,_24, _32+256,_24+192, ZX_FASTCPU ? 2 : 32);
        }


#if 0 // DEV_HIGHLIGHT_VRAM_CHANGES
    unsigned changed = memcmp(VRAM0, VRAM, 6912);
    if( changed ) {

        static byte *bit2;
        {
            bit2 = realloc(bit2, _256*_192);
            memset(bit2,0,_256*_192);

            // isolate moving objects: subtract frame1-frame0
            for( int y = 0; y < 192; ++y ) {
                byte *pixels0=VRAM0+SCANLINE(y);
                byte *pixels1=VRAM +SCANLINE(y);

                int offs = _32 + (y+_24) * _256;
                for( int x = 0; x < 32; ++x, offs += 8 ) {
                    int mask = pixels0[x] ^ pixels1[x];
                    bit2[offs+0] = (mask & 0x80) >> 7;
                    bit2[offs+1] = (mask & 0x40) >> 6;
                    bit2[offs+2] = (mask & 0x20) >> 5;
                    bit2[offs+3] = (mask & 0x10) >> 4;
                    bit2[offs+4] = (mask & 0x08) >> 3;
                    bit2[offs+5] = (mask & 0x04) >> 2;
                    bit2[offs+6] = (mask & 0x02) >> 1;
                    bit2[offs+7] = (mask & 0x01) >> 0;
                }
            }

#if 1
            // dilate > outline > floodfill > erode
            byte *dilated = s2o_dilate((byte*)bit2, _256, _192);
            byte *outlined = s2o_outline(dilated, _256, _192);

            if(0) // visualize
            for( int i = 0; i < _192 * _240; ++i)
                if( outlined[i] ) canvas->pix[i].rgba = ZXPalette[1];

            s2o_floodfill(outlined, _256, _192);
            byte *eroded = s2o_erode(outlined, _256, _192);

            free(dilated);
            free(outlined);
            // free(eroded);

            free(bit2);
            bit2 = eroded;
#else
            bit2 = fill_closed_outline_shapes(bit2, _256, _192);
            //byte *bit3 = s2o_safe_dilate_interior_white(bit2, _256, _192);
            byte *bit3 = s2o_morph_close_white(bit2, _256, _192);
            bit3 = fill_enclosed_black_regions(bit3, _256, _192);
            free(bit2);
            bit2 = bit3;
#endif

            if(key_held('V')) // disabled
                memset(bit2,1,_256*_192);

            int scale = 4; if(key_pressed('C')) scale = 1;
            if(0) // visualize
            for( int y = 0; y < _192/scale; ++y )
            for( int x = 0; x < _256/scale; ++x ) {
                int i = x*scale + (y*scale) * _256;
                canvas->pix[x+((_192-_192/scale)+y)*_256].rgba = bit2[i] ? ~0u : RGB(0,0,0);
            }
        }

#if 0
        for( int y = 0; y < 192; ++y ) {
            byte *attribs0=VRAM0+6144+((y&0xF8)<<2);
            byte *attribs1=VRAM +6144+((y&0xF8)<<2);

            int idx = _32+(y+_24)*_256;

            for( int x = 0; x < 32; ++x ) {
                if( attribs0[x] == attribs1[x] ) continue;
                int i = idx + x * 8;
                if( !bit2[  i] ) canvas->pix[i].rgba = r0[i];
                if( !bit2[++i] ) canvas->pix[i].rgba = r0[i];
                if( !bit2[++i] ) canvas->pix[i].rgba = r0[i];
                if( !bit2[++i] ) canvas->pix[i].rgba = r0[i];
                if( !bit2[++i] ) canvas->pix[i].rgba = r0[i];
                if( !bit2[++i] ) canvas->pix[i].rgba = r0[i];
                if( !bit2[++i] ) canvas->pix[i].rgba = r0[i];
                if( !bit2[++i] ) canvas->pix[i].rgba = r0[i];
            }
        }
#else
        int idx = _32 + _24 * _256, next = _32 * 2;
        for( int y = 0; y < 192; ++y, idx += next ) {
            for( int end = idx+256; idx < end; ++idx ) {
                if( !bit2[idx] )
                canvas->pix[idx].rgba = r0[idx];
            }
        }
#endif
    }
#endif

        // @todo: optimize me
        if( ui->w != app->w || ui->h != app->h ) app_resize(); // window may have changed
        tigrClear(app, tigrRGBA(0,0,0,0));
        tigrClear(screen, tigrRGB(0,0,0));
        int look = menu.looking; // these ones need a good look at the picture
        int dimmed = browser && ((menu.next && look == menu_page()) || (look != PG_PICTURE && look != PG_COLOURS && look != PG_EDITOR && !(lobby_playing_together() && look == PG_ROOT)));
        static float dim = 0; dim = !browser ? 0 : dim * 0.7f + 144 * !!dimmed * 0.3f;
        tigrClear(ui, tigrRGBA(0,0,0,(int)(dim + 0.5f)));
        if( browser ) host_mouse_captured = 0; // mouse belongs to the menu

        // blit zx layer (canvas) to the picture
        {
            // center
            int w = screen->w, h = screen->h;
            int x = canvas->w < w ? (w - canvas->w) / 2 : -(canvas->w - w) / 2;
            int y = canvas->h < h ? (h - canvas->h) / 2 : -(canvas->h - h) / 2;
            // blit
            tigrBlit(screen, canvas, x,y, 0,0,_256,_192);
            // adjust mouse coords for next frame
            mouse_offsets()[0] = -x;
            mouse_offsets()[1] = -y;
            // ultrawide ula: for every paper scanline, repeat leftmost/rightmost pixels to infinity
            if( ZX_ULAPLUS >= 2 ) {
                if( x > 0 )
                for( int sc = 0; sc < (0+_192); ++sc)
                    if( (sc+y) >= 0 && (sc+y) < h )
                    memset32(&screen->pix[0+(y+sc)*w], *(rgba*)&canvas->pix[0+sc*_256], x),
                    memset32(&screen->pix[x+_256+(y+sc)*w], *(rgba*)&canvas->pix[_256-1+sc*_256], w-x-_256);
                // truncate last line since it is unlikely to be a full width line in any zx model
                if( y > 0 )
                for( int sc = _192-1; sc < (0+_192); ++sc)
                    if( (sc+y) >= 0 && (sc+y) < h )
                    memset32(&screen->pix[0+(y+sc)*w], *(rgba*)&canvas->pix[0+sc*_256], w);
            }
        }

        // file that was chosen in the menu
        const char* game = menu_open_file; menu_open_file = NULL;
        if( game ) {
            bool insert_next_disk_or_tape = false;
            if( ZX_TITLE && strcmp(game, ZX_TITLE) ) insert_next_disk_or_tape = are_sequential_urls(game, ZX_TITLE);

            load_should_clear = insert_next_disk_or_tape || strendi(game, ".pok") ? 0 : 1;
            if( load(game, menu_open_model) ) { // model: 0 to auto-detect
                if( !strendi(game, ".pok") ) {
                    titlebar(game);
                    free(ZX_MEDIA), ZX_MEDIA = strdup(game);
                    menu_loaded(games_file_title(game));
                }
            }
            else menu_tell("Cannot read that file.");
        }

        // measure time & frame lock (~50 fps)
        int max_speed = browser || together ? 0 : media_accelerated || !ZX_FPSMUL || ZX_FASTCPU || key_held(TK_RSHIFT); // max speed if media_accelerated or no fps lock
        audio_speed( browser || together || max_speed ? 1 : ZX_FPSMUL/100.0 );
        if( max_speed ) {
            dt = window_delta();
            // constant time flashing when loading accelerated tapes (every 16 frames @ 50hz)
            static float accum = 0; accum += dt;
            if( accum >= 0.32f ) accum = 0, ZXFlashFlag ^= 1;
        } else {
            // accurate (beware of CPU usage)
            ifdef(win32, timeBeginPeriod(1));

            float target = (together ? 1.0 : ZX_FPSMUL/100.0) * ZX_FREQ / ZX_TS; // 48:50.08, 128:50.02, pentagon:48.83
            if( !together ) target *= audio_pace(); // or sound would be cut from time to time

            // be nice to os
            sys_sleep(ZX_FPSMUL > 120 ? 1 : 5);
            // complete with shortest sleeps (yields) until we hit target fps
            dt = window_delta();
            for( float target_fps = 1.f/(target+!target); dt < target_fps; ) {
                sys_yield();
                dt += window_delta();
            }

            ifdef(win32, timeEndPeriod(1));
        }

        // zxplayer quits loop early, so...
        // it wont be drawing UI
        // it wont be drawing game browser
        // it wont be processing cmdline/FN-keys commands
        // it wont be processing drag 'n drops
        if( ZX_PLAYER ) {
            continue;
        }

        // calc fps
        static int frames = 0; frames += 1 + burst;
        static double time_now = 0; time_now += dt;
        if( time_now >= 1 ) { ZX_FPS = frames / time_now; time_now = frames = 0; /* printf("%5.2ffps\n", ZX_FPS); */ }

        // tape timer
        if(tape_playing()) timer += dt;

        static char dev_status[256] = "";
        for( dev_status[0] = 0; (DEV || ZX_DEBUG) && !browser && !dev_status[0]; ) {
            // renders per second
            static int rps_;
            static char screen_[6912];
            rps_ += !!memcmp(screen_, VRAM, 6912); memcpy(screen_, VRAM, 6912);
            static float taken_;
            if( (taken_ += dt) >= 1 ) taken_ -= (int)taken_, ZX_RPS = rps_, rps_ = 0;

            char *ptr = dev_status;
            ptr += sprintf(ptr, "%02d/", (int)ZX_RPS);
            ptr += sprintf(ptr, "%5.2ffps%s%3d\f\f\f\fmem%s%d%d%d%d ", ZX_FPS, do_runahead ? "!":"", ZX, rom_patches ? "!":"", GET_MAPPED_ROMBANK(), (page128&8?7:5), 2, page128&7);
            ptr += sprintf(ptr, "      "); // leave blank space for chat icon
            ptr += sprintf(ptr, "%02X%c%02X %04X ", page128, page128&32?'!':' ', page2a, PC(cpu));

            for( int i = 0; i < voices_max; ++i )
            ptr += sprintf(ptr, "%x", (int)voice[i].count > 15 ? 15 : voice[i].count );

            ptr += sprintf(ptr, " %c%c%d %dHz ", "  +-"[tape_inserted()*2+tape_level()], toupper(tape_peek()), mic_on, disk_busy() ? 1 : tape_hz);
            ptr += sprintf(ptr, "\n%dm%02ds ", (unsigned)(timer) / 60, (unsigned)(timer) % 60);
        }

        if(!browser)
        mouse_cursor(ZX_GUNSTICK ? 4 : 1);

        if(ZX_PALETTE_PREVIEW) {
            if(draw_palette(app, ZXPalettes[ZX_PALETTE] /*ZXPalette*/, 2+ZXPaletteNames[ZX_PALETTE % countof(ZXPaletteNames)]))
                palette_use(ZX_PALETTE, 1);
            if(draw_palettes(app))
                {}
        }

        // rec before/after UI,
        int rec(Tigr*);
        int gui(const char *);
        gui(dev_status);

        // running program draws its own pointer: hide ours
        if( host_mouse_captured && !browser && !num_options && mouse().cursor == 1 ) mouse_cursor(0);
        rec(ZX_PRINTUI && (cmdkey == 'PIC2' || cmdkey == 'REC2' || record_enabled()) ? window_shot() : canvas);

        #define LOAD(ZX,file) if(file) do { \
                if( !load(file,ZX) ) { \
                    if( is_folder(file) ) cmdkey = 'SCAN', cmdarg = file; \
                    else alert(va("cannot open '%s' file\n", file)); \
                } else if( !strendi(file,".pok") && !strendi(file,".fx") && !pal_is_file(file) ) titlebar(file), (free(ZX_MEDIA), ZX_MEDIA = strdup(file)), menu_loaded(games_file_title(file)); \
            } while(0)

        // parse drag 'n drops. reload if needed
        for( char **list = window_dropped(); list; list = 0)
        for( int i = 0; list[i]; ++i ) {
        	while( strchr("\r\n", list[i][strlen(list[i])-1]) ) list[i][strlen(list[i])-1] = '\0';
            #if TESTS
            LOAD(48,list[i]);
            #else
            LOAD(00,list[i]);
            #endif
        }

        // parse cmdline. reload if needed
        do_once {
            int showhelp = flag("-h") || flag("--help") || flag("-v") || flag("--version");
            if( showhelp ) {
                FILE *fp = fopen("README.txt", "wt");
                if( fp ) {
                    fprintf(fp, "Spectral " SPECTRAL "\n");
                    fprintf(fp, "https://github.com/r-lyeh/Spectral\n\n");

                    fprintf(fp, "%s [options] [file]\n", __argv[0]);
                    for( int j = 1; j < countof(commands); j += 2 ) {
                        char cmd[128] = {0}, info[128] = {0}, values[128] = {0};
                        sscanf(commands[j], "%[^:] %[^\n]\n %[^\n]", cmd, info, values);
                        char header[16]; snprintf(header, 16, "%s%s", cmd + strspn(cmd," "), values[0] ? "=X" : "" );
                        if( values[0] )
                        fprintf(fp, "  --%-6s  %s (%s)\n", header, info+1, values);
                        else
                        fprintf(fp, "  --%-6s  %s\n", header, info+1);
                    }
                    fclose(fp);
                }
                char *txt = readfile("README.txt", 0);
                puts(txt);
                alert(txt);
                free(txt);
            }

            // files/folders first
            for( int i = 1; i < __argc; ++i ) {
                if( __argv[i][0] != '-' ) {
                    #if TESTS
                    LOAD(48,list[i]);
                    #else
                    LOAD(00,__argv[i]);
                    #endif
                }
            }
            // @fixme: more than 1 arg
            // @fixme: do not save args to ini
            // options next
            for( int i = 1; i < __argc; ++i ) {
                if( __argv[i][0] == '-' ) {
                    char cmd[128]; snprintf(cmd, 128, "%s", __argv[i]);
                    if( strchr(cmd, '=') ) *strchr(cmd, '=') = '\0';

                    cmdarg = flag(cmd);
                    if( !cmdarg ) continue;

                    char *p = cmd + strspn(cmd, "-");
                    int cmdlen = strlen(p);
                    if( cmdlen > 0 ) cmdkey = toupper(p[0]);
                    if( cmdlen > 1 ) cmdkey = toupper(p[1]) | (cmdkey << 8);
                    if( cmdlen > 2 ) cmdkey = toupper(p[2]) | (cmdkey << 8);
                    if( cmdlen > 3 ) cmdkey = toupper(p[3]) | (cmdkey << 8);
                    if( cmdlen > 4 ) continue;
                }
            }
        }

        // user needs to know about this one key. there are no menus until then
        do_once menu.hint_until = time_ns() + 8000000000ull;

        // joffa ui
        do_once {
            time_t t = time(0);
            struct tm *tm = localtime(&t);
            int mm = tm->tm_mon+1, dd = tm->tm_mday;
            if( mm == 02 && dd == 01 ) ui_mirror_bak = 1;
        }

        // clear command
        int cmdkey_ = cmdkey; cmdkey = 0;
        const char *cmdarg_ = cmdarg; cmdarg = 0;

        // parse commands
        ZX_FULLSCREEN = window_fullscreen(); // update var in case user pressed ALT+ENTER, or in some other external way
        if( cmdkey_ && lobby_command(cmdkey_, cmdarg_) ) cmdkey_ = 0;
        switch(cmdkey_) { default: 
            #if DEV
            if(cmdkey_) hexdump(&cmdkey_, sizeof(cmdkey_));
            if(cmdkey_) alert(va("command not found `%08x`", cmdkey_));
            #endif
            break; case 'SETG': ZX_BLUR = 50;
                                ZX_GRAIN = 0;
                                ZX_ULAPLUS = 2;
                                palette_use(ZX_PALETTE = 0, ZX_BLOOM = 1);
                                ZX_PALETTE_PREVIEW = 0;
                                ZX_SHADED = 0;
                                ZX_RF = 1;
                                ZX_CRT = 1;
                                app_apply_shader();
                                ZX_SCALE = ZX_SCALEUI = 0;
                                if( app_create(window_title(NULL), 0) ) ZX_FULLSCREEN = 0;

            break; case 'GAME':  games_.fresh = 1, menu_toggle(PG_GAMES);
            break; case 'FPS':   ZX_FPSCOUNTER ^= 1; // toggle speed counter
            break; case 'MAX':   ZX_FASTCPU ^= 1; // toggle fast-forward cpu

            break; case 'QUIT':  alive = 0;
            break; case 'PLAY':  tape_play(1); ZX_AUTOSTOP = 0; ZX_AUTOPLAY = 0; // tape_play(!tape_playing()); /*if(!tape_inserted()) browser ^= 1; else tape_play(!tape_playing());*/ // open browser if start_tape is requested but no tape has been ever inserted
            break; case 'PREV':  tape_step(-1);
            break; case 'NEXT':  tape_step(+1);
            break; case 'TSEL':  if( cmdarg_ ) tape_select(atoi(cmdarg_)); // cue tape to given block
            break; case 'TLST':  menu_toggle(PG_TAPE);
            break; case 'SAVS':  menu_toggle(PG_SAVES);
            break; case 'INSE':  menu_insert();
            break; case 'INST':  menu_show(FETCH_TEXT);
            break; case 'MAPS':  menu_show(FETCH_MAP);
            break; case 'TAPE':  if( tape_playing() ) tape_stop(); else tape_play(1); ZX_AUTOPLAY = ZX_AUTOSTOP = 0;
            break; case 'TAUT':  ZX_AUTOPLAY ^= 1; ZX_AUTOSTOP = ZX_AUTOPLAY;
            break; case 'FLIP':  if( !media_flip() ) menu_tell(tape_loaded() || disk_inserted() ? "No other side found. ie, Game (Side B).dsk" : "There is nothing to turn over."); else if( !menu.hotkey ) menu_tell(va("Side %s", media_side_name() ? media_side_name() : "?"));
            break; case 'STOP':  tape_stop();  ZX_AUTOPLAY = 0; ZX_AUTOSTOP = 0;
            break; case 'EJEC':  tape_reset();

                eject(1);
                titlebar( ZX_MEDIA );

            break; case 'FAST':  ZX_FASTTAPE ^= 1;

            break; case  'RF':  ZX_RF = !ZX_RF; if(cmdarg_) ZX_RF  = (ZX_RF  * (cmdarg_[0] == '^')) ^ atoi(cmdarg_ + !isdigit(cmdarg_[0]));
            break; case 'CRT':  ZX_CRT = !ZX_CRT; if(cmdarg_) ZX_CRT = (ZX_CRT * (cmdarg_[0] == '^')) ^ atoi(cmdarg_ + !isdigit(cmdarg_[0])); ZX_CRT %= 6; ZX_SHADED = 0; app_apply_shader();
            break; case  'TV':  { int mode = tv_mode(); do mode = (mode + 1) % 9; while( (mode == 4 && !shader) || (mode > 5 && !ZX_KONAMI) ); if(cmdarg_) mode = atoi(cmdarg_) % 9; tv_setmode(mode); }
            break; case 'SHAD': app_browse_shader();

            break; case 'FULL': { int mode = cmdarg_ ? atoi(cmdarg_) : (ZX_FULLSCREEN ^ 1);
                                if( app_create(window_title(NULL), mode) ) ZX_FULLSCREEN = mode; }

            break; case 'ZOOM': ZX_SCALE   = cmdarg_ ? atoi(cmdarg_) : (ZX_SCALE + 1) % 9;   window_zoom(ZX_SCALEUI, ZX_SCALE);
                               if( !cmdarg_ && ZX_SCALE > os.scale_pic ) window_zoom(ZX_SCALEUI, ZX_SCALE = 0); // larger ones do not fit: start again
            break; case 'ZOMU': ZX_SCALEUI = cmdarg_ ? atoi(cmdarg_) : (ZX_SCALEUI + 1) % 9; window_zoom(ZX_SCALEUI, ZX_SCALE);
                               if( !cmdarg_ && ZX_SCALEUI > os.scale ) window_zoom(ZX_SCALEUI = 0, ZX_SCALE);

            break; case 'SAVE':   save_game();
            break; case 'LOAD':   saves_all = 0, saves_sync(), save_load(0);

            break; case 'PIC':  cmdkey = 'PIC2', ZX_PRINTUI = (ZX_SHOTS >> 1 & 1) ^ (!!key_pressed( TK_SHIFT)); // resend screenshot cmd
            break; case 'PIC_': cmdkey = 'PIC2', ZX_PRINTUI = 1 ^ (!!key_pressed( TK_SHIFT)); // resend screenshot cmd
            break; case 'PIC2':
            break; case 'SZX':  menu_tell(szx_export(menu_media_title()) ? "Saved for other emulators." : "Cannot write it.");
            break; case 'REC':  cmdkey = 'REC2', ZX_PRINTUI = (ZX_SHOTS >> 1 & 1) ^ (!!key_pressed( TK_SHIFT)); // resend recording cmd
            break; case 'REC_': cmdkey = 'REC2', ZX_PRINTUI = 1 ^ (!!key_pressed( TK_SHIFT)); // resend recording cmd
            break; case 'REC2':

            break; case 'TURB':  ZX_TURBOROM ^= 1; if(tape_inserted()) boot(ZX|ZX_PENTAGON, 0|KEEP_MEDIA), reload(ZX|ZX_PENTAGON, 1); // toggle turborom and reload
            break; case 'CLIP':  if( !app_clipboard ) app_clipboard = window_clipboard();
            break; case 'POKE':  pok_apply(cmdarg_);

            break; case 'ROM': // select a different rom
            {
                int model = cmdarg_ ? atoi(cmdarg_) : (ZX/16)|ZX_PENTAGON;

                int romlen;
                const char *rom = app_loadfile(ZX_FOLDER); if(rom) rom = readfile(rom, &romlen);
                const void *roms[] = { [1]=rom48, [3]=rom48, [8]=rom128, [9]=rompentagon128, [12]=romplus2, [13]=romplus341, [18]=romplus341 };
                const void *baks[] = { [1]=rom48_bak, [3]=rom48_bak, [8]=rom128_bak, [9]=rompentagon128_bak, [12]=romplus2_bak, [13]=romplus341_bak, [18]=romplus341_bak };
                const int   lens[] = { [1]=1*16384, [3]=1*16384, [8]=2*16384, [9]=2*16384, [12]=2*16384, [13]=4*16384, [18]=4*16384 };
                const char *exts[] = { [1]="48",[3]="48",[8]="128",[9]="128p",[12]="+2",[13]="+3",[18]="+3" };

                unlink(va(".Spectral/Spectral.%s", exts[model]));
                memcpy((void*)roms[model], baks[model], lens[model]);

                if( rom && romlen == lens[model] ) { // select
                    memcpy((void*)roms[model], rom, romlen);
                    writefile(va(".Spectral/Spectral.%s", exts[model]), roms[model], lens[model]);
                }

                if(rom) free((void*)rom);

                rom_restore();
                cmdkey = 'BOOT';
            }

            break; case 'BOOT':  cheats_forget(); reset(0|KEEP_MEDIA); if(cmdarg_ && atoi(cmdarg_)) reload(ZX|ZX_PENTAGON, 1);

                if(rom[0x03] == 0x76) boot(ZX|ZX_PENTAGON, 0); // also wipe media on DI+HALT case (our .scr viewer) // @todo: verify
                if(rom[0x38] == 0xFB) boot(ZX|ZX_PENTAGON, 0); // wipe on EI case (our .ay player)

            break; case 'NMI':  zx_nmi(); RZX_reset();

                if(rom[0x03] == 0x76) boot(ZX|ZX_PENTAGON, 0); // also wipe media on DI+HALT case (our .scr viewer) // @todo: verify
                if(rom[0x38] == 0xFB) boot(ZX|ZX_PENTAGON, 0); // wipe on EI case (our .ay player)

            break; case 'BASI': eject(1); ZXDB = zxdb_free(ZXDB); if(ZX_TITLE) free(ZX_TITLE), ZX_TITLE = 0; cheats_forget(); boot(ZX|ZX_PENTAGON, 0); titlebar("");
            break; case 'WIPE':

            #if ZX_CUSTOM_ROMS
                // restore original roms if they were replaced
                rom48 = rom48_bak;
                rom128 = rom128_bak;
                romplus2 = romplus2_bak;
                romplus341 = romplus341_bak;
                rompentagon128 = rompentagon128_bak;
            #endif

                int wipe_media = cmdarg ? atoi(cmdarg) : 1;
                if( wipe_media ) {

                    reset(0);

                    ZXDB = zxdb_free(ZXDB); if(ZX_MEDIA) (free(ZX_MEDIA), ZX_MEDIA = 0); if(ZX_TITLE) (free(ZX_TITLE), ZX_TITLE = 0); titlebar(""); // clear media    KEEP_MEDIA/*|QUICK_RESET*/);

                    if(rom[0x03] == 0x76) boot(ZX|ZX_PENTAGON, 0); // also wipe media on DI+HALT case (our .scr viewer) // @todo: verify
                    if(rom[0x38] == 0xFB) boot(ZX|ZX_PENTAGON, 0); // wipe on EI case (our .ay player)

                } else {

                    reset(0|KEEP_MEDIA), reload(ZX|ZX_PENTAGON, 1); // reset without touching medias. redo turbo data if needed

                }
            
            break; case 'MODE': {
                // cycle
                static int models[] = { 16, 48, 128, 200, 210, 300, 128|1 };
                static int find = 0;
                while(models[find] != (ZX | ZX_PENTAGON))
                find = (find + 1) % countof(models);
                find = (find + 1) % countof(models);
                int model = models[find];

                // override model if arg supplied
                if(cmdarg_) model = atoi(cmdarg_);

                // toggle model and reload
                ZX = model & 0x1FE;
                ZX_PENTAGON = model & 1;

                boot(ZX|ZX_PENTAGON, 0|KEEP_MEDIA), reload(ZX|ZX_PENTAGON, 1); // toggle model and reload last media

                // hack: force model if something went wrong. @fixme: investigate why
                if( ZX == 128 ) if( model & 1 ) if(!ZX_PENTAGON) ZX_PENTAGON = 1, rom_restore();

                titlebar(ZX_TITLE); // refresh titlebar to reflect new model
            }
            // cycle many settings
            break; case 'AY':    { const int table[] = { 1,2,0,0 }; ZX_AY = table[ZX_AY]; if(cmdarg_) ZX_AY=atoi(cmdarg_); }
            break; case 'WAVE':  ZX_WAVES ^= 1;                                   if(cmdarg_) ZX_WAVES=atoi(cmdarg_);
            break; case 'BEEP':  ZX_BEEPER ^= 1;                                  if(cmdarg_) ZX_BEEPER=atoi(cmdarg_);
            break; case 'FCPU':  ZX_FASTZ80 = (ZX_FASTZ80 + 1) % 4;                if(cmdarg_) ZX_FASTZ80=atoi(cmdarg_) % 4;
            break; case 'MUTE':  ZX_MUTE ^= 1;                                    if(cmdarg_) ZX_MUTE=atoi(cmdarg_);
            break; case 'LENS':  ZX_LENSLOK ^= 1;                                 if(cmdarg_) ZX_LENSLOK=atoi(cmdarg_);
            break; case 'BLUR':  ZX_BLUR = (ZX_BLUR+10)%100;                      if(cmdarg_) ZX_BLUR=atoi(cmdarg_)%100;
            break; case 'BLUM':  ZX_BLOOM = (ZX_BLOOM+10)%100;                    if(cmdarg_) ZX_BLOOM=atoi(cmdarg_)%100;
            break; case 'GRAI':  ZX_GRAIN = (ZX_GRAIN+10)%100;                    if(cmdarg_) ZX_GRAIN=atoi(cmdarg_)%100;
            break; case 'MAKE':  { 

            const char *pathgame = cmdarg_ ? cmdarg_ : app_loadfile(ZX_FOLDER);

            if( pathgame ) {
                int gamelen;
                unsigned char *game = readfile(pathgame, &gamelen);
                if( !game ) ui_alert("<\2Oops!\7\n\nCannot read input file");

                int exelen;
                unsigned char *exe = readfile(exefile(), &exelen);
                if( !exe ) ui_alert("<\2Oops!\7\n\nCannot read Spectral executable");

                if( game && gamelen && exe && exelen ) {
 
                    char watermark[] = SPECTRAL_EMBED_WATERMARK;
                    watermark[0] -= 32;

                    // current options go next. see: player_config()
                    pads_swap(pathgame); save_config(); pads_swap(pathgame); // with its own gamepad buttons
                    int inilen; char *ini = readfile(".Spectral/Spectral.ini", &inilen);
                    save_config();

                    exe = realloc(exe, exelen + 16 + gamelen + 1 + 16 + 6 + inilen); // may @leak
                    if( exe ) {
                        memcpy(exe+exelen, watermark, 16);
                        memcpy(exe+exelen+16, game, gamelen);
                        if( ini ) { // there is a byte in between files. see: embedded()
                            unsigned char *at = exe+exelen+16+gamelen;
                            *at = 0, memcpy(at+1, watermark, 16), memcpy(at+17, "ZXINI\n", 6), memcpy(at+23, ini, inilen);
                            gamelen += 23 + inilen;
                        }
                    }
                    if( ini ) free(ini);

                    const char *ext = ifdef(win32, "exe", ifdef(linux, "linux", "mac"));
                    const char *pathexe = va("%s.%s", pathgame, ext);
                    if( exe && write_exe(pathexe, exe, exelen + 16 + gamelen) ) {
                        const char *base = basename(pathexe);
                        ui_alert(va("<\4Success\n\n\5%s\7 saved." ifdef(win32, " Place any\n\5%.*s.ico\7 file next to it,\noptionally.", "%.*s"), base, ifdef(win32, strlen(base)-4, 0), ifdef(win32, base, "")));
                        write_exe(va("%s-CRT.%s", pathgame, ext), exe, exelen + 16 + gamelen);
                        write_exe(va("%s-CRT-RF.%s", pathgame, ext), exe, exelen + 16 + gamelen);
                        write_exe(va("%s-RF.%s", pathgame, ext), exe, exelen + 16 + gamelen);
                        write_exe(va("%s-PAL.%s", pathgame, ext), exe, exelen + 16 + gamelen);
                        write_exe(va("%s-PAL-RF.%s", pathgame, ext), exe, exelen + 16 + gamelen);
                    }
                    else {
                        ui_alert("<\2Oops!\7\n\nCannot create output executable.");
                    }

                }

                if(exe)  free(exe);
                if(game) free(game);
            }}

            break; case 'PALB':  { const char *file = app_loadfile(ZX_FOLDER); if( file && pal_is_file(file) ) if( pal_load(file) ) palette_use(ZX_PALETTE = countof(ZXPalettes) - 1, 1), menu_page() == PG_COLOURS ? (void)0 : menu_push(PG_COLOURS); }
            break; case 'PAL':   do ZX_PALETTE = (ZX_PALETTE+1)%countof(ZXPalettes); while(!ZXPalettes[ZX_PALETTE][1]); if(cmdarg_) ZX_PALETTE=atoi(cmdarg_);    palette_use(ZX_PALETTE, 1);
            break; case 'PALP':  ZX_PALETTE_PREVIEW ^= 1;                         if(cmdarg_) ZX_PALETTE_PREVIEW=(ZX_PALETTE_PREVIEW * (cmdarg_[0] == '^')) ^ atoi(cmdarg_ + !isdigit(cmdarg_[0]));
            break; case 'MICE':  ZX_MOUSE = (ZX_MOUSE+1)%3;                       if(cmdarg_) ZX_MOUSE=atoi(cmdarg_);      if(ZX_GUNSTICK) ZX_JOYSTICKS[0] = 0; // cycle mouse/guns
            break; case 'ULA':   ZX_ULAPLUS = (ZX_ULAPLUS+1)%3;                   if(cmdarg_) ZX_ULAPLUS=atoi(cmdarg_);    // cycle ulaplus
            break; case 'RUN':   ZX_RUNAHEAD = (ZX_RUNAHEAD+1)%3;                 if(cmdarg_) ZX_RUNAHEAD=atoi(cmdarg_);   // cycle runahead mode
            break; case 'DEV':   ZX_DEBUG ^= 1;                                   if(cmdarg_) ZX_DEBUG=atoi(cmdarg_);
            break; case 'KL':    ZX_KLMODE ^= 1;                                  if(cmdarg_) ZX_KLMODE=atoi(cmdarg_);     ZX_KLMODE_PATCH_NEEDED = 1;
            break; case 'TENG':  ZX_AUTOLOCALE ^=1;                               if(cmdarg_) ZX_AUTOLOCALE=atoi(cmdarg_); if(ZX_AUTOLOCALE) translate(mem, 0x4000*16, 'en');
            menu_tell(ZX_AUTOLOCALE ? "Patched. Play, then go to its main menu." : "Only new games will be in their language.");
            // break; case 'POLR':  mic_low ^= 64;                                if(cmdarg_) mic_low=atoi(cmdarg_);
            break; case 'KEYB':  issue2 ^= 1;                                     if(cmdarg_) issue2=atoi(cmdarg_)==2;
#if 0
                                    int do_reset = tape_playing() && q.debug && !strchr("uol", q.debug);
                                    if( do_reset ) {
                                        load(ZX_MEDIA,ZX);
                                    }
#endif
            break; case 'CPU':   { const float table[] = { [50]=60,[60]=100,[100]=120,[120]=150,[150]=200,[200]=400,[400]=50 };
                                 ZX_FPSMUL = table[(int)(ZX_FPSMUL)]; if(cmdarg_) ZX_FPSMUL=atoi(cmdarg_); }

            break; case 'HELP':  menu_toggle(PG_ABOUT);

            break; case 'SCAN': {
                                    const char *f = cmdarg_ && cmdarg_[0] ? cmdarg_ : app_selectfolder("Select games folder", ZX_FOLDER);
                                    if( f ) games_scan(f), games_go(TAB_FILES, 0, ""), menu_push(PG_GAMES);
                                }

            break; case 'DEVT': ZX_DEVTOOLS ^= 1;

            break; case 'LINK': visit(cmdarg_);

            break; case 'F01':case 'F02':case 'F03':case 'F04':case 'F05':case 'F06':case 'F07':case 'F08':case 'F09':case 'F0:':case 'F0;':case 'F0<':
                                menu.key = cmdkey_ - 'F00', menu_push(PG_KEY);

            break; case 'LIST': // versions of a game. cmdarg in "#ID" format
                                if( cmdarg_ && cmdarg_[0] ) menu_game_set(va("%d", atoi(cmdarg_ + (cmdarg_[0] == '#')))), menu_push(PG_VERSIONS);

            break; case 'ZXDB': {

                // @fixme: make a char *zxdb_v2_url(id); util func instead
                if( ZX == 300 ) {
                    char *prev = va("%s", ZX_MEDIA); if(strchr(prev,'@')) *strchr(prev,'@') = 0;
                    int insert_next_disk_or_tape = are_sequential_urls(zxdb_url2(prev), zxdb_url2(cmdarg_));

                    load_should_clear = insert_next_disk_or_tape ? 0 : 1;
                }

                // eject();
                int model = menu_model; menu_model = 0;
                if( load(cmdarg_, model) ) {
                	if( ZX_MEDIA != cmdarg_ )
                    (free(ZX_MEDIA), ZX_MEDIA = strdup(cmdarg_));
                    // update titlebar
                    if( ZXDB.ids[0] )
                        titlebar( ZXDB.ids[2] );
                    // small addendum for tape files that require a separate rom download
                    /**/ if( !strcmp(cmdarg_,"#4424") ) cmdarg_ = "#4424#10"; // shadow of the unicorn
                    else cmdarg_ = 0;
                    // load roms
                    if( cmdarg_ ) {
                        int len; char *bank = zxdb_download2(cmdarg_, &len);
                        zxdb_unpack2(&bank, &len);
                        if( bank && len && len < 65536 ) memcpy(rom, bank, len);
                        if( bank ) free(bank);
                        ZX_KLMODE = 0, ZX_TURBOROM = 0; // avoid further patches
                        zx_cpu_jump(0);
                    }
                    menu_loaded(ZXDB.ids[0] ? ZXDB.ids[2] : ZX_MEDIA);
                } else {
                    // show error dialog
                    menu_tell("Cannot get it. Distribution denied?");
                }
            }

            break; case 'PAL0': // colours page, or a given palette
                                if( cmdarg_ && cmdarg_[0] ) palette_use(ZX_PALETTE = atoi(cmdarg_) % countof(ZXPalettes), 1); else menu_toggle(PG_COLOURS);
            break; case 'JOY0': menu_toggle(PG_CONTROLS);
            break; case 'PAD0': menu_toggle(PG_PAD);
            break; case 'FIRE': { int fire = (ZX_JOYSTICKS_AUTOFIRE[0] + 1) & 3;     if(cmdarg_) fire = atoi(cmdarg_) & 3; for( int k = 0; k < 5; ++k ) ZX_JOYSTICKS_AUTOFIRE[k] = fire; }
            break; case 'GUNS': ZX_MOUSE = ZX_GUNSTICK ? 1 : 2;                   if(cmdarg_) ZX_MOUSE = atoi(cmdarg_) ? 2 : 1;  if(ZX_GUNSTICK) ZX_JOYSTICKS[0] = 0;

            break; case 'HOR2': // toggle horace (port2) @todo
            break; case 'HOR1': // toggle horace (port1)
            ZX_HORACE ^= 1; if( cmdarg_ ) ZX_HORACE = atoi(cmdarg_);

            break; case 'JOY': // "=N": set, "^N": toggle. see: ZX_JOYSTICKS
                if( cmdarg_ && cmdarg_[0] ) {
                    unsigned m = atoi(cmdarg_ + !isdigit((byte)cmdarg_[0]));
                    if(cmdarg_[0]=='^') ZX_JOYSTICKS[ZX_PLAYERNUM] ^= m; else ZX_JOYSTICKS[ZX_PLAYERNUM] = m;
                    if( ZX_JOYSTICKS[0] && ZX_GUNSTICK ) ZX_MOUSE = 0; // prevent gunstick/lightgun conflict
                }
                else menu_toggle(PG_CONTROLS);

            break; case 'MP3P': // mp3 play
                {
                    void *mp3data; int mp3len;
                    sscanf(cmdarg_, "%p %d", &mp3data, &mp3len);

                    drmp3_uint64 mp3_fc;
                    drmp3_config mp3_cfg = {0};
                    for( float *fbuf = drmp3_open_memory_and_read_pcm_frames_f32(mp3data, mp3len, &mp3_cfg, &mp3_fc, NULL); fbuf ; fbuf = 0 ) { // @fixme: @leak
                        int channels = mp3_cfg.channels;
                        int frequency = mp3_cfg.sampleRate;
                        int supported = channels <= 2 && (frequency == 44100 || frequency == 22050);

                        if( !supported ) alert(va("Unsupported MP3 audio stream, %dch %dHz", channels, frequency));
                        if( !supported ) { free(fbuf); continue; }

                        int length16 = mp3_fc;
                        void *data16 = fbuf;

                        // [x] 2ch 44 Everyones a Wally
                        // [x] 1ch 44 SideArms
                        // [x] 1ch 22 Outrun

                        if( channels == 1 ) {
                            if( frequency == 44100 ) { // downsample to 22khz
                                float *s = data16;
                                for( int i = 0; i < length16/2; ++i ) {
                                    s[i] = (s[i*2+0] + s[i*2+1]) / 2;
                                }
                            }
                            play_stream('mp3', data16, length16 / 2, -1);
                        }
                        if( channels == 2 ) { // downsample to mono
                            float *s = data16;
                            for( int i = 0; i < length16; ++i ) {
                                s[i] = (s[i*2+0] + s[i*2+1]) / 2;
                            }
                            if( frequency == 44100 ) { // downsample to 22khz
                                float *s = data16;
                                for( int i = 0; i < length16; ++i ) {
                                    s[i] = (s[i*2+0] + s[i*2+1]) / 2;
                                }
                            }
                            play_stream('mp3', NULL,0, 0); // stop voice
                            play_stream('mp3', data16, length16 / 2, -1);

#if 0
                            // emit a warning if not played in ideal conditions
                            if( tape_feeding() && ZX_AY > 0 ) {
                                ui_dialog_new("- Warning -");
                                ui_dialog_option(0,"Consider playing the audio track\nwhile the tape is stopped.\n",NULL,0,NULL);
                                ui_dialog_ok();
                            }
#endif
                        }
                    }
                }

            break; case 'MP3M': // mp3 mute
               play_stream('mp3', NULL,0, 0); // stop voice

            break; case 'MP3L': // mp3 list
                menu_show(FETCH_TRACKS);

        }

        // tell what a function key has done
        if( menu.hotkey && cmdkey_ == menu.hotkey ) menu_report(cmdkey_), menu.hotkey = 0;

    } while( alive );

    lobby_quit();

    // restore os keys
    enable_os_keys(1);

    // zxplayer does not save state
    if(!ZX_PLAYER)

    {
        // export state
        // media_seek[0] = voc_pos / (double)(voc_len+!voc_len);
        sys_mkdir(".Spectral", 0777);
        for( FILE *state = fopen(".Spectral/Spectral.sav","wb"); state; fclose(state), state = 0) {
            if( !export_state(state) || !export_disciple(state) )
                alert("Error exporting state");
        }

        // export config
        ZX = ZX | ZX_PENTAGON;
        if(ZX_MEDIA && ZX_MEDIA[0]) ZX_MEDIA = strdup(va("%s@%llu", ZX_MEDIA, media_seek[0] = voc_pos)); // @leak
        save_config();
    }

    window_destroy(app);
    audio_quit();
    SDL_Quit();
    return 0;
}

void on_cmd(unsigned key, const char *arg) {
    cmdkey = key;
    cmdarg = arg;
}

static void app_blend(Tigr *src) { // puts a layer on top of app, which has premultiplied alpha
    TPixel *d = app->pix, *s = src->pix;
    if( src->w == app->w && src->h == app->h ) for( int i = app->w * app->h; i-- > 0; ++d, ++s ) {
        if( !s->a ) continue;
        int a = s->a, b = 255 - a;
        d->r = (s->r * a + d->r * b) / 255, d->g = (s->g * a + d->g * b) / 255, d->b = (s->b * a + d->b * b) / 255, d->a = a + d->a * b / 255;
    }
}

int gui(const char *status) {
    if( DEV ) {
        float x = 0.5, y = 0.5; // 23.5;
        ui_print(ui,  x*11-2, y*11-1, ui_colors, status);
    }

    if( ZX_DEBUG ) {
        tigrClear(dbg, tigrRGBA(0,0,0,128));

        float x = 0.5, y = 2;

        if( !DEV )
        ui_print(dbg, x*11, y*11, ui_colors, status), y += 1.5;

        ui_print(dbg, x*11, y*11, ui_colors, regs(0)), y += 5;

        ui_print(dbg, x*11, y*11, ui_colors, dis(PC(cpu), 22)), y += 22;
    }

    // audio, stats & debug
    if( !browser ) {
        if( ZX_WAVES && ZX_AY > 0 ) {
            int count = _320;
            int tail = audio_write - count;
            if( tail < 0 ) tail = 0;
            float *audioch[1+3+3] = { 
                audio_buffer1+tail, // BEEPER
                audio_buffer2+tail, audio_buffer3+tail, audio_buffer4+tail, // AY1
                audio_buffer5+tail, audio_buffer6+tail, audio_buffer7+tail, // AY2
            };
            draw_audio(ui, 1+3*(ZX > 48)+3*ZX_TURBOSOUND, audioch, count);
        }
        if( ZX_LENSLOK && !num_options && !browser ) {
            if( mouse().rb ) ZX_LENSLOK = 0;
            else lenslok(ui, canvas);
        }
    }

    if( record_enabled() && ZXFlashFlag ) ui_print(ui, _320 - 14, 5, ui_colors, "\2" REC_STR "\7" );

    // replays: tell when they are over, since keys do nothing until then
    static int replaying = 0; int replay = rzx.mode == RZX_PLAYBACK;
    if( replay && !browser ) ui_print(ui, _320 - 28, 5, ui_colors, PLAY_STR);
    if( replay != replaying && !browser ) menu.hint_until = 0, menu_tell(replay ? "Replay. Keys do nothing until it ends." : "Replay is over. Your turn!");
    replaying = replay;

    int dialog_click = ui_click; if( num_options ) ui_click = 0; // cancel further ui actions as long as dialog exists
    menu_frame();

    if( ZX_DEBUG )
    app_blend(dbg);

    // flush ui
    ui_layer = ui; // window may have been resized
    ui_frame_end();

    // draw ui on top
    app_blend(ui);

    // render dialog modal on top
    if( num_options ) ui_click = dialog_click;
    if( ui_dialog_render(dialog, mouse().wheel) ) {
        // composite result
        app_blend(dialog);
    }

    // companion screenmate, aka co-op for kids. used to be a test for gamepad bindings
    // @todo: coyote time
    // @todo: allow jumping right before touching the ground
    if( ZX_HORACE && !browser ) {

        char *keys = keyboard();

        // get highest gamepad ID [1..X]
        unsigned G = !!gamepad(1) + !!gamepad(2) + !!gamepad(3) + !!gamepad(4);
        unsigned pad = 0; // gamepad(G);
        pad |= 0
            | PAD_L * !!keys[TK_LEFT] 
            | PAD_R * !!keys[TK_RIGHT] 
            | PAD_U * !!keys[TK_UP] 
            | PAD_D * !!keys[TK_DOWN] 
            | PAD_A * !!keys[TK_TAB];
        static unsigned prev = 0; unsigned old = prev; prev = pad;

        unsigned oldl = old & 1, oldr = old & 2, oldu = old & 4, oldd = old & 8, olda = old & 16;
        unsigned padl = pad & 1, padr = pad & 2, padu = pad & 4, padd = pad & 8, pada = pad & 16;

        int _230 = _240 - 2 * (ZX_CRT == 1 || ZX_CRT == 2); //-10;

        const char *smile = "";
        const char *stand = ""; // alternate 
        const char *walk[] = {"","","",""}; // 4-frame walk
        const char *jump[] = {"",""}; // ascending/descending frames
        const char *duck = "";

        static unsigned bgcolors[8];
        static float gx, gy, bt = 0, mv, dn;
        static float vy = 0; // vertical velocity
        static float is_jumping = 0; // jump state
        static float ground, mirror = 0;
        do_once gx = _320/4, gy = -10, ground = _230;
        mv = 0, dn = 0;

        static int dragx, dragy, drag;
        if( !drag && mouse().lb && fabsf(mouse().x - gx) < 8 && fabsf(mouse().y - gy + 8) < 8 ) {
            drag = 1;
            dragx = mouse().x - gx;
            dragy = mouse().y - gy;
        }
        if( drag && mouse().lb ) {
            mouse_cursor(2); // hand

            float nx = mouse().x - dragx;
            if( nx != gx ) mirror = nx < gx;
            gx = mouse().x - dragx;
            gy = mouse().y - dragy;
            dn = 1, is_jumping = vy = 0;
        } else {
            drag = 0;
        }

        // Other inputs
        if( padd ) dn = 1;
        bt = !!padu;

        // Horizontal movement
        if(!dn) {
        if( padl ) gx -= 2, mv = 1, mirror = 1;
        if( padr ) gx += 2, mv = 1, mirror = 0;
        }

        // Jump logic
        if( (olda < pada) && !is_jumping && gy >= ground ) {
            memset32(bgcolors, 0, countof(bgcolors));

            if( dn ) {
                // duck: consider all colors on ground as transparent and fall down.
                for( int x = -4; x < 4; ++x) {
                    bgcolors[x+4] = window_pixel(gx+x, gy);
                }
            }
            else {
                vy = -6.0f; // Initial upward velocity (tuned for quick jump)
                is_jumping = 1;
            }

        }

        // Vertical movement
        if( is_jumping ) {
            vy += 0.250f; // Apply gravity (tuned for snappy feel)
            gy += vy; // Update y position
            // Hit the ground
            if( gy >= ground ) {
                gy = ground;
                vy = 0;
                is_jumping = 0;
            }
        }

        // disable platforms while in browser mode
        if( browser ) ground = _230, is_jumping = gy != ground;
        else

        // check ground: descending or standing
        if( is_jumping ? vy >= 0 : 1 ) {

            // 3 states: loading, gaming or typing (in basic)
            extern int tape_hz;
            int typing = PC(cpu) < 0x4000 && is_basic_mode();
            int loading = tape_busy();
            int gaming = !loading && !typing;

            static int typing_hz; // fast increase, slow decay
            if( typing ) ++typing_hz; else typing_hz *= 0.95;

            int ATTR_P = READ8(0x5C8D); // FLASH:1|BRIGHT:1|PAPER:3|INK:3
            int BRIGHT = !!(ATTR_P & 32);
            int PAPER = (ATTR_P >> 3) & 7;
            int PAPER_PAL = PAPER + 8 * BRIGHT;

            unsigned hit = 0;
            for( int y = gy+0; y < _230 && !hit; ++y ) {
                ground = y;
                if(y>=0)
                for( int x = -4; x < 4; ++x ) {
                    unsigned seen = window_pixel(gx + x, y), *fg = &seen;

                    unsigned r1 = *fg;
                    unsigned b1 = (r1 >> 16) & 255;
                    unsigned g1 = (r1 >>  8) & 255;
                             r1 = (r1 >>  0) & 255;

                    // Compare foregound color against background color
                    #define fgcheck(bg) if(bg) { \
                        unsigned r2 = bg; \
                        unsigned b2 = (r2 >> 16) & 255; \
                        unsigned g2 = (r2 >>  8) & 255; \
                                 r2 = (r2 >>  0) & 255; \
                        unsigned diff = (r1-r2)*(r1-r2) + (g1-g2)*(g1-g2) + (b1-b2)*(b1-b2); \
                        if( diff <= (40*40) ) continue; \
                    }

                    fgcheck(ZXPalette[ZXBorderColor]);

                    if( typing_hz )
                    fgcheck(ZXPalette[PAPER_PAL]);

                    fgcheck(bgcolors[0]);
                    fgcheck(bgcolors[1]);
                    fgcheck(bgcolors[2]);
                    fgcheck(bgcolors[3]);
                    fgcheck(bgcolors[4]);
                    fgcheck(bgcolors[5]);
                    fgcheck(bgcolors[6]);
                    fgcheck(bgcolors[7]);

                    hit = *fg; break;
                }
            }

            // disable platforms on borders while loading from tape
            if( loading ) {
                // still, allow horace to climb up UI interface
                if( hit != ui_ff.rgba ) {
                    if( gy >= _240-_24 ) ground = _230;
                    if( gy < _24 ) ground = _24;
                    if( (gx < _32 || gx >= (_320-_32)) ) ground = _230;
                }
            }

            if( gy < ground ) is_jumping = 1;
            else
                memset32(bgcolors, 0, countof(bgcolors)); // clear palette

            //tigrFill(app, gx-4,gy, 8,ground-gy, tigrRGB(255,0,255) );
        }

        // Keep sprite in bounds
        gx = fmod(gx + _320, _320);
        gy = tigrClamp(gy, 0, _240);

        // Select sprite
        const char *sprite = dn ? duck :
            is_jumping ? jump[vy >= 0] :
            mv ? walk[(int)fmod(gx/6, 4)] : bt ? stand : smile;

        ui_mirror = mirror;
        ui_print(app, gx - 4, gy - 8, ui_colors, sprite);
        //tigrPlot(app, gx, gy, tigrRGB(255,0,0));

        // display keypresses if needed (binding screen)
        if( 1 ) { // cmdkey == 'PAD0' || cmdkey == 'PAD1' ) {

            int speech = gx + 4;
            char visit[256] = {0};
            for( int i = 0; i < countof(ZX_GAMEPAD[G]); ++i ) {
                if( ZX_GAMEPAD[G][i] && keys[ZX_GAMEPAD[G][i]] ) {
                    int k = ZX_GAMEPAD[G][i];
                    if(visit[k]) continue;
                    const char *keyicon = keyicons()[k];
                    if(keyicon) ui_print(app, speech, gy - 16, ui_colors, keyicon), speech += theFontW;
                    visit[k] |= 1;
                }
            }
        }
    }

    return 1;
}

int rec(Tigr *canvas) {
    static int tv_video, tv_picture, tv_ui; // those with TV look. they come one frame later
    int tv = (ZX_SHOTS & 1) && video_can_capture();
    // screenshots
    if( cmdkey == 'PIC2' ) {
        if( tv ) tv_picture = 1;
        else screenshot( window_title(NULL), canvas ), play('cam', 1);
    }
    // videos
    if( cmdkey == 'REC2' ) {
        if( record_enabled() ) record_stop(), play('tape', 0), menu_tell("Video saved.");
        else {
            char *mp4 = STRDUP(va("%s.mp4", shot_name(window_title(NULL), "mp4", "mpg")));
            int w = canvas->w, h = canvas->h;
            if( (tv_video = tv) ) tv_ui = ZX_PRINTUI, window_shot_tv(1), w = video.cap_w, h = video.cap_h;
            int encoder = record_start(mp4, w, h, 50);
            free(mp4);
            if( encoder ) play('tape', 1);
            // no system dialogs in here: they stay behind a full screen window, and wait for the user
            menu_tell(encoder ? "Recording. Do it again to stop." : "Cannot write a video in this folder.");
        }
    }
    tv_video = tv_video && record_enabled();
    video.cap_layers = tv_video ? tv_ui : ZX_PRINTUI;
    Tigr *shot = window_shot_tv(tv_video || tv_picture);
    if( tv_picture && shot ) screenshot( window_title(NULL), shot ), play('cam', 1), tv_picture = 0;
    // video
    if( record_enabled() ) {
        if( !tv_video ) record_frame( canvas->pix, canvas->w, canvas->h );
        else if( shot ) record_frame( shot->pix, shot->w, shot->h );
    }
    return 1;
}

void loggers(int m) {

    loggers_(m);

#ifdef _WIN32

    static int has_parent_console = 0;
    do_once has_parent_console = !!GetConsoleWindow(); // ? IsWindowVisible(GetConsoleWindow()) : 0;

    if( !has_parent_console ) {
        HWND hConsole = GetConsoleWindow();
        if (hConsole) {
            ShowWindow(hConsole, SW_HIDE);
        }
        FreeConsole();
    }

    if( m )
    {
        AllocConsole();

        enable_ansi();

        // Force UTF-8 codepage (Windows 10 build 1903+)
        SetConsoleCP(65001/*CP_UTF8*/);       // for ReadConsoleA / input
        SetConsoleOutputCP(65001/*CP_UTF8*/); // for WriteConsoleA / printf

        // Re-attach the streams
        FILE* dummy;
        freopen_s(&dummy, "CONOUT$", "w", stdout);
        freopen_s(&dummy, "CONOUT$", "w", stderr);
        freopen_s(&dummy, "CONIN$",  "r", stdin);

        // Strongly recommended with UTF-8: Unbuffered so output is immediate
        setvbuf(stdout, NULL, _IONBF, 0);
        setvbuf(stderr, NULL, _IONBF, 0);
    }

#endif

    // logo can be printed on linux/macos builds (dev+release) and also on win32 builds that got a open terminal.
    if( m ) {
        void logo();
        logo();
        puts("open console");
    }
}

#include "video/sys_mp4.c" // has to be the last one: it redefines __inline, and system headers do not like that
