import unreal

lines = []
unreal.EditorLoadingAndSavingUtils.load_map("/Game/Maps/L_TribesArena")
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()

for a in actors:
    if isinstance(a, unreal.Landscape):
        lines.append("landscape_material property : {}".format(a.get_editor_property("landscape_material")))
        comps = a.get_components_by_class(unreal.LandscapeComponent)
        lines.append("component count             : {}".format(len(comps)))
        for c in comps[:2]:
            lines.append("  component {}".format(c.get_name()))
            lines.append("    num_materials      : {}".format(c.get_num_materials()))
            lines.append("    get_material(0)    : {}".format(c.get_material(0)))
            for prop in ["override_material", "material_instances", "mobile_material_interfaces"]:
                try:
                    lines.append("    {:<18} : {}".format(prop, c.get_editor_property(prop)))
                except Exception as e:
                    lines.append("    {:<18} : <unavailable>".format(prop))

# Lighting sanity
for a in actors:
    if isinstance(a, unreal.DirectionalLight):
        lc = a.light_component
        lines.append("sun intensity   : {}".format(lc.get_editor_property("intensity")))
        lines.append("sun units       : {}".format(lc.get_editor_property("intensity_units")))
    if isinstance(a, unreal.SkyLight):
        lines.append("skylight intens : {}".format(a.light_component.get_editor_property("intensity")))

with open(r"C:\Users\a\Documents\Unreal Projects\MyProject\Saved\material_report.txt", "w") as f:
    f.write("\n".join(lines))
