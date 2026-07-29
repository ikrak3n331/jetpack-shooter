"""Imports the modular armour FBX set and reports each piece's pivot and bounds."""

import os
import unreal

SRC = r"C:\Users\a\Downloads\shape"
DEST = "/Game/Tribes/Characters/Meshes"
REPORT = r"C:\Users\a\Documents\Unreal Projects\MyProject\Saved\character_report.txt"

lines = []
tasks = []

for filename in sorted(os.listdir(SRC)):
    if not filename.lower().endswith(".fbx"):
        continue

    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SRC, filename))
    task.set_editor_property("destination_path", DEST)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("replace_existing", True)

    options = unreal.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_textures", True)
    options.set_editor_property("import_materials", True)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)

    sm_data = options.static_mesh_import_data
    sm_data.set_editor_property("combine_meshes", True)
    sm_data.set_editor_property("generate_lightmap_u_vs", False)
    sm_data.set_editor_property("auto_generate_collision", False)
    sm_data.set_editor_property("convert_scene", True)

    task.set_editor_property("options", options)
    tasks.append(task)

unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

lines.append("=== IMPORTED STATIC MESHES ===")

for task in tasks:
    for path in task.get_editor_property("imported_object_paths"):
        asset = unreal.load_asset(path)
        if not isinstance(asset, unreal.StaticMesh):
            lines.append("  {} -> {} (not a StaticMesh)".format(path, type(asset).__name__))
            continue

        bounds = asset.get_bounds()
        origin = bounds.origin
        ext = bounds.box_extent

        lines.append("")
        lines.append("  {}".format(asset.get_name()))
        lines.append("    triangles : {}".format(asset.get_num_triangles(0)))
        lines.append("    materials : {}".format(asset.get_num_sections(0)))
        lines.append("    pivot->centre : ({:.1f}, {:.1f}, {:.1f})".format(origin.x, origin.y, origin.z))
        lines.append("    extent        : ({:.1f}, {:.1f}, {:.1f})".format(ext.x, ext.y, ext.z))
        lines.append("    world Z span  : {:.1f} .. {:.1f}".format(origin.z - ext.z, origin.z + ext.z))
        lines.append("    height        : {:.1f} uu".format(ext.z * 2))

with open(REPORT, "w") as f:
    f.write("\n".join(lines))

unreal.log("Character import report written to {}".format(REPORT))
