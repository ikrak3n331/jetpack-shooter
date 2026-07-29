"""Diagnostic pass over the generated arena. Read-only. Writes a report file."""

import math
import unreal

MAP = "/Game/Maps/L_TribesArena"
REPORT = r"C:\Users\a\Documents\Unreal Projects\MyProject\Saved\map_report.txt"

EXTENT_UU = 100800.0
ORIGIN_XY = -EXTENT_UU * 0.5

lines = []


def out(text):
    lines.append(text)


def world_to_uv(loc):
    return ((loc.x - ORIGIN_XY) / EXTENT_UU, (loc.y - ORIGIN_XY) / EXTENT_UU)


unreal.EditorLoadingAndSavingUtils.load_map(MAP)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()

out("=== ACTOR CENSUS ({} total) ===".format(len(actors)))
counts = {}
for a in actors:
    counts[type(a).__name__] = counts.get(type(a).__name__, 0) + 1
for name in sorted(counts):
    out("  {:<30} {}".format(name, counts[name]))

out("")
out("=== LANDSCAPE ===")
for a in actors:
    if isinstance(a, unreal.Landscape):
        comps = a.get_components_by_class(unreal.LandscapeComponent)
        origin, extent = a.get_actor_bounds(False)
        out("  landscape components : {}  (expect 16)".format(len(comps)))
        out("  actor scale          : {}".format(a.get_actor_scale3d()))
        out("  bounds origin        : ({:.0f}, {:.0f}, {:.0f})".format(origin.x, origin.y, origin.z))
        out("  bounds extent        : ({:.0f}, {:.0f}, {:.0f})".format(extent.x, extent.y, extent.z))
        out("  world Z range        : {:.0f} .. {:.0f}".format(origin.z - extent.z, origin.z + extent.z))
        out("  world XY span        : {:.0f} x {:.0f} uu  ({:.2f} x {:.2f} km)".format(
            extent.x * 2, extent.y * 2, extent.x * 2 / 100000.0, extent.y * 2 / 100000.0))
        out("  landscape material   : {}".format(a.get_editor_property("landscape_material")))

out("")
out("=== FLAGS ===")
for a in actors:
    if isinstance(a, unreal.TribesFlag):
        loc = a.get_actor_location()
        u, v = world_to_uv(loc)
        terrain = unreal.TribesMapBuilder.sample_terrain_height(u, v)
        out("  {:<12} team={:<16} z={:.0f}  terrain={:.0f}  above terrain={:.0f}uu".format(
            a.get_actor_label(), str(a.get_editor_property("team")), loc.z, terrain, loc.z - terrain))

out("")
out("=== PLAYER STARTS ===")
starts = [a for a in actors if isinstance(a, unreal.PlayerStart)]
for s in sorted(starts, key=lambda x: x.get_actor_label()):
    loc = s.get_actor_location()
    u, v = world_to_uv(loc)
    terrain = unreal.TribesMapBuilder.sample_terrain_height(u, v)
    out("  {:<16} tag={:<6} z={:.0f}  terrain={:.0f}  above terrain={:.0f}uu".format(
        s.get_actor_label(), str(s.get_editor_property("player_start_tag")), loc.z, terrain, loc.z - terrain))

out("")
out("=== TERRAIN PROFILE: centre line, blue base -> red base ===")
prof = []
for i in range(0, 101):
    u = i / 100.0
    prof.append(unreal.TribesMapBuilder.sample_terrain_height(u, 0.5))
out("  height min {:.0f}uu  max {:.0f}uu  relief {:.0f}uu".format(min(prof), max(prof), max(prof) - min(prof)))

step = 0.01
slopes = []
for i in range(100):
    dz = prof[i + 1] - prof[i]
    slopes.append(math.degrees(math.atan2(abs(dz), step * EXTENT_UU)))
out("  slope  min {:.1f}deg  max {:.1f}deg  mean {:.1f}deg".format(
    min(slopes), max(slopes), sum(slopes) / len(slopes)))

steep = sum(1 for s in slopes if s > 8.0)
out("  segments steeper than 8deg (good ski runs): {} of {}".format(steep, len(slopes)))

out("")
out("  profile (uu, every 5%):")
row = "   "
for i in range(0, 101, 5):
    row += "{:>7.0f}".format(prof[i])
out(row)

out("")
out("=== WORLD SETTINGS ===")
ws = unreal.EditorLevelLibrary.get_editor_world().get_world_settings()
gm = ws.get_editor_property("default_game_mode")
out("  default game mode: {}".format(gm))

with open(REPORT, "w") as f:
    f.write("\n".join(lines))

unreal.log("Report written to {}".format(REPORT))
