# Mega Man X: Command Mission

This private GameCube title uses [gcnllr](https://github.com/mstan/gcnllr)
and the shared recomp-ui launcher. It targets the original USA disc
(`GXRE08`, revision 0). Select the matching disc image and GameCube IPL
in the launcher.

## Playing

You supply your own Mega Man X: Command Mission (USA) disc image as a full
1,459,978,240-byte ISO (Redump SHA-1
`98fafeb1fbe04dfec9a4ff1d0c159627bb288aad`). The launcher verifies it and
builds nothing from any other copy of the game.

This first version presents the game as the original does.

Memory cards live in the launcher profile. A card or `.gci` save chosen with
**Browse** under Memory Card A or B is copied into a new card image there,
so a downloaded save can be loaded from the game's Load screen.

## Status

Milestone 1 (faithful port) is complete. Checked on the development build:
boot, the opening movie and cutscenes, the first area, normal battles
(attacks, sub weapons, Defense, results), the field menu, and a late-game
save (Scenario 10) loading from Memory Card A into the hub. The game renders
every 60 Hz field and stays native after boot. Widescreen, frame
interpolation, internal resolution and the GBA link radar are milestone 2.

## Developer build

Initialize the submodules recursively. Use the engine's Windows build
environment and keep the work and cache directories outside this checkout.
The firmware directory contains the original `ipl.bin`, `dsp_rom.bin` and
`dsp_coef.bin`. Set the paths below to your own inputs and output directories.

```powershell
git submodule update --init --recursive
python gcnllr/tools/title.py --title title.json build --quality release --disc "$disc" --bios "$firmware" --work-root "$work" --cache "$cache" --jobs $jobs
python gcnllr/tools/title.py --title title.json package --work-root "$work" --output "$output"
```

The engine verifies the disc and boot regions against `title.json` and
generates native code from the original executable. No public
decompilation exists for this game, so there is no annotation overlay. The
`function_native` addresses are the SDK's PADRead entry, the
`bl OSSaveContext` site in SelectThread and OSLoadContext's final `rfi`,
located by comparison with a verified SDK build.

## Credits

Generated code, extracted data, firmware, recordings and memory cards stay
outside this repository.
