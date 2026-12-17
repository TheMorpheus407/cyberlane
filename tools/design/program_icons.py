#!/usr/bin/env python3
"""Prototype: Program icons generated from the Program definition.

An icon is a small diagram of what the Program does. The same definition always gives the same icon, so anyone who
has learned the grammar can read a build from its icons.

  frame shape      = activation (square: active, circle: passive, hexagon: toggle, double rim: channel)
  rim lines        = price tier (1 to 3)
  main glyph       = delivery (the same shape the Program draws on the ground)
  colour + pattern = damage type or effect family
  tip of the glyph = what happens on hit (burst: area, drop: damage over time)
  badges, left     = added effects, most expensive first, at most three, then "+n" as dots
  pips, bottom     = charges
  mark, right      = what restores a charge (time, hits, last hits, distance)

Writes docs/design/program-icons.html. Render to PNG with headless Chromium (see bottom of file)."""
import html, os

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COL = {"kinetic": "#f2e6c8", "tech": "#3aa0ff", "override": "#a66bff", "heal": "#4be08a", "shield": "#cfd6e6", "utility": "#cfd6e6"}
BG, INK = "#12141c", "#0b0c11"

def pattern(pid, kind, col):
    if kind == "kinetic":   # hatching
        return f'<pattern id="{pid}" width="6" height="6" patternUnits="userSpaceOnUse" patternTransform="rotate(45)"><rect width="6" height="6" fill="{col}" opacity=".18"/><line x1="0" y1="0" x2="0" y2="6" stroke="{col}" stroke-width="2.2"/></pattern>'
    if kind == "tech":      # dot grid, stands in for the hexagon grid
        return f'<pattern id="{pid}" width="7" height="7" patternUnits="userSpaceOnUse"><rect width="7" height="7" fill="{col}" opacity=".18"/><circle cx="3.5" cy="3.5" r="1.7" fill="{col}"/></pattern>'
    if kind == "override":  # displaced blocks
        return f'<pattern id="{pid}" width="14" height="8" patternUnits="userSpaceOnUse"><rect width="14" height="8" fill="{col}" opacity=".18"/><rect x="0" y="1" width="8" height="2.6" fill="{col}"/><rect x="5" y="5" width="9" height="2.2" fill="{col}"/></pattern>'
    return f'<pattern id="{pid}" width="4" height="4" patternUnits="userSpaceOnUse"><rect width="4" height="4" fill="{col}" opacity=".55"/></pattern>'

def frame(act, tier, col):
    out = []
    for i in range(tier):
        inset = 4 + i * 4.5; w = 100 - 2 * inset; sw = 2.6 if i == 0 else 1.4
        if act == "passive":
            out.append(f'<circle cx="50" cy="50" r="{w/2}" fill="{BG if i == 0 else "none"}" stroke="{col}" stroke-width="{sw}"/>')
        elif act == "toggle":
            r = w / 2; pts = " ".join(f"{50 + r * c:.1f},{50 + r * s:.1f}" for c, s in ((1, 0), (.5, .866), (-.5, .866), (-1, 0), (-.5, -.866), (.5, -.866)))
            out.append(f'<polygon points="{pts}" fill="{BG if i == 0 else "none"}" stroke="{col}" stroke-width="{sw}"/>')
        else:
            out.append(f'<rect x="{inset}" y="{inset}" width="{w}" height="{w}" rx="{12 - i * 3}" fill="{BG if i == 0 else "none"}" stroke="{col}" stroke-width="{sw}"/>')
    if act == "channel":   # dashed inner ring: it takes time
        out.append(f'<circle cx="50" cy="50" r="33" fill="none" stroke="{col}" stroke-width="1.6" stroke-dasharray="5 4" opacity=".8"/>')
    return "".join(out)

