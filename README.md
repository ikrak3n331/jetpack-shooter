# Jetpack Shooter

A Tribes-style first-person shooter in Unreal Engine 5.8: momentum skiing, jetpacks, and
capture-the-flag over a generated arena.

This repository is **source only**. `Content/` is deliberately not tracked — see
[What is not backed up](#what-is-not-backed-up).

## Mechanics

**Skiing** (hold `Space`) removes ground friction and braking, then projects gravity onto the floor
plane and applies it as acceleration. Downhill builds speed, uphill bleeds it, and momentum carries
across terrain. Ground velocity is not flattened while skiing, so crests and the base ramps launch
you. Strafing carves: it rotates your momentum toward that side while preserving its magnitude, so
you can pick a line but cannot strafe yourself faster.

**Jetpack** (hold `Right Mouse`) fires an ignition burst for an immediate pop, then sustained upward
thrust. Holding a movement direction while jetting applies horizontal thrust, so air mobility costs
energy rather than being free. Energy regenerates when the jetpack is off, slightly faster while
skiing, which is what makes ski-jet chaining sustainable.

Every feel-related number is `EditDefaultsOnly` on `UTribesMovementComponent`, so it can be tuned in
the editor without recompiling.

## Layout

| Path | Contents |
| --- | --- |
| `Source/MyProject/` | Runtime gameplay: movement, character, CTF, game mode, HUD |
| `Source/MyProjectEditor/` | Map generator and automation tests (editor-only) |
| `Scripts/` | Python entry points for the editor commandlet |
| `Config/` | Project settings, including default map and game mode |

## Restoring a working project

1. Clone, and open `MyProject.uproject`. Unreal will offer to rebuild the missing modules — accept.
2. Regenerate the arena:

   ```
   UnrealEditor-Cmd.exe MyProject.uproject -run=pythonscript -script="Scripts/build_tribes_map.py"
   ```

   The terrain comes from a fixed-seed height function, so this reproduces the identical map every
   time. It writes `/Game/Maps/L_TribesArena` and generates the terrain material and its textures.

3. Re-import the character armour (optional) by pointing `Scripts/import_character.py` at the
   source FBX set and running it the same way.

## Tests

```
UnrealEditor-Cmd.exe MyProject.uproject -ExecCmds="Automation RunTests Tribes.; Quit" -unattended -nopause
```

Covers ski acceleration, carving, jetpack thrust and energy, the out-of-bounds barrier, and that the
generated terrain actually contains skiable grades.

## What is not backed up

`Content/` is untracked, so this repository does **not** contain:

- **Hand edits to the map.** The generator overwrites `L_TribesArena` and only reproduces what the
  code describes. Anything sculpted or moved in the editor lives only in `Content/` and is lost.
- **The armour meshes.** Recoverable only from the original FBX set.
- **Template content** that ships with the Unreal First Person template.

## Known issues

- Armour meshes are ~1M triangles each (~5.8M per character) and need decimating before this is
  viable in a real match; the engine already warns about ray tracing geometry memory.
- Armour pieces attach rigidly to bones, so limbs do not deform at the elbow or knee.
- Armour proportions still need a tuning pass — the pieces are each normalised in their own space
  rather than authored to a shared character rig.
- No AI: the "enemy" is currently just another spawn of the player character.
