"""
Removes the imported armour textures and their Tripo material instances.

The mesh material slots are repointed at a plain engine material BEFORE anything is deleted, so
no mesh is left referencing a missing asset. The source FBX files are untouched, so re-running
import_character.py restores the textured versions.
"""

import unreal

MESH_DIR = "/Game/Tribes/Characters/Meshes"
PLAIN_MATERIAL = "/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"
REPORT = r"C:\Users\a\Documents\Unreal Projects\MyProject\Saved\strip_report.txt"

lines = []
plain = unreal.load_asset(PLAIN_MATERIAL)
lines.append("plain material: {}".format(plain))

asset_paths = unreal.EditorAssetLibrary.list_assets(MESH_DIR, recursive=True, include_folder=False)

meshes = []
doomed = []

for path in asset_paths:
    name = path.split("/")[-1].split(".")[0]
    if name.startswith("Color_") or name.startswith("NormalGL_") or name.startswith("tripo_material_"):
        doomed.append(path)
    else:
        asset = unreal.load_asset(path)
        if isinstance(asset, unreal.StaticMesh):
            meshes.append((path, asset))

# ---- 1. Repoint every mesh material slot at the plain material
lines.append("")
lines.append("=== REPOINTING MESH MATERIALS ===")
for path, mesh in meshes:
    slots = mesh.get_editor_property("static_materials")
    for slot in slots:
        slot.set_editor_property("material_interface", plain)
    mesh.set_editor_property("static_materials", slots)

    unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    lines.append("  {}: {} slot(s) -> BasicShapeMaterial".format(mesh.get_name(), len(slots)))

# ---- 2. Delete the textures and material instances
lines.append("")
lines.append("=== DELETING TEXTURES / MATERIAL INSTANCES ===")
deleted = 0
failed = []
for path in doomed:
    if unreal.EditorAssetLibrary.delete_asset(path):
        deleted += 1
    else:
        failed.append(path)

lines.append("  deleted : {} of {}".format(deleted, len(doomed)))
if failed:
    lines.append("  FAILED  :")
    for path in failed:
        lines.append("    {}".format(path))

# ---- 3. Confirm what survives
lines.append("")
lines.append("=== REMAINING IN {} ===".format(MESH_DIR))
for path in unreal.EditorAssetLibrary.list_assets(MESH_DIR, recursive=True, include_folder=False):
    lines.append("  {}".format(path))

with open(REPORT, "w") as f:
    f.write("\n".join(lines))

unreal.log("Strip report written to {}".format(REPORT))
