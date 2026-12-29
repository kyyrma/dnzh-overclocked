Duke Nukem: Zero Hour Overclocked
=================================

Overclocked is an opinionated port of the 1999 Nintendo 64
third-person shooter, reimagined as a first-person shooter for the PC 
(and Mac and Linux!)

https://dnzh-overclocked.com


System requirements
-------------------

Windows

    64-bit Windows.
    A graphics driver supporting OpenGL 3.0 or newer.

Mac

    macOS 11 or newer, on Apple silicon or Intel.

Linux

    Ubuntu 22.04 or a compatible 64-bit distribution.
    A graphics driver supporting OpenGL 3.0 or newer.
    SDL2. On Ubuntu, install it with:

        sudo apt install libsdl2-2.0-0


Installation
------------

You'll need your own copy of the US Nintendo 64 release of
Duke Nukem: Zero Hour. Use an unmodified .z64, .v64, .n64 or .rom file.

1. Extract the package into a writable folder. On a Mac, drag
   Overclocked.app into your Applications folder.

2. Run Overclocked.exe on Windows, Overclocked.app on a Mac or
   ./Overclocked on Linux.

   macOS will block the app the first time. To allow it, go to
   System Settings > Privacy & Security, scroll down and choose
   Open Anyway.

3. Drop your ROM onto the Setup window or browse to it.

4. Choose the packs you want, then select Install and Finish.
   Choose Clear All to play without any of the optional packs.

All eight packs are included. Setup works offline.

On Windows, double-click Setup.cmd to return to Setup. You can also
open a terminal in your game folder and enter

    Windows (PowerShell)    .\Overclocked.exe -setup
    Mac                     open -a Overclocked --args -setup
    Linux                   ./Overclocked -setup

On a Mac, your game folder is ~/Library/Application Support/Overclocked.
To open it, choose Go > Go to Folder in Finder and paste that path.


Replacement packs
-----------------

Most enhancements are optional and can be configured individually.
The new weapon models and animations, enhanced artwork and skyboxes
come in optional replacement packs.

To add or reinstall packs, open Setup again and check the ones you
want. Setup keeps the files it replaces in a numbered Pack Backup
folder. To restore a pack, close the game, move the new folder out
of packs/ and copy the old one back from the backup. For music, copy
the tracks you want back into music/.

If you have a separate collection of official packs, extract it once.
Keep the individual ZIPs intact. In Setup, choose Browse and select
a ZIP or the folder containing them, then check the packs you want.

Install community packs directly in packs/. You can enable, disable
and reorder packs under Options > Graphics > Replacements. Community
packs and Santa Duke start out disabled. To use the Christmas outfit,
enable OC_Santa and move it above OC_Characters.

For additional music, turn on Custom Soundtrack under Options > Audio.

If you're interested in creating your own asset replacements, see
packs/README.txt in the extracted package. You can replace
textures, models, animations and sounds without modifying the game's
source code.


Updating
--------

Look for new releases at https://dnzh-overclocked.com.
Your version is shown in the main menu and the pause menu.

Keep your previous installation and back up your game folder.
Saved games need the same build and memory layout. Demos may play
differently after an update. Keep your save folder, config.txt,
packs.txt, packs and music for your progress and preferences.


AI disclosure
-------------

AI tools were used extensively throughout the development of the
native version of Overclocked.

Much of the programming was done via coding agents working from
my specifications and feedback. Claude, Codex and Cursor were all
used to various degrees in development, debugging, testing and
documentation.

AI tools were also used in texture upscaling, restoration, additional
artwork, 3D modelling and dialogue transcription.

More details are available online in the source repository:

    https://github.com/kyyrma/dnzh-overclocked

Additionally, each replacement pack includes a README detailing its 
source material and how its assets were produced.


Source code and licenses
------------------------

The source code is available at

    https://github.com/kyyrma/dnzh-overclocked

You're welcome to fork, modify and build on it. All original
contributions to Overclocked are available under the MIT License.

The original game, its decompilation, third-party libraries, artwork
and other material retain their respective copyrights and licensing
terms. You can find the licenses in licenses/, data/fonts/ and
data/prompts/.


Credits
-------

Duke Nukem: Zero Hour

