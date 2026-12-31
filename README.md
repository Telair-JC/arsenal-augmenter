# Arsenal Augmenter

Gives you more options to customize your weapons, without leaving the design space of original Helldivers 2. Secondary options get access to customization and level progression through the same menu you're used to. Primary and secondary weapons gain access to more of the game's own attachments, including 3 'new' underbarrel attachments from the game files.

Part of the **Helldivers Hotfixer Modpack**, a set of HellForge mods for Helldivers 2 ([github.com/Telair-JC/helldivers-hotfixer](https://github.com/Telair-JC/helldivers-hotfixer)). Required together with Gunplay Governor. Included in: Complete Experience and Vanilla+ Experience.

**Version 0.9.8 (beta).** Patch notes: [Complete](https://telair-jc.github.io/helldivers-hotfixer/complete.html), [Vanilla+](https://telair-jc.github.io/helldivers-hotfixer/vanilla-plus.html). Per-mod changes: [CHANGELOG.md](CHANGELOG.md).

## What it does

- Secondary weapons get their own level progression, gain experience at the end of missions, have camo support, and some appropriate attachment options to improve usability.
- Out-of-universe primary weapons gain their own level progression, mission experience, camo support, and occasionally some theme-appropriate attachment options.
- Adds three weapon camos, Helldiver Camo, Quicksilver and Quicksilver Camo, to every weapon that offers Arctic Camo: free from the first mastery level on the game's own weapons, and at Arctic Camo's level and price on this mod's own weapons.
- Puts every weapon's paint cards in one order in the Armory: Default, Helldiver, Helldiver Camo, Quicksilver, Quicksilver Camo, Arctic, Arctic Camo, Desert, Desert Camo, Forest, Forest Camo, Urban, Urban Camo, Venus, Night. Camos that other mods add follow Night.
- The CE-96 Lasgun (HELLDIVERS X DUNE warbond mod) starts with no optic, underbarrel or muzzle attachment, and the LAS-55 Partisan (Laser DMR mod) starts with no muzzle attachment.
- The LAS-22 Shear (Helldrivers Warbond mod) starts at level 1 and shows each heat sink once: the High Capacity unlocks at level 13 for 7,000 requisition and the Rapid at level 24 for 25,000.
- The secondary weapon's XP bar plays after the primary weapon's at the end of a mission, with the game's own sounds, in solo and in co-op.
- The primary weapons that this mod gives levels (M90A, StA-11, StA-52, M7S, MA5C, PLAS-39 and Hot-Shot) show their XP bar at the end of a mission too, before the secondary's.
- Sights and attachments are repositioned on several weapons to improve weapon look and feel.
- Some weapons received adjustments to rails and animations to support more attachment options.
- Numerous small graphics adjustments to make weapons bug-free and act as you'd expect.

## First launch

After you first enable it, close and restart the game once so the new weapon slots are picked up. The first launch also changes the catalogue files described below, after HellForge's backend has already read them, so restart HellForge once as well.

## How it works

The attachment unlocks are rows in your HellForge folder's catalogue (`catalogue\progression-data.json` and `catalogue\item-catalog.json`). Each time a session starts, the code (src/arsenal_augmenter.c) makes the rows it owns match its table and touches nothing else. The first time it changes a file it keeps one copy of that file as it was, next to it (`<file>.arsenal-augmenter-original`). The patch files in data/ hold the joint offsets for sights and attachments. The attachment stat changes (muzzle devices, underbarrel attachments, optics and magazine ergonomics) are in hellforge-stats.json.

The three camos are copies of Arctic Camo with recoloured material tables (hellforge-data.json, which HellForge builds from each player's own copy of the game; src/hotfixer_camos.c adds them as patterns). The game sorts a weapon's customize cards by type and level, and cards that tie come out in no fixed order. src/armory_order.c puts the paint cards in the order above right after that sort, before the screen is shown; every other card stays where it was. If the game's code is not the reviewed build, the order is not touched and the log says so.

## Install

1. Put `arsenal-augmenter-0.9.8.zip` in `<HellForge>\mods` (keep it as the zip).
2. Switch it on on the Mods page.
3. Start a session once, then close and restart the game (and HellForge) once so the new weapon slots are picked up.

### Load order

No order is needed against the pack's other mods. Where two mods change the same stat or file, the one higher up the Mods page wins.

### Co-op

Flagged as a shared gameplay mod: every player in a lobby must run the same copy. HellForge compares gameplay mods between the players and refuses a join when the files differ; MOD SYNC can offer a joiner the host's copy.

## Game files

The release zip holds no copy of the game's own files. It is prepared with HellForge's Prepare for sharing: Arrowhead's bytes are taken out of the patch files and each player's HellForge rebuilds them from their own copy of the game before the mod loads.

## Log

`mod-local.arsenal-augmenter.log` (under the CONSOLE page's log folder). It says which catalogue files changed and which weapons got their slots. slot-layout.txt in the mod's folder is a cache of the slot layout the first launch learns.

## Credits

- Written for the Helldivers Hotfixer Modpack by Telair, against the HellForge SDK headers.
- cJSON (MIT, Dave Gamble) parses the values files; its licence is in cJSON-LICENSE.txt.

## Repo layout

```
arsenal-augmenter/ the mod folder: hellforge-mod.json, hellforge-stats.json, hellforge-data.json (the camo textures), src/ (arsenal_augmenter.c, hotfixer_camos.c, armory_order.c, cJSON), cJSON-LICENSE.txt. data/ (24 patches in 72 files, for the sight and attachment offsets) holds game bytes and is not in the repo; it comes with the release zip.
CHANGELOG.md
LICENSE
```

License: MIT, see `LICENSE`. The game's own resources are Arrowhead's; see *Game files* above.

## Releasing (maintainers)

The patch files hold Arrowhead's own game bytes, so do not upload this folder or a plain zip of it. HellForge's asset kit takes those bytes out and ships your own work plus a recipe.

1. Put the unpacked `arsenal-augmenter` folder (with its `data` folder) in `<HellForge>\mods` and leave it switched off. Remove any zip copy of the same mod: two copies of one id load neither.
2. Run `HellForge.Cli package-mod --mod mods\arsenal-augmenter` from the HellForge folder, or use **Prepare for sharing** in the mod's ⋮ menu, or run `prepare-for-sharing.bat`. Run it from inside `mods`: from outside (with `--out`) the recipe names only Steam's build, while from inside it also names HellForge's pinned game copy, so players need no Steam download. `prepare-for-sharing.bat check` only reports which bytes are the game's.
3. Upload `<HellForge>\exports\arsenal-augmenter-0.9.8.zip` to the Release.

Prepare for sharing refuses to write a zip if the recipe would not rebuild the files exactly.
