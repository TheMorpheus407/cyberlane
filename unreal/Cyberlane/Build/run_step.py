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

import unreal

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
