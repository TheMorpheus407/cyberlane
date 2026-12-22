"""Runs one script of unreal/Cyberlane/Build inside the headless editor and says in the log whether it ran to its end.

shared_machine.sh starts the editor with -ExecutePythonScript="run_step.py <script.py> [args...]". The script sees its
arguments as if it had been started directly (sys.argv[0] is its own path, __file__ is set, its directory is on the
import path). Its end is logged as CYBERLANE_STEP_OK <script>; an exception, or sys.exit with a code other than 0, as
CYBERLANE_STEP_FAILED <script> after the traceback. An editor that dies on the way (a full graphics card, a signal)
logs neither, and shared_machine.sh tries again.
"""
import os
import runpy
import sys
import traceback
import types

import unreal

_real_unreal = unreal


class _MaterialEditingProxy:
    """Delegates MaterialEditingLibrary, but lets recompile_material pass under -nullrhi (UE 5.9 raises)."""

    def __getattr__(self, name):
        return getattr(_real_unreal.MaterialEditingLibrary, name)

    def recompile_material(self, material):
        try:
            return _real_unreal.MaterialEditingLibrary.recompile_material(material)
        except Exception as error:
            if "no renderer" in str(error):
                _real_unreal.log_warning("CYBERLANE_MATERIAL recompile skipped without renderer: " + str(error))
                return False
            raise


class _UnrealProxy(types.ModuleType):
    def __getattr__(self, name):
        if name == "MaterialEditingLibrary":
            return _MaterialEditingProxy()
        return getattr(_real_unreal, name)


# The scripts run below `import unreal`; hand them this proxy so their material recompiles do not abort on UE 5.9
# when the editor has no renderer (-nullrhi, how a delivery's asset steps run). The cook compiles the shaders.
sys.modules["unreal"] = _UnrealProxy("unreal")

script = os.path.abspath(sys.argv[1])
name = os.path.basename(script)
sys.argv = sys.argv[1:]
sys.path.insert(0, os.path.dirname(script))
try:
    runpy.run_path(script, run_name="__main__")
except SystemExit as stop:
    if stop.code in (None, 0):
        unreal.log("CYBERLANE_STEP_OK " + name)
    else:
        unreal.log_error("CYBERLANE_STEP_FAILED %s (sys.exit %s)" % (name, stop.code))
except BaseException:
    for line in traceback.format_exc().splitlines():
        unreal.log_error(line)
    unreal.log_error("CYBERLANE_STEP_FAILED " + name)
else:
    unreal.log("CYBERLANE_STEP_OK " + name)
