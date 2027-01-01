<p align="center">
<picture>
    <source media="(prefers-color-scheme: dark)" srcset="../src/res/logo/bar4.png">
    <img alt="Project Logo" src="../src/res/logo/bar1.png" width="600">
</picture>
<picture>
    <source media="(prefers-color-scheme: dark)" srcset="../src/res/logo/logowbg.png">
    <img alt="Project Logo" src="../src/res/logo/logobw.png" width="8%" height="8%">
</picture><br/>
</p>


Spectral is an experimental Sinclair ZX Spectrum emulator from the 80s, which has been randomly assembled [since the pandemic days](https://twitter.com/r_rlyeh/status/1280964279903158273). Accuracy and performance are long-term goals, but the primary focus is just having fun with this thing. Hardcore ZX users will find little value in this emulator right now, but I hope newbies may find its ease of use somehow appealing to try.
That being said, Spectral has a very compatible TAP/TZX loader and some other interesting features that provide me some fun in these days.
Code is highly experimental and prone to change in the future. I will keep altering/breaking things randomly for good sake.

<p align="center">
<img src="README_1_MainMenu.webp"/><br/>
<img src="README_3_Browser.webp"/>
</p>

# Roadmap and features
- [x] Extra accurate Z80 backend. Snow effect. <!-- @todo: floating bus (+2a/+3) -->
- [x] RZX playback. <!-- @todo: rzx recording http://ramsoft.bbk.org.omegahg.com/rzxform.html -->
- [x] Netplay. Lobby, chat and avatars. <!-- @todo: default server -->
- [x] Optimized.
- [x] Unlicensed.
- [x] Single executable.
- [x] Portable: Windows, Linux, MacOS.
- [x] Cycle accurate Z80. Z80 Disassembler. 3.5/7/14 MHz.
- [x] Cycle stepped ULA/ULA+ ultrawide/multicolor graphics. 25/30/50/60Hz fps lock.
- [x] 16, 48, 128, +2, +2A, +3, Pentagon128 models.
- [x] Issue 2/3 keyboards. Modern native/host keyboard layout while in BASIC.
- [x] Beeper/AY chips. Turbosound/Turbo-AY. Waveforms.
- [x] Kempston mouse. <!-- @todo: AMX mouse.-->
- [x] Kempston/Fuller/Cursor/Sinclair joysticks. x4 Gamepad support. <!-- @todo: invert joystick/mouse axes/buttons -->
- [x] RF/CRT/PAL composite experience (not physically accurate though).
- [x] TAP/TZX/PZX/CSW tapes. Z80/SNA/SZX snaps. ROM/IF2 roms.
- [x] DSK/EDSK/TRD/SCL/FDI/MGT/IMG/HOBETA disks.
- [x] SCR/PNG screenshots. MP4 video recordings, with sound. Smaller with [ffmpeg](https://ffmpeg.org/), but it is optional. <!-- @todo: ulaplus screenshots -->
- [x] ZIP/RAR/GZ archives.
- [x] AY tunes player.
- [x] MP3s. Side-B bonus tracks.
- [x] Nec µ765/Betadisk/DISCiPLE interfaces. Multiface One/128/3.
- [x] Auto load games. Auto play/stop tape. TurboROM. Flashloader.
- [x] Graphical tape browser. Side A/B switcher.
- [x] Improved input latency via Run-Ahead.
- [x] POK support. <!-- @todo: cheats finder; useful? --> 
- [x] Gunstick, Lightgun. Mikro-plus. [Lenslok](https://www.youtube.com/watch?v=GN_vPGQ4BNM). <!-- Cheetah Defender Lightgun, Magnum Light Phaser, Stack Light Rifle -->
- [x] Palette swapper. Palette editor.
- [x] External shaders support.
- [x] Savestates, with live thumbnails.
- [x] Graphical User Interface.
- [x] Embedded ZXDB. ZXDB Browser. ZXDB Gallery. Game ratings. <!-- @todo: 3d tape cases. -->
- [x] Can translate game menus into English (from Spanish, Portuguese, Italian, French, German, Polish, Czech, Slovak, Serbo-Croatian...).
- [x] Games can be appended to executable and get a standalone game viewer.
- [x] Co-op for kids: Horace, a companion screenmate.

# Downloads
Download both source code and binary releases from [these links](https://github.com/r-lyeh/Spectral/releases).

Alternatively, you can build the emulator yourself:
- Windows users double click `Make.bat` file.
- Linux/MacOS users can run `sh Make.bat` instead.

# Usage
Press ESC: everything is in there. The menu works with mouse, keyboard and gamepad. You can also drop any file on the window.

**[Guide in one page](../HELP.md)**: how to load and save, all keys, and where your files are.

Here are some keyboard shortcuts, though:
- ESC: Main menu
- ALT+ENTER: Fullscreen
- TAB+CURSORS (or GAMEPADs): Joystick(s)
- F1: Instructions, F2: Play/stop tape, F3: Turn over, F4: Map
- F5: Save, F9: Load, F6: Less input lag, F7: TV look, F8: Fast forward
- F10: Record video, F11: Fullscreen, F12: Screenshot

F1..F12 keys can be changed in the menu.

<!-- 
# Tips
- Linux users are recommended to install Zenity for a better experience with OS dialogs.
-
-->

# Credits
Andre Weissflog, for their many single-header libraries! (Zlib licensed). Peter Sovietov and wermipls, for their accurate AY chip emulator (MIT licensed). lieff, for their minih264 video encoder (CC0). Ulrich Doewich and Colin Pitrat, for their uPD765A floppy disk controller (GPL licensed). Marat Fayzullin for their WD1793/FDI controllers (Proprietary). Sergey Bulba for their ay2sna tool (Public Domain). Potapov Vsevolod Viktorovich for their rusfaq website. Andrew Owen and Geoff Wearmouth for their custom ROMs. Simon Owen for their DSK technical websites. Santiago Romero, Philip Kendall, James McKay for their FOSS emulators. Damian Vila for their BESCII truetype font (CC-1.0). lalaoopybee, for their lovely tube shader. Günter Woigk, Juan Carlos González Amestoy and David Colmenero for their floppy sound recordings. Sean Middleditch for their gamepad library (MIT). joric for their irc client (PD). David Reid and Lieff for their mp3 decoding library (PD). Steve John for their waveform display code (MIT). Simon Owen for their LensKey source code. Manuel Sainz de Baranda y Goñi (redcode) for their accurate Z80 core (LGPL licensed). Sam Lantinga and contributors, for SDL3 (Zlib licensed). EMMIR for their PAL-CRT composite decoder. Richard Dymond for SkoolKit, whose RZX player and contention model were our references. Weiv and TheMartian for their research on the snow effect. Loup Vaillant for their Monocypher library (BSD-2 or CC0). Romantic Robot for their Multiface ROMs. The ZXDB devs. The ZX Spectrum Discord folks. All the ZX community!

Special thanks to zjoYkileR, ZXGuesser, Beginner, arjun, ref and LaesQ! :D

# Unlicense
Parts by others keep their own licenses, as told in the credits above: Z80 core is LGPL and uPD765A floppy disk controller is GPL, among others.

Everything else in this software is released into the [public domain](https://unlicense.org/). Also dual-licensed as [0-BSD](https://opensource.org/licenses/0BSD) or [MIT (No Attribution)](https://github.com/aws/mit-0) for those countries where public domain is a concern (sigh). Any contribution to this repository is implicitly subjected to the same release conditions aforementioned.

# Privacy policy
This program will not transfer any information to other networked systems unless specifically requested by the user or the person installing or operating it.

# Code signing policy
Free code signing provided by [SignPath.io](https://about.signpath.io), certificate by [SignPath Foundation](https://signpath.org).

# Links
- [Introduction to the ZX Spectrum](https://en.wikipedia.org/wiki/ZX_Spectrum), entry on Wikipedia.
- [SpecEmu](https://specemu.zxe.io/), my favourite ZX emulator on Windows. Also, see [other alternatives](https://alternativeto.net/software/spectral/).
- [SpectrumComputing](https://spectrumcomputing.co.uk/), [WorldOfSpectrum](https://worldofspectrum.net/), [ZXArt](https://zxart.ee/), [Virtual TRDOS](https://vtrd.in/) and [ZXInfo](https://zxinfo.dk/) are my fav online resources.
- [Crash](https://archive.org/details/crash-magazine), [YourSinclair](https://archive.org/details/your-sinclair-magazine), [SinclairUser](https://archive.org/details/sinclair-user-magazine) and [MicroHobby(ES)](https://archive.org/details/microhobby-magazine) are great old paper magazines.
- [ZXDB](https://github.com/zxdb/ZXDB), [game maps](https://maps.speccy.cz/), [game cheats](https://www.the-tipshop.co.uk/), [RZX](https://worldofspectrum.net/RZXformat.html) [replays](https://www.rzxarchive.co.uk/) and [game longplays](https://www.youtube.com/@SpectrumComputing/videos).
- [Daily ZX videos](https://www.youtube.com/results?search_query=zx+spectrum&sp=CAI%253D), on YouTube.

[![](https://github.com/r-lyeh/Spectral/actions/workflows/build.yml/badge.svg)](https://github.com/r-lyeh/Spectral/actions/workflows/build.yml) <a href="https://discord.gg/UpB7nahEFU"><img alt="Discord" src="https://img.shields.io/discord/354670964400848898?color=5865F2&label=Chat&logo=discord&logoColor=white"/></a>
