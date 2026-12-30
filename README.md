# Duke Nukem: Zero Hour Overclocked

**Overclocked is an opinionated stand-alone port of Eurocom's 1999 
Nintendo 64 classic, reimagined as a first-person shooter for Windows, 
Mac and Linux.**

[![Watch the trailer.](https://img.youtube.com/vi/-DkqZQ3WifY/hqdefault.jpg)](https://www.youtube.com/watch?v=-DkqZQ3WifY)

_Click the image to watch the trailer on YouTube._

For a franchise so closely associated with first-person shooters, it's
always been funny to me how Duke has spent most of his career in
platformers and third-person shooters. Out of all the non-FPS entries in
the series, I think Eurocom's Zero Hour came closest to capturing the
atmosphere, attitude, humor and action of Duke Nukem 3D.

Overclocked is my take on what Zero Hour might have been like had it come
out on the PC instead, which I originally explored through a collection of
mods for Zero Hour Recompiled. This native port has allowed me to take the 
idea considerably further.

If you're interested in the history of Zero Hour, in early 2026 I had the 
pleasure of playing through some of Zero Hour with two of its original developers,
Aaron Jenkins and Kevin Harrison, and discussing its development, the character 
of Duke Nukem and working at Eurocom. [You can listen to it here.](https://www.youtube.com/watch?v=Uzr93iSpKkU)

## Design principles

Overclocked was built around three design principles:

### 1. Stay faithful to the technology and style of the era.

Enhanced weapons, models, textures, animations and new gameplay features
should feel like something you could plausibly have seen in games such as
Half-Life, SiN, Soldier of Fortune, Quake or No One Lives Forever.

### 2. Accessibility beats dogma.

Even with all the optional enhancements turned off, Overclocked isn't
meant to be a one-to-one recreation of the original game or a strictly
period-accurate throwback.

I've taken liberties with the original design where I believe they make
the game more enjoyable or accessible to a wider audience, including
people who might have missed it the first time around.

### 3. Keep the hardware requirements modest.

It's a pet peeve of mine that so many retro-styled games require the
latest hardware to run well. I want Overclocked to run comfortably on 
very modest hardware.

## Features

- First-person gameplay with new weapon models and animations.
- Modern mouse and keyboard controls, gamepad support and customizable bindings.
- Widescreen rendering, uncapped frame rates and optional CRT filters.
- Enhanced textures, character models, weapons, props and skyboxes.
- New environmental interactions, destructible objects and an expanded gore system.
- Optional objective markers, checkpoints and subtitles.
- Rebalanced difficulty settings and a new difficulty, *Damn I'm Good*.
- Split-screen cooperative play and expanded multiplayer options.
- ...and so much more.

Most enhancements are optional and can be configured individually.
The new weapon models and animations, enhanced artwork and skyboxes
come in optional replacement packs.

## AI disclosure

AI tools were used extensively throughout the development of the native
version of Overclocked.  I know many members of the community object to 
AI use on principle, and I want to be upfront about how I've used it so 
everyone can make an informed decision about whether to engage with the 
project.

- **Programming.** Much of the programming was done via coding agents
  working from my specifications and feedback. Claude, Codex and
  Cursor were all used to various degrees in development, debugging,
  testing and documentation.
  
- **Textures and artwork.** OpenAI's image generation models were used
  for texture upscaling, restoration and additional artwork. For simpler
  texture upscales, I used ESRGAN on my local hardware.
  
- **3D modelling.** AI agents were given access to Blender through Blender
  MCP to assist with modelling, mesh editing, UV unwrapping and texturing.
  
- **Subtitles.** I used NVIDIA Canary-1B-v2 to transcribe the original
  game dialogue on my local hardware.

Each replacement pack includes a README further detailing its source 
material and how its assets were produced. The packs are separate from 
the source code.

**How much of the code was AI-assisted?** It's difficult to quantify, but 
if you feel strongly about the question, the honest answer is probably more 
than you'd be comfortable with.

I've put significant effort into the performance, stability, security and
maintainability of Overclocked. For what it's worth, I personally believe 
the end result is a better port than I could have made without AI.

I take final responsibility for any code I release and for fixing the
problems that inevitably turn up. That also means you are welcome to use 
coding assistants when contributing to Overclocked, provided you're willing
to do the same.

## System requirements

**Windows**

- 64-bit Windows.
- A graphics driver supporting OpenGL 3.0 or newer.

**Mac**

- macOS 11 or newer, on Apple silicon or Intel.

**Linux**

- Ubuntu 22.04 or a compatible 64-bit distribution.
- A graphics driver supporting OpenGL 3.0 or newer.
- SDL2. On Ubuntu, install it with `sudo apt install libsdl2-2.0-0`.

## Playing Overclocked

[Download Overclocked](https://dnzh-overclocked.com) for Windows, Linux
or Mac, or [build it yourself](#building-from-source) from this repository.
You'll also need your own copy of the US Nintendo 64 release of Duke Nukem: 
Zero Hour.

1. Extract the package into a writable folder. On a Mac, drag
   `Overclocked.app` into your Applications folder.
2. Run `Overclocked.exe` on Windows, `Overclocked.app` on a Mac or
   `./Overclocked` on Linux.

   macOS will block the app the first time. To allow it, go to
   **System Settings > Privacy & Security**, scroll down and choose
   **Open Anyway**.
3. Drop your ROM onto the Setup window or browse to it.
4. Choose your replacement packs and select **Install**, then **Finish**.

If you ever need to run the Setup again, use **Setup.cmd** in the Windows 
release or run the game with `-setup`.

For community packs, you can extract them directly in `packs/` as described 
in [REPLACEMENTS.txt](REPLACEMENTS.txt). Note that new community packs are 
disabled by default.

I recommend keeping your old installation when upgrading. Saved games and
demos do not currently work between versions.

## Building from source

### Windows

You need Visual Studio with the **Desktop development with C++** workload.
Open the **x64 Native Tools Command Prompt** and run this from the project 
folder:

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
build\Overclocked.exe
```

### Linux

```sh
sudo apt install build-essential cmake ninja-build libsdl2-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/Overclocked
```

These packages are for Ubuntu 22.04 or newer.

### macOS

```sh
brew install cmake ninja sdl2
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/Overclocked
```

### Replacement Packs

Note that the public repository does not contain any of the asset replacement
packs. If you build the project from source and would like to use the asset
packs, please download them separately from the [Overclocked website](https://dnzh-overclocked.com).

## Contributing

If you're interested in creating your own asset replacements, see [REPLACEMENTS.txt](REPLACEMENTS.txt). 
Currently there is limited support for replacing textures, models, animations 
and sounds without modifying the game's source code.

If you're considering contributing to Overclocked directly, please keep the 
project's [design principles](#design-principles) in mind.

## License

You're welcome to fork, modify and build on Overclocked.

All original contributions to Overclocked are available under the
[MIT License](LICENSE.txt).

The original game, its decompilation, third-party libraries, artwork
and other material retain their respective copyrights and licensing
terms. Anyone redistributing or building on this project is responsible
for determining which permissions apply to their use.

See [Credits](#credits) for further information about the origins of
the project and its dependencies.

## Credits

### Duke Nukem: Zero Hour

Duke Nukem: Zero Hour was developed by Eurocom and published by
GT Interactive in 1999. Its engine incorporates work from
Ken Silverman's Build engine.

(C) 1999 3D Realms Entertainment. All rights reserved.

Special thanks to Aaron Jenkins and Kevin Harrison for taking the time
to revisit Zero Hour with me and share their memories of its development.

### Decompilation and original PC port

**[Gillou68310](https://github.com/Gillou68310)** and
**[Rainchus](https://github.com/Rainchus)** decompiled
[Duke Nukem: Zero Hour](https://github.com/Gillou68310/DukeNukemZeroHour).
Gillou68310 also developed the
[first native PC port](https://github.com/Gillou68310/DukeNukemZeroHourPort).
Thanks to **Unnunu** for matching two additional functions in the decompilation.

The native version of Overclocked began as a private fork of Gillou's
port. Much of the platform code has since been rewritten but Overclocked 
still retains the decompiled game code and parts of the original PC
integration, and benefits from many of Gillou's discoveries.

### Recompilation

Overclocked began as a collection of mods for
[Duke Nukem: Zero Hour Recompiled](https://github.com/sonicdcer/DNZHRecomp)
by **Sonic Dreamcaster (sonicdcer)**, built with
[N64: Recompiled](https://github.com/N64Recomp/N64Recomp) by **Mr-Wiseguy**
and contributors.

Their work made the original Overclocked mod pack possible.

### Rendering and audio

Overclocked uses Fast3D, a renderer created by Emill, with contributions from MaikelChan.
This version comes from the
[Perfect Dark PC port](https://github.com/perfect-dark-pc-port/perfect_dark)
by Ryan Dwyer, fgsfds and contributors, and includes work from
[libultraship](https://github.com/Kenix3/libultraship) and
[Ship of Harkinian](https://github.com/HarbourMasters/Shipwright).

The audio mixer is adapted from
[sm64-port](https://github.com/sm64-port/sm64-port) by n64 and contributors.

The CRT filter is based on
[crt-lottes](https://github.com/libretro/glsl-shaders/blob/master/crt/shaders/crt-lottes.glsl),
a public domain shader by Timothy Lottes.

### Duke Nukem Restoration Community

[Mighty Foot Productions](https://www.moddb.com/company/mighty-foot-productions)
graciously let me set up shop on their Discord channel. Overclocked would
have never achieved its current form without the help of the numerous
community members.

### Libraries

- Sam Lantinga and contributors for SDL (zlib).
- Omar Cornut and contributors for Dear ImGui (MIT).
- Johannes Kuhlmann and contributors for cgltf (MIT).
- Mikko Mononen for NanoSVG (zlib).
- The Wuffs Authors for image decoding, DEFLATE and CRC-32 (MIT or Apache 2.0).
- Toni Ronkko for dirent (MIT).
- Sean Barrett and contributors for the stb libraries (MIT or
  public domain).
- David Herberth for glad and the Khronos Group for OpenGL.

### Fonts and artwork

- GGBotNet for DigitTech7 Italic (CC0 1.0).
- Red Hat for Liberation Sans Bold, based on Steve Matteson's Arimo
  for Google (SIL Open Font License 1.1).
- Vernon Adams for Stardos Stencil Bold and Matthew Desmond for
  Aldrich Regular (SIL Open Font License 1.1).
- Kenney for Input Prompts and Input Prompts Pixel 1-Bit (CC0).
- Lukas Holzbeierlein for [SLK_img2pixel](https://github.com/Captain4LK/SoftLK-tools),
  used in the creation of the replacement textures.

### Setup

- Jordan Scales for 98.css, the inspiration for Setup's design (MIT).
- Microsoft for the original Windows 98 icons used in Setup,
  [collected by Alex Meub](https://windowsicons.alexmeub.com/).
- lou for recreating Microsoft's MS Sans Serif in
  [regular](https://fontstruct.com/fontstructions/show/1384746) and
  [bold](https://fontstruct.com/fontstructions/show/1384862)
  ([CC BY-SA 3.0](https://creativecommons.org/licenses/by-sa/3.0/)).

---

Overclocked is an unofficial fan project. The upstream developers are not
affiliated with Overclocked, and their inclusion in these credits does
not imply their participation or endorsement of the project. Please direct 
all questions, bug reports and support requests concerning Overclocked to the
[issue tracker](https://github.com/kyyrma/dnzh-overclocked/issues).