def glyph(d, fill, col):
    s = f'stroke="{col}" stroke-width="2.4" stroke-linejoin="round" stroke-linecap="round"'
    k, g = d["delivery"], ""
    if k == "line":
        g = f'<polygon points="24,70 30,76 66,40 72,46 76,24 54,28 60,34" fill="{fill}" {s}/>'
        if d.get("pierce"): g += f'<line x1="38" y1="44" x2="56" y2="62" {s} stroke-width="5"/>'
        if d.get("multi"):
            g = f'<g transform="translate(-9,-3) scale(.82)">{g}</g>' + f'<g transform="translate(22,20) scale(.6)" opacity=".85">{g}</g>'
    elif k == "cone":
        g = f'<path d="M26 72 L70 30 A46 46 0 0 1 78 60 Z" fill="{fill}" {s}/>'
    elif k == "ring":
        g = f'<path d="M50 24 A26 26 0 1 0 50.01 24 Z M50 37 A13 13 0 1 1 49.99 37 Z" fill="{fill}" fill-rule="evenodd" {s}/><circle cx="50" cy="50" r="3" fill="{col}"/>'
    elif k == "zone":
        g = f'<circle cx="52" cy="46" r="22" fill="{fill}" {s}/>' + "".join(f'<line x1="{52 + 26 * a}" y1="{46 + 26 * b}" x2="{52 + 31 * a}" y2="{46 + 31 * b}" {s}/>' for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)))
    elif k == "target":
        g = f'<circle cx="52" cy="46" r="20" fill="none" {s}/><circle cx="52" cy="46" r="8" fill="{fill}" {s}/>' + "".join(f'<line x1="{52 + 14 * a}" y1="{46 + 14 * b}" x2="{52 + 27 * a}" y2="{46 + 27 * b}" {s}/>' for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1)))
    elif k == "self":
        g = f'<circle cx="52" cy="46" r="22" fill="{fill}" {s} stroke-dasharray="3 5"/><circle cx="52" cy="46" r="7" fill="{col}"/>'
    elif k == "dash":
        g = "".join(f'<polyline points="{28 + i * 15},66 {46 + i * 15},46 {28 + i * 15},26" fill="none" {s} stroke-width="{5 - i}" opacity="{.45 + i * .27}"/>' for i in range(3))
    elif k == "blink":
        g = f'<polyline points="34,28 26,28 26,66 34,66" fill="none" {s}/><polyline points="68,28 76,28 76,66 68,66" fill="none" {s}/><line x1="40" y1="47" x2="62" y2="47" {s} stroke-dasharray="2 6"/><circle cx="68" cy="47" r="5" fill="{col}"/>'
    elif k == "onhit":
        g = f'<path d="M30 62 L58 34 L68 44 L40 72 Z" fill="{fill}" {s}/><line x1="66" y1="22" x2="66" y2="34" {s}/><line x1="60" y1="28" x2="72" y2="28" {s}/>'
    elif k == "summon":
        g = f'<polygon points="52,22 72,62 32,62" fill="{fill}" {s}/><rect x="36" y="64" width="32" height="7" fill="{col}"/>'
    tip = d.get("tip")
    if tip == "burst":
        pts = " ".join(f"{74 + (9 if i % 2 == 0 else 4) * __import__('math').cos(i * .785):.1f},{26 + (9 if i % 2 == 0 else 4) * __import__('math').sin(i * .785):.1f}" for i in range(8))
        g += f'<polygon points="{pts}" fill="{col}" stroke="{INK}" stroke-width="1.2"/>'
    elif tip == "drop":
        g += f'<path d="M74 16 C80 26 82 30 74 34 C66 30 68 26 74 16 Z" fill="{col}" stroke="{INK}" stroke-width="1.2"/>'
    return g

