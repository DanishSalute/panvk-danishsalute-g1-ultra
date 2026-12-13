"""Calculates progress from milestones.json and vktest.txt, then writes the charts, ../ROADMAP.md, and the milestones and
updates in ../README.md. The updates come from updates.json, newest first.
usage: python progress/build.py
A milestone's percentage is its finished items divided by all its items. M3 uses real test results instead.
The overall figure is the plain average of the milestones. Never edit a percentage by hand."""
import json, os
from xml.sax.saxutils import escape
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
data = json.load(open(here + "/milestones.json", encoding="utf-8"))
tests = [l.split() for l in open(here + "/vktest.txt", encoding="utf-8") if l.strip()]
WORD = {"done": "Done", "doing": "In progress", "todo": "To do"}
for m in data["milestones"]:
    if "vktest" in m:
        m["done"], m["all"] = sum(r == "pass" for _, r in tests), m["vktest"]["target"]
        m["items"] = [{"t": f"`{n}`", "s": "todo", "proof": f"result: {r}"} for n, r in tests if r != "pass" and n != m["vktest"]["not_counted"]]
        assert len(m["items"]) == m["all"] - m["done"], "the list does not match the count"
        m["next"] = f"{m['all'] - m['done']} checks left"
    else:
        m["done"], m["all"] = sum(i["s"] == "done" for i in m["items"]), len(m["items"])
        for i in m["items"]:
            assert i["s"] in WORD and (i["s"] != "done" or i["proof"]), f"a finished item needs proof: {i['t']}"
        left = [i["t"] for i in m["items"] if i["s"] == "doing"] or [i["t"] for i in m["items"] if i["s"] == "todo"]
        m["next"] = "Next: " + left[0].split(" (")[0] if left else "Complete"
    m["pct"] = 100 * m["done"] // m["all"]
overall = round(sum(m["pct"] for m in data["milestones"]) / len(data["milestones"]))
def svg(c):
    W, X, B, top, row = 860, 24, 560, 132, 62; H = top + row * len(data["milestones"]) - 14
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" role="img" aria-labelledby="t d" font-family="system-ui,-apple-system,Segoe UI,Helvetica,Arial,sans-serif">',
         f'<title id="t">Driver progress: {overall}% overall</title><desc id="d">' + escape("; ".join(f"{m['name']} {m['pct']}%" for m in data["milestones"])) + "</desc>",
         f'<rect width="{W}" height="{H}" rx="8" fill="{c["bg"]}"/>',
         f'<text x="{X}" y="70" font-size="48" font-weight="600" fill="{c["ink"]}">{overall}%</text>',
         f'<text x="{X + 118}" y="48" font-size="16" font-weight="600" fill="{c["ink"]}">PanVK DanishSalute {escape(data["version"])}</text>',
         f'<text x="{X + 118}" y="70" font-size="13" fill="{c["sub"]}">Average of all milestones. Counts finished goals, not time left.</text>',
         f'<line x1="{X}" y1="98" x2="{W - X}" y2="98" stroke="{c["line"]}"/>']
    for n, m in enumerate(data["milestones"]):
        y = top + n * row; w = B * m["pct"] / 100
        o += [f'<text x="{X}" y="{y}" font-size="14" font-weight="600" fill="{c["ink"]}">{m["id"]}  {escape(m["name"])}</text>',
              f'<text x="{X + B}" y="{y}" font-size="12" text-anchor="end" fill="{c["sub"]}">{escape(m["next"])}</text>',
              f'<rect x="{X}" y="{y + 10}" width="{B}" height="12" rx="4" fill="{c["track"]}"/>']
        if w: o.append(f'<rect x="{X}" y="{y + 10}" width="{w:.1f}" height="12" rx="4" fill="{c["fill"]}"><title>{escape(m["name"])}: {m["done"]} of {m["all"]}</title></rect>')
        unit = "checks" if "vktest" in m else "goals"
        o += [f'<text x="{X + B + 24}" y="{y + 21}" font-size="16" font-weight="600" fill="{c["ink"]}">{m["pct"]}%</text>',
              f'<text x="{X + B + 82}" y="{y + 21}" font-size="13" fill="{c["sub"]}">{m["done"]} of {m["all"]} {unit}</text>']
    return "\n".join(o) + "\n</svg>\n"
light = dict(bg="#ffffff", ink="#191919", sub="#666666", line="#e4e4e4", track="#cce3fd", fill="#257de0")
dark = dict(bg="#191919", ink="#efefef", sub="#9c9c9c", line="#383838", track="#12305a", fill="#338ced")
for n, c in (("light", light), ("dark", dark)): open(f"{here}/progress-{n}.svg", "w", encoding="utf-8", newline="\n").write(svg(c))
L = ["# Roadmap", "", "<!-- Written by progress/build.py. Edit progress/milestones.json instead. -->", "", "<picture>",
     '  <source media="(prefers-color-scheme: dark)" srcset="progress/progress-dark.svg">', '  <img alt="Progress per milestone, same numbers as the table below" src="progress/progress-light.svg">', "</picture>", "",
     f"**{overall}% overall** for {data['version']}: the plain average of the milestones. It counts finished goals, not time. The goals left are mostly the harder ones.", "",
     "| Milestone | Progress | Done when |", "|---|---|---|"]
L += [f"| {m['id']} {m['name']} | {m['pct']}% ({m['done']} of {m['all']}) | {m['goal']} |" for m in data["milestones"]]
for m in data["milestones"]:
    L += ["", f"## {m['id']} {m['name']}: {m['pct']}%", "", m["goal"], ""]
    if "vktest" in m: L += [f"{m['done']} checks pass. The target is {m['all']}: {m['vktest']['why']}. These don't pass yet:", ""]
    L += ["| Goal | Status | Proof |", "|---|---|---|"] + [f"| {i['t']} | {WORD[i['s']]} | {i['proof']} |" for i in m["items"]]
open(root + "/ROADMAP.md", "w", encoding="utf-8", newline="\n").write("\n".join(L) + "\n")
def fill(text, name, lines):
    a, b = f"<!-- {name}: written by progress/build.py -->", f"<!-- end of {name} -->"
    assert text.count(a) == 1 and text.count(b) == 1, f"README.md has no place for {name}"
    return text[:text.index(a) + len(a)] + "\n" + "\n".join(lines) + "\n" + text[text.index(b):]
ups = json.load(open(here + "/updates.json", encoding="utf-8"))
assert ups[0]["v"] == data["version"], f"updates.json has no entry for {data['version']} at the top"
M = [f"**{overall}% overall** with {data['version']}. This counts finished goals, not time left. Every goal and its proof: [ROADMAP.md](ROADMAP.md).", "",
     "| Milestone | Progress | Goals done | Next |", "|---|---|---|---|"]
M += [f"| **{m['id']}** {m['name']} | `{'█' * (m['pct'] // 10)}{'░' * (10 - m['pct'] // 10)}` {m['pct']}% | {m['done']} of {m['all']} | {m['next'].removeprefix('Next: ')} |" for m in data["milestones"]]
repo = "https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/"
U = ["| Version | Date | What got better | State |", "|---|---|---|---|"] + [f"| [{u['v']}]({repo}{u['v']}) | {u['date']} | {u['what']} | {u['state']} |" for u in ups]
readme = open(root + "/README.md", encoding="utf-8").read()
open(root + "/README.md", "w", encoding="utf-8", newline="\n").write(fill(fill(readme, "milestones", M), "updates", U))
print(f"overall {overall}%:", ", ".join(f"{m['id']} {m['pct']}%" for m in data["milestones"]))
