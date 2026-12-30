Duke Nukem: Zero Hour Overclocked
=================================

Overclocked is an opinionated stand-alone port of Eurocom's 1999
Nintendo 64 classic, reimagined as a first-person shooter for Windows,
Mac and Linux.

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


Playing Overclocked
-------------------

You'll need your own copy of the US Nintendo 64 release of
Duke Nukem: Zero Hour.

1. Extract the package into a writable folder. On a Mac, drag
   Overclocked.app into your Applications folder.

2. Run Overclocked.exe on Windows, Overclocked.app on a Mac or
   ./Overclocked on Linux.

   macOS will block the app the first time. To allow it, go to
   System Settings > Privacy & Security, scroll down and choose
   Open Anyway.

3. Drop your ROM onto the Setup window or browse to it.

4. Choose your replacement packs and select Install, then Finish.

If you ever need to run the Setup again, use Setup.cmd in the Windows
release or run the game with -setup.

    Windows (PowerShell)    .\Overclocked.exe -setup
    Mac                     open -a Overclocked --args -setup
    Linux                   ./Overclocked -setup

On a Mac, your game folder is ~/Library/Application Support/Overclocked.
To open it, choose Go > Go to Folder in Finder and paste that path.


For community packs, you can extract them directly in packs/. Note
that new community packs are disabled by default. You can enable,
disable and reorder packs under Options > Graphics > Replacements.

If you're interested in creating your own asset replacements, see
packs/README.txt. Currently there is limited support for replacing
textures, models, animations and sounds without modifying the game's
source code.

I recommend keeping your old installation when upgrading. Saved games
and demos do not currently work between versions.


AI disclosure
-------------

AI tools were used extensively throughout the development of the native
version of Overclocked. I know many members of the community object to
AI use on principle, and I want to be upfront about how I've used it so
everyone can make an informed decision about whether to engage with the
project.

* Programming. Much of the programming was done via coding agents
  working from my specifications and feedback. Claude, Codex and
  Cursor were all used to various degrees in development, debugging,
  testing and documentation.

* Textures and artwork. OpenAI's image generation models were used
  for texture upscaling, restoration and additional artwork. For simpler
  texture upscales, I used ESRGAN on my local hardware.

* 3D modelling. AI agents were given access to Blender through Blender
  MCP to assist with modelling, mesh editing, UV unwrapping and texturing.

* Subtitles. I used NVIDIA Canary-1B-v2 to transcribe the original
  game dialogue on my local hardware.

Each replacement pack includes a README further detailing its source
material and how its assets were produced.


Source code and license
-----------------------

The source code is available on GitHub:

    https://github.com/kyyrma/dnzh-overclocked

You're welcome to fork, modify and build on Overclocked.

All original contributions to Overclocked are available under the
MIT License (licenses/LICENSE.txt).

The original game, its decompilation, third-party libraries, artwork
and other material retain their respective copyrights and licensing
terms. Anyone redistributing or building on this project is responsible
for determining which permissions apply to their use.

See Credits for further information about the origins of the project
and its dependencies.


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