def badge(kind, x, y, col):
    s = f'stroke="{INK}" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round" fill="none"'
    inner = {"slow": f'<polyline points="{x-4},{y-3} {x},{y+1} {x+4},{y-3}" {s}/><polyline points="{x-4},{y+1} {x},{y+5} {x+4},{y+1}" {s}/>',
             "stun": f'<polygon points="{x},{y-5} {x+1.6},{y-1.5} {x+5},{y-1.5} {x+2.3},{y+1} {x+3.3},{y+5} {x},{y+2.6} {x-3.3},{y+5} {x-2.3},{y+1} {x-5},{y-1.5} {x-1.6},{y-1.5}" fill="{INK}"/>',
             "root": f'<line x1="{x}" y1="{y-5}" x2="{x}" y2="{y+4}" {s}/><line x1="{x-5}" y1="{y+4}" x2="{x+5}" y2="{y+4}" {s}/>',
             "pull": f'<path d="M{x+4} {y-4} L{x-2} {y-4} A4 4 0 0 0 {x-2} {y+4} L{x+1} {y+4}" {s}/>',
             "push": f'<line x1="{x-5}" y1="{y}" x2="{x+4}" y2="{y}" {s}/><polyline points="{x+1},{y-4} {x+5},{y} {x+1},{y+4}" {s}/>',
             "mark": f'<circle cx="{x}" cy="{y}" r="4.2" {s}/><circle cx="{x}" cy="{y}" r="1.4" fill="{INK}"/>',
             "heal": f'<line x1="{x}" y1="{y-5}" x2="{x}" y2="{y+5}" {s} stroke-width="2.6"/><line x1="{x-5}" y1="{y}" x2="{x+5}" y2="{y}" {s} stroke-width="2.6"/>',
             "shield": f'<path d="M{x-4.5} {y-4.5} L{x+4.5} {y-4.5} L{x+4.5} {y} Q{x+4.5} {y+4} {x} {y+6} Q{x-4.5} {y+4} {x-4.5} {y} Z" {s}/>',
             "silence": f'<line x1="{x-4}" y1="{y-4}" x2="{x+4}" y2="{y+4}" {s}/><line x1="{x+4}" y1="{y-4}" x2="{x-4}" y2="{y+4}" {s}/>'}[kind]
    return f'<circle cx="{x}" cy="{y}" r="8.2" fill="{col}" stroke="{INK}" stroke-width="1.5"/>{inner}'

def recharge(kind, col):
    x, y = 84, 84; s = f'stroke="{col}" stroke-width="1.8" stroke-linecap="round" fill="none"'
    inner = {"time": f'<circle cx="{x}" cy="{y}" r="5.5" {s}/><polyline points="{x},{y-3.5} {x},{y} {x+2.6},{y+1.5}" {s}/>',
             "hit": f'<circle cx="{x}" cy="{y}" r="2" fill="{col}"/>' + "".join(f'<line x1="{x+3.5*a}" y1="{y+3.5*b}" x2="{x+6.5*a}" y2="{y+6.5*b}" {s}/>' for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1))),
             "lasthit": f'<polygon points="{x},{y-6} {x+5},{y} {x},{y+6} {x-5},{y}" {s}/><circle cx="{x}" cy="{y}" r="1.6" fill="{col}"/>',
             "distance": f'<ellipse cx="{x-3}" cy="{y+2}" rx="2.3" ry="3.6" fill="{col}"/><ellipse cx="{x+3}" cy="{y-2}" rx="2.3" ry="3.6" fill="{col}"/>'}[kind]
    return f'<circle cx="{x}" cy="{y}" r="9.5" fill="{BG}" stroke="{INK}" stroke-width="1.5"/>{inner}'

def icon(d, uid, size=132):
    col = COL[d["type"]]; pid = f"p{uid}"
    parts = [f'<defs>{pattern(pid, d["type"], col)}</defs>', frame(d["activation"], d.get("tier", 1), col), glyph(d, f"url(#{pid})", col)]
    eff = d.get("effects", [])
    for i, e in enumerate(eff[:3]): parts.append(badge(e, 17, 22 + i * 18, col))
    for i in range(max(0, len(eff) - 3)): parts.append(f'<circle cx="{13 + i * 6}" cy="76" r="2" fill="{col}"/>')
    n = d.get("charges", 1)
    if n > 1:
        for i in range(n): parts.append(f'<rect x="{36 + i * 8 - (n - 4) * 0}" y="85" width="5.5" height="6.5" rx="1" fill="{col}" stroke="{INK}" stroke-width="1"/>')
    parts.append(recharge(d.get("recharge", "time"), col))
    return f'<svg viewBox="0 0 100 100" width="{size}" height="{size}">{"".join(parts)}</svg>'

