"""
Regenerates the Tribes arena level.

Run from the editor's Python console with:
    exec(open(r"<project>/Scripts/build_tribes_map.py").read())

or headless with:
    UnrealEditor-Cmd.exe <project>.uproject -run=pythonscript -script="<this file>"

The terrain is deterministic, so this always produces the same map. It OVERWRITES
/Game/Maps/L_TribesArena, so make hand edits after generating, not before.
"""

import unreal

result = unreal.TribesMapBuilder.build_tribes_map()

if result:
    unreal.log("Tribes arena built and saved to /Game/Maps/L_TribesArena")
else:
    unreal.log_error("Tribes arena build FAILED - see the log above for the cause")
