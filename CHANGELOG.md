# Changelog

Every value is listed old → new on the [Vanilla+ patch notes](https://telair-jc.github.io/helldivers-hotfixer/vanilla-plus.html), which cover just Gunplay Governor and Arsenal Augmenter. The [Complete patch notes](https://telair-jc.github.io/helldivers-hotfixer/) cover the whole modpack. "Old" is the game's own value.

## 0.9.8 (beta)

- No changes, revision changed to keep parity with modpack

## 0.9.7 (beta)

- The primary weapons that this mod gives levels now show their XP bar at the end of a mission, before the secondary weapon's: M90A Shotgun, StA-11 SMG, StA-52 Assault Rifle, M7S SMG, MA5C Assault Rifle, PLAS-39 Accelerator Rifle and R/40-K Hot-Shot Marksman Rifle. They already got the XP; only the bar was missing. Tested in a solo mission with the Hot-Shot.

## 0.9.6 (beta)

- The secondary weapon's XP bar now also plays at the end of a co-op mission. Tested solo; co-op testing is still to come.
- PLAS-39 Accelerator Rifle: fixed it getting no mission XP
- Newer HellForge versions now warn on the Mods page when Gunplay Governor is missing or switched off, since the two are required together
- Much shorter log: lines left over from testing are gone

## 0.9.5 (beta)

- LAS-22 Shear (Helldrivers Warbond mod): starts at level 1, and its heat sinks unlock with its levels (High Capacity at level 13 for 7,000 requisition, Rapid at level 24 for 25,000). Applied only while that mod is on.
- The secondary weapon's XP bar now plays after the primary weapon's at the end of a mission, with sound (solo only)
- Mission XP now goes to the secondary weapon you had equipped, even if you never drew it
- Fixed attachments picked for the P-19 Redeemer, P-2 Peacemaker, P-113 Verdict and P-69 Veto going back to the default after a restart
- Fixed a case where an attachment turned into a purple question mark after a mission
- Fixed grenade cards in the Armory showing a weapon's level
- The catalogue files are replaced more safely: if saving fails, the old file stays as it was

## 0.9.1 (beta)

- Bugfixes related to attachments from mod-created LAS-55 Partisan and CE-96 Lasgun

## 0.9.0 (beta)

Initial release. Arsenal Augmenter is the attachments mod of the Helldivers Hotfixer Modpack: more weapon customization (unlocks, level progression, camos, attachment picks and repositioned sights), plus every change to muzzle devices, underbarrel attachments and optics and the ergonomics of magazines. Required together with Gunplay Governor.

### Weapon customization
- More of the game's own attachments on primary and secondary weapons, each with its own unlock level and requisition cost, through the same armory menu (3 'new' underbarrel attachments from the game files included)
- Secondary weapons get their own level progression, mission experience, camo support and some appropriate attachment options
- Out-of-universe primary weapons get their own level progression, mission experience, camo support and occasionally some theme-appropriate attachment options
- The weapons with their own level progression start at level 1 in the profile, as the game's own weapons do (level 1 holds only the default attachments); a level the profile already holds is never changed
- The P-41 Ombudsman and an unlabelled secondary that the game's data holds, neither fully supported by HellForge yet, are left out of the Armory's secondary list; one that is equipped stays in it until another weapon is equipped
- The Extended Fastreload and Standard Fastreload magazines show as Extended Fast Magazine and Short Fast Magazine

### Weapons other mods add
- The CE-96 Lasgun (HELLDIVERS X DUNE warbond mod) and the R-40 Sightliner (Scope of Authority) are only handled when the mod that adds them is on
- With either mod off, this mod does not ask the game about that weapon at all, and the game starts and reaches the ship normally
- A weapon that is not in the game this session is left alone: it gets no profile level, and the log says how many were left out

### Weapon patterns
- Three patterns added to the game: Helldiver Camo, Quicksilver and Quicksilver Camo, on every weapon that offers Arctic Camo (free from the first mastery level on the game's own weapons; at Arctic Camo's level and price on this mod's own weapons)
- The camo repaint of the Senator, Ultimatum, Re-Educator, Breacher, Missile Pistol and SOCOM skips an attachment that is no longer on the weapon (an optic that was swapped out)
- The camo repaint also covers the P-19 Redeemer, P-113 Verdict and P-2 Peacemaker: their magazines are painted with the camo
- Weapon patterns reorganized: every weapon lists them in the same order (Default, Helldiver, Helldiver Camo, Quicksilver, Quicksilver Camo, Arctic, Arctic Camo, Desert, Desert Camo, Forest, Forest Camo, Urban, Urban Camo, Venus, Night); camos other mods add follow Night

### Positions and animations
- Sights and attachments repositioned on several weapons to improve weapon look and feel (joint offsets in the mod's data patch)
- Adjustments to rails and animations on some weapons to support more attachment options, and numerous small graphics adjustments

### Muzzle devices
- Compensators (1.25 → 1.0), muzzle brakes (1.2 → 1.0), the Drake muzzle brake (1.5 → 1.0), weapon-specific muzzle brakes (1.2 → 1.0) and the 10g duckbill (1.25 → 1.0): no sway penalty
- Flash hiders: sway 1.1 → 1.0, ergonomics −3 → −5
- Focusing lens: ergonomics −6 → −5

### Underbarrel attachments
- Flashlights and laser sights no longer cost ergonomics, the combined grips got lighter, and the angled foregrips settle on a sway of 0.8. Per-attachment values are in the patch notes.
- AR-23 Liberator, Advanced Angled Foregrip: sway 0.5 → 0.9, ergonomics +8 → +5
- AR-23 Liberator, 45-Degree Vertical Foregrip: horizontal climb and recoil 1.25 → 0.8, vertical climb 0.85 → 0.8, sway 0.95 → 1.2, ergonomics +12 → −5
- AR-23 Liberator, Advanced Vertical Foregrip: vertical climb and recoil 0.7 → 0.9, ergonomics −8 → 0

### Optics
- LAS-58 Talon: No Optics is not offered, because the Pistol Reflex Sight is part of the weapon
- Helghast 10x sniper scope (PLAS-39 Accelerator Rifle): ergonomics −9 → none

### Magazine ergonomics
- AR-23 Liberator family (shared magazines): Drum −15 → −10
- AR-23A Liberator Carbine: Drum −15 → −10
- AR-59 Suppressor: Drum −15 → −10
- R-72 Censor: Short (default) +3 → +0; Extended −8 → −10
- R-4 Hyena: Short +11 → +10
- MP-98 Knight: Extended −15 → −10
- SMG-37 Defender: Drum −15 → −10
- SMG-72 Pummeler: Drum −15 → −10
- SMG/FLAM-34 Stoker: Extended (default) −5 → −10; Drum −15 → −20
- SMG-203 Gallant: Extended −15 → −10
- SG-225 Breaker: Drum −15 → −10
- SG-225SP Breaker Spray&Pray: Short +5 → +10
- SG-225IE Breaker Incendiary: Drum (default) −15 → −10
- LAS-12 Sai: High Dissipation −7 → −10
- P-19 Redeemer: Standard −8 → none
