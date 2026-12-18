# Mega Man X: Command Mission

> [!WARNING]
> **Early preview — playtesters wanted**
>
> This game boots and appears to run well, but hasn’t been tested from start to finish.
>
> We’re sharing the source to show what [gcnllr](https://github.com/mstan/gcnllr) can do and find early playtesters. Build from source or [join RAID](https://discord.gg/Ad9BwSzctP) to request a playtest build.

![Mega Man X: Command Mission gameplay](docs/preview/01-choosing-an-attack.jpg)

<a href="docs/preview/02-exploring-the-corridor.jpg"><img src="docs/preview/02-exploring-the-corridor.jpg" width="49%" alt="Mega Man X: Command Mission — exploring the corridor"></a> <a href="docs/preview/03-battle.jpg"><img src="docs/preview/03-battle.jpg" width="49%" alt="Mega Man X: Command Mission — battle"></a>

This GameCube title uses [gcnllr](https://github.com/mstan/gcnllr)
and the shared recomp-ui launcher. It targets the original USA disc
(`GXRE08`, revision 0).

## Playing

Extract the Windows release ZIP and open `MegaManXCommandMission.exe`.
Select your original USA revision 0 disc and press **Play**. Builds from
this revision boot directly from the disc. Older playtest builds may still ask
for a matching GameCube IPL. The game code is already compiled. The reference ISO is
1,459,978,240 bytes (Redump SHA-1
`98fafeb1fbe04dfec9a4ff1d0c159627bb288aad`).

### Display

Choose **Mods → GameCube Display → Widescreen** to follow the window
(**Fit to screen**, the default) or pick 16:9, 21:9 or 32:9. Turn Widescreen
off for the original 4:3 view. Widescreen widens the field and battle
camera and its culling. The field radar and the battle HUD sit at the screen
edges: party status on the left, turn order and commands on the right.
Menus, dialogue, shops, save screens and movies keep their original proportions.
Dialogue shading, battle transitions, fades and cutscene bars fill the window.

**GameCube internal resolution** renders at 1× to 4× (default 2×).
**GameCube frame interpolation** presents at 60 or 120 fps (default 120)
or follows the display. The game itself still runs at 60.

### Treasure Radar (GBA link)

The game can use a Game Boy Advance on controller port 2 as a radar for
hidden items. Leave the **Player 2** controller type set to **None** for
single-screen play. To use the radar, choose **Game Boy Advance** for
Player 2 and assign a keyboard or second controller. In the field, open the
camp menu (Y), choose **Treasure Radar** at the bottom of the list (it
appears after Chapter 3) and answer **Yes**. The handheld screen opens when
the transfer finishes. Closing that screen disconnects the radar for the
rest of the session. Your choice is remembered the next time you play.

Under **Mods** in **GBA Display**, **GBA internal resolution** scales the
radar from 1× to 4× and **GBA frame interpolation** smooths it,
independently of **GameCube Display**. The radar keeps its original 3:2
aspect ratio. Fit to screen applies to the main game only.

Memory cards live in the launcher profile. A card or `.gci` save chosen with
**Browse** under Memory Card A or B is copied into a new card image there,
so a downloaded save can be loaded from the game's Load screen.

## Developer build

Initialize the submodules recursively. Use the engine's Windows build
environment and keep the work and cache directories outside this checkout.
Install stable Rust and Cargo on the build machine. The engine builds the
shared decoder for the Treasure Radar during generation. Set the paths
below to your own input and output directories.

```powershell
git submodule update --init --recursive
python gcnllr/tools/title.py --title title.json build --quality release --disc "$disc" --work-root "$work" --cache "$cache" --jobs $jobs
python gcnllr/tools/title.py --title title.json package --work-root "$work" --output "$output"
```

The engine verifies the disc against `title.json` and
generates native code from the original executable. No public
decompilation exists for this game, so there is no annotation overlay. The
`function_native` addresses are the SDK's PADRead entry, the
`bl OSSaveContext` site in SelectThread and OSLoadContext's final `rfi`,
located by comparison with a verified SDK build.

Widescreen lives in `runtime/hooks.py` (where the hooks attach) and
`runtime/presentation.c` (what they do). `runtime/HOOKMAP.md` lists every
address, the words it expects and how it was found. Every guest write is
guarded by its expected value and put back when Widescreen is off.
`tests/presentation_harness.c` pins the rules on the host against a
synthetic memory image, with no game data:

```powershell
clang -std=c11 -Wall -Wextra -Igcnllr/third_party/lle/recompiler/src -Igcnllr/include tests/presentation_harness.c -o "$work/presentation-harness.exe"
& "$work/presentation-harness.exe"
```

The shared renderer prepares the pipelines in `shaders/pipelines.json`
before the game starts. See the engine's
[graphics preparation guide](gcnllr/docs/SHADER_PREPARATION.md) to extend it.

The Treasure Radar client (`data/bin/gbaradar.bin` on the disc) is the
standard JoyBoot loader. `title.json` names its LZ77 payload and entry
points under `build.gba_link`; the engine recompiles it into the handheld
runtime.

## Credits

Generated code, extracted data, firmware, recordings and memory cards stay
outside this repository.

---

<p align="center">
  <sub><b>R.A.I.D. — Retro AI Development</b> · a Discord for AI-assisted retro reverse-engineering, decomp &amp; recomp</sub>
</p>

<p align="center">
  <a href="https://discord.gg/Ad9BwSzctP"><img src=".github/raid-discord.png" alt="Join the Retro AI Development (R.A.I.D.) Discord" width="200"></a>
</p>
