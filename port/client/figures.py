#!/usr/bin/env python3
# Writes content/figures.json (figure id -> display name) from the figures' runtime table
# (art/models/operatives/operatives_table.json), so that the client reads the names from content/ like every other
# table and needs nothing of art/ at run time. Run again when a figure is added: python3 port/client/figures.py
import json
import pathlib

root = pathlib.Path(__file__).resolve().parents[2]
table = json.loads((root / "art/models/operatives/operatives_table.json").read_text())
labels = {key: figure["label"] for key, figure in table["figures"].items() if isinstance(figure.get("label"), str)}
(root / "content/figures.json").write_text(json.dumps(labels, indent=2) + "\n")
print(len(labels), "figures")