Duke Nukem: Zero Hour was developed by Eurocom and published by
GT Interactive in 1999. Its engine incorporates work from
Ken Silverman's Build engine.

(C) 1999 3D Realms Entertainment. All rights reserved.

Special thanks to Aaron Jenkins and Kevin Harrison for taking the time
to revisit Zero Hour with me and share their memories of its development.


Decompilation and original PC port

Gillou68310 and Rainchus decompiled Duke Nukem: Zero Hour.
Gillou68310 also developed the first native PC port. Thanks to Unnunu
for matching two additional functions in the decompilation.

    https://github.com/Gillou68310
    https://github.com/Rainchus
    https://github.com/Gillou68310/DukeNukemZeroHour
    https://github.com/Gillou68310/DukeNukemZeroHourPort

The native version of Overclocked began as a private fork of Gillou's
port. Much of the platform code has since been rewritten but
Overclocked still retains the decompiled game code and parts of the
original PC integration, and benefits from many of Gillou's
discoveries.


Recompilation

Overclocked began as a collection of mods for Duke Nukem: Zero Hour
Recompiled by Sonic Dreamcaster (sonicdcer), built with N64: Recompiled
by Mr-Wiseguy and contributors.

    https://github.com/sonicdcer/DNZHRecomp
    https://github.com/N64Recomp/N64Recomp

Their work made the original Overclocked mod pack possible.


Rendering and audio

Overclocked uses Fast3D, a renderer created by Emill, with
contributions from MaikelChan. This version comes from the Perfect Dark
PC port by Ryan Dwyer, fgsfds and contributors, and includes work from
libultraship and Ship of Harkinian.

    https://github.com/perfect-dark-pc-port/perfect_dark
    https://github.com/Kenix3/libultraship
    https://github.com/HarbourMasters/Shipwright

The audio mixer is adapted from sm64-port by n64 and contributors.

    https://github.com/sm64-port/sm64-port

The CRT filter is based on crt-lottes, a public domain shader by
Timothy Lottes.

    https://github.com/libretro/glsl-shaders/blob/master/crt/shaders/crt-lottes.glsl


Duke Nukem Restoration Community

Mighty Foot Productions graciously let me set up shop on their Discord
channel. Overclocked would have never achieved its current form
without the help of the numerous community members.

    https://www.moddb.com/company/mighty-foot-productions


Libraries

* Sam Lantinga and contributors for SDL (zlib).
* Omar Cornut and contributors for Dear ImGui (MIT).
* Johannes Kuhlmann and contributors for cgltf (MIT).
* Mikko Mononen for NanoSVG (zlib).
* The Wuffs Authors for image decoding, DEFLATE and CRC-32 (MIT or Apache 2.0).
* Toni Ronkko for dirent (MIT).
* Sean Barrett and contributors for the stb libraries (MIT or
  public domain).
* David Herberth for glad and the Khronos Group for OpenGL.


Fonts and artwork

* GGBotNet for DigitTech7 Italic (CC0 1.0).
* Red Hat for Liberation Sans Bold, based on Steve Matteson's Arimo
  for Google (SIL Open Font License 1.1).
* Vernon Adams for Stardos Stencil Bold and Matthew Desmond for
  Aldrich Regular (SIL Open Font License 1.1).
* Kenney for Input Prompts and Input Prompts Pixel 1-Bit (CC0).
* Lukas Holzbeierlein for SLK_img2pixel, used in the creation of the
  replacement textures.
  https://github.com/Captain4LK/SoftLK-tools


Setup

* Jordan Scales for 98.css, the inspiration for Setup's design (MIT).
* Microsoft for the original Windows 98 icons used in Setup,
  collected by Alex Meub.
  https://windowsicons.alexmeub.com/
* lou for recreating Microsoft's MS Sans Serif in regular and bold
  (CC BY-SA 3.0).
  https://fontstruct.com/fontstructions/show/1384746
  https://fontstruct.com/fontstructions/show/1384862
  https://creativecommons.org/licenses/by-sa/3.0/


Overclocked is an unofficial fan project. The upstream developers are
not affiliated with Overclocked, and their inclusion in these credits
does not imply their participation or endorsement of the project.
Please direct all questions, bug reports and support requests
concerning Overclocked to the issue tracker.

    https://github.com/kyyrma/dnzh-overclocked/issues