EXAMPLES = [
 ("Plain skillshot", "line of Tech damage, recharges over time",
  dict(activation="active", delivery="line", type="tech", tier=1)),
 ("... made piercing, with a slow", "same Program after an upgrade: pierce and slow added, price tier 2",
  dict(activation="active", delivery="line", type="tech", tier=2, pierce=True, effects=["slow"])),
 ("... exploding on hit", "the line now bursts into an area and slows",
  dict(activation="active", delivery="line", type="tech", tier=2, tip="burst", effects=["slow"])),
 ("Point-and-click stun", "targeted, cannot be dodged, expensive: tier 3",
  dict(activation="active", delivery="target", type="tech", tier=3, effects=["stun"])),
 ("Override cone with burn", "cone that ignores defences and leaves damage over time",
  dict(activation="active", delivery="cone", type="override", tier=3, tip="drop")),
 ("Root zone, two charges", "circle at a point, roots, two charges restored by last hits",
  dict(activation="active", delivery="zone", type="tech", tier=2, effects=["root"], charges=2, recharge="lasthit")),
 ("On-hit Daemon", "passive: every basic attack marks, three marks trigger a burst",
  dict(activation="passive", delivery="onhit", type="kinetic", tier=2, tip="burst", effects=["mark"])),
 ("Dash, three charges", "Kinetic dash, charges come back by walking",
  dict(activation="active", delivery="dash", type="kinetic", tier=2, charges=3, recharge="distance")),
 ("Blink", "short teleport, one charge, long time recharge, top price tier",
  dict(activation="active", delivery="blink", type="utility", tier=3)),
 ("Healing aura, toggle", "toggle: heals allies around the caster while on",
  dict(activation="toggle", delivery="self", type="heal", tier=2, effects=["heal"])),
 ("Shield on hit taken", "passive: grants a shield, recharged by hits",
  dict(activation="passive", delivery="self", type="shield", tier=1, effects=["shield"], recharge="hit")),
 ("Channelled Override ring", "channel around the caster, pulls and silences",
  dict(activation="channel", delivery="ring", type="override", tier=3, effects=["pull", "silence"])),
 ("Turret", "summons a turret, two charges",
  dict(activation="active", delivery="summon", type="kinetic", tier=2, charges=2)),
 ("The big one from the spec", "five piercing shots that mark, slow, burn and push: three badges, two more as dots",
  dict(activation="active", delivery="line", type="override", tier=3, pierce=True, multi=True, tip="drop", effects=["mark", "slow", "push", "stun", "root"], charges=3, recharge="hit")),
]

def page():
    cells = []
    for i, (name, note, d) in enumerate(EXAMPLES):
        cells.append(f'<div class="c">{icon(d, i)}<div class="s">{icon(d, 100 + i, 40)}</div><b>{html.escape(name)}</b><span>{html.escape(note)}</span></div>')
    return f'''<!doctype html><meta charset="utf-8"><title>Program icons</title>
<style>body{{margin:0;background:#1b1e2a;color:#d7dae6;font:15px/1.35 system-ui,sans-serif;padding:28px 30px}}
h1{{font-size:24px;margin:0 0 6px}} p{{margin:0 0 20px;color:#9aa0b6;max-width:1100px}}
.g{{display:grid;grid-template-columns:repeat(7,1fr);gap:22px 18px}} .c{{display:flex;flex-direction:column;align-items:flex-start;position:relative}}
.c b{{margin-top:8px;font-size:15px}} .c span{{color:#9aa0b6;font-size:12.5px}} .s{{position:absolute;left:140px;top:92px}}</style>
<h1>Program icons, generated from the definition</h1>
<p>Frame shape = activation. Rim lines = price tier. Main glyph = delivery. Colour and pattern = damage type. Tip of the glyph = what happens on hit.
Badges on the left = added effects. Pips at the bottom = charges. Mark at the bottom right = what restores a charge. The small copy shows the icon at hotbar size.</p>
<div class="g">{"".join(cells)}</div>'''

if __name__ == "__main__":
    out = os.path.join(ROOT, "docs/design/program-icons.html"); os.makedirs(os.path.dirname(out), exist_ok=True)
    open(out, "w").write(page()); print(out)
    # chromium --headless --hide-scrollbars --window-size=1500,640 --screenshot=docs/design/program-icons.png file://$PWD/docs/design/program-icons.html
