"""Calculates progress from milestones.json and vktest.txt, then writes the charts, ../ROADMAP.md, ../VERSIONS.md, and the milestones and
updates in ../README.md. The updates come from updates.json, newest first.
usage: python progress/build.py
Every item is a measured number: hist holds the value per version, the first one is the start (or "from"), goal is the target. Progress = how much
of the way from start to goal is done. Values of versions newer than "version" stay hidden until that version is out. No value yet counts as 0%.
A milestone is the plain average of its items, the overall figure the plain average of the milestones. Never edit a percentage by hand."""
import json, os, re
from xml.sax.saxutils import escape
here = os.path.dirname(os.path.abspath(__file__)); root = os.path.dirname(here)
data = json.load(open(here + "/milestones.json", encoding="utf-8")); V = data["version"]
tests = [l.split() for l in open(here + "/vktest.txt", encoding="utf-8") if l.strip()]
def key(v): return (0,) if v == "g1fix2" else tuple(int(x) for x in re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)", v).groups())
def num(x, u=""): return "not measured" if x is None else (f"{x:g}" if x < 1000 else f"{x:.0f}") + {"": "", "%": "%", "x": "x"}.get(u, " " + u)
for m in data["milestones"]:
    for i in m["items"]:
        if "vktest" in i:
            i["now"], i["start"], i["goal"], i["v"] = sum(r == "pass" for _, r in tests), 0, i["vktest"]["target"], V
            i["left"] = [(n, r) for n, r in tests if r != "pass" and n != i["vktest"]["not_counted"]]
            assert len(i["left"]) == i["goal"] - i["now"], "the list does not match the count"
        else:
            assert [key(h["v"]) for h in i["hist"]] == sorted(key(h["v"]) for h in i["hist"]), f"versions out of order: {i['t']}"
            i["hist"] = [h for h in i["hist"] if key(h["v"]) <= key(V)]
            i["now"] = i["hist"][-1]["x"] if i["hist"] else None; i["start"] = i.get("from", i["hist"][0]["x"] if i["hist"] else None)
            i["v"] = i["hist"][-1]["v"] if i["hist"] else "-"
        n, s, g = i["now"], i["start"], i["goal"]
        if n is None: i["pct"] = 0
        elif s == g: i["pct"] = 100 if n == g else 0
        else: i["pct"] = max(0, min(100, int(100 * (n - s) / (g - s) + 1e-9)))
    m["pct"] = round(sum(i["pct"] for i in m["items"]) / len(m["items"]))
    m["reached"] = sum(i["pct"] == 100 for i in m["items"])
    w = min(m["items"], key=lambda i: i["pct"])
    m["next"] = "All goals reached" if m["pct"] == 100 else f"{w['t']}: {num(w['now'], w['unit'])}, goal {num(w['goal'], w['unit'])}"
overall = round(sum(m["pct"] for m in data["milestones"]) / len(data["milestones"]))
def svg(c):
    W, X, B, top, row = 860, 24, 560, 132, 62; H = top + row * len(data["milestones"]) - 14
    o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" width="{W}" height="{H}" role="img" aria-labelledby="t d" font-family="system-ui,-apple-system,Segoe UI,Helvetica,Arial,sans-serif">',
         f'<title id="t">Driver progress: {overall}% overall</title><desc id="d">' + escape("; ".join(f"{m['name']} {m['pct']}%" for m in data["milestones"])) + "</desc>",
         f'<rect width="{W}" height="{H}" rx="8" fill="{c["bg"]}"/>',
         f'<text x="{X}" y="70" font-size="48" font-weight="600" fill="{c["ink"]}">{overall}%</text>',
         f'<text x="{X + 118}" y="48" font-size="16" font-weight="600" fill="{c["ink"]}">PanVK DanishSalute {escape(V)}</text>',
         f'<text x="{X + 118}" y="70" font-size="13" fill="{c["sub"]}">How much of the way from the start to the goal is done, measured. Not time left.</text>',
         f'<line x1="{X}" y1="98" x2="{W - X}" y2="98" stroke="{c["line"]}"/>']
    for n, m in enumerate(data["milestones"]):
        y = top + n * row; w = B * m["pct"] / 100
        o += [f'<text x="{X}" y="{y}" font-size="14" font-weight="600" fill="{c["ink"]}">{m["id"]}  {escape(m["name"])}</text>',
              f'<rect x="{X}" y="{y + 10}" width="{B}" height="12" rx="4" fill="{c["track"]}"/>']
        if w: o.append(f'<rect x="{X}" y="{y + 10}" width="{w:.1f}" height="12" rx="4" fill="{c["fill"]}"><title>{escape(m["name"])}: {m["pct"]}%</title></rect>')
        o += [f'<text x="{X + B + 24}" y="{y + 21}" font-size="16" font-weight="600" fill="{c["ink"]}">{m["pct"]}%</text>',
              f'<text x="{X + B + 82}" y="{y + 21}" font-size="13" fill="{c["sub"]}">{m["reached"]} of {len(m["items"])} goals reached</text>']
    return "\n".join(o) + "\n</svg>\n"
light = dict(bg="#ffffff", ink="#191919", sub="#666666", line="#e4e4e4", track="#cce3fd", fill="#257de0")
dark = dict(bg="#191919", ink="#efefef", sub="#9c9c9c", line="#383838", track="#12305a", fill="#338ced")
for n, c in (("light", light), ("dark", dark)): open(f"{here}/progress-{n}.svg", "w", encoding="utf-8", newline="\n").write(svg(c))
def bar(p): return f"`{'█' * (p // 10)}{'░' * (10 - p // 10)}` {p}%"
def rows(m): return [f"| {i['t']} | {num(i['start'], i['unit'])} | **{num(i['now'], i['unit'])}** | {num(i['goal'], i['unit'])} | {i['pct']}% |" for i in m["items"]]
L = ["# Roadmap", "", "<!-- Written by progress/build.py. Edit progress/milestones.json instead. -->", "", "<picture>",
     '  <source media="(prefers-color-scheme: dark)" srcset="progress/progress-dark.svg">', '  <img alt="Progress per milestone, same numbers as below" src="progress/progress-light.svg">', "</picture>", "",
     f"**{overall}% overall** for {V}. Every goal is a number that we measure. Its progress is how much of the way from the start to the goal is done, a milestone is the average of its goals. "
     "Something nobody measured yet counts as 0%.", "",
     f"This way of counting is new since {data['counting_since']}. Before, a goal counted only when it was finished, so percentages of older versions cannot be compared with these."]
for m in data["milestones"]:
    L += ["", f"## {m['id']} {m['name']}: {m['pct']}%", "", m["goal"], "", "| Goal | Start | Now | Goal | Progress | Version | How it is measured |", "|---|---|---|---|---|---|---|"]
    L += [r + f" {i['v']} | {i['how']} |" for r, i in zip(rows(m), m["items"])]
    for i in m["items"]:
        if i.get("left"): L += ["", "Checks that do not pass yet: " + ", ".join(f"`{n}` ({r})" for n, r in i["left"]) + "."]
L += ["", "## Finished earlier", "", "Goals of the old list that were done.", "", "| Goal | Proof |", "|---|---|"] + [f"| {i['t']} | {i['proof']} |" for i in data["finished"]]
open(root + "/ROADMAP.md", "w", encoding="utf-8", newline="\n").write("\n".join(L) + "\n")
def fill(text, name, lines):
    a, b = f"<!-- {name}: written by progress/build.py -->", f"<!-- end of {name} -->"
    assert text.count(a) == 1 and text.count(b) == 1, f"README.md has no place for {name}"
    return text[:text.index(a) + len(a)] + "\n" + "\n".join(lines) + "\n" + text[text.index(b):]
ups = json.load(open(here + "/updates.json", encoding="utf-8"))
assert ups[0]["v"] == V, f"updates.json has no entry for {V} at the top"
M = [f"**{overall}% overall** with {V}. Every goal is a number we measure, and progress is how much of the way from the start to the goal is done. How each one is measured: [ROADMAP.md](ROADMAP.md).", ""]
for m in data["milestones"]:
    M += [f"**{m['id']} {m['name']}** {bar(m['pct'])}", "", "| | Start | Now | Goal | Progress |", "|---|---|---|---|---|"] + rows(m) + [""]
hist = [i for i in data["milestones"][0]["items"] + data["milestones"][1]["items"] if i["hist"] and i["hist"][0]["v"] == "g1fix2"]
vs = [h["v"] for h in hist[0]["hist"]]; assert all([h["v"] for h in i["hist"]] == vs for i in hist), "the benchmark rows need the same versions"
S = ["| Benchmark | " + " | ".join(f"**{v}**" if v == vs[-1] else v for v in vs) + " | Phone's own driver |", "|---" * (len(vs) + 2) + "|"]
S += [f"| {i['t']}, {i['unit']} | " + " | ".join(f"**{h['x']:g}**" if h["v"] == vs[-1] else f"{h['x']:g}" for h in i["hist"]) + f" | {i['goal']:g} |" for i in hist]
repo = "https://github.com/DanishSalute/panvk-danishsalute-g1-ultra/tree/"
head = ["| Version | Date | What got better | State |", "|---|---|---|---|"]
line = [f"| [{u['v']}]({repo}{u['v']}) | {u['date']} | {u['what']} | {u['state']} |" for u in ups]
readme = open(root + "/README.md", encoding="utf-8").read()
for name, lines in (("milestones", M[:-1]), ("updates", head + line[:5]), ("speed", S)): readme = fill(readme, name, lines)
open(root + "/README.md", "w", encoding="utf-8", newline="\n").write(readme)
open(root + "/VERSIONS.md", "w", encoding="utf-8", newline="\n").write("\n".join(["# All versions", "", "<!-- Written by progress/build.py. Edit progress/updates.json instead. -->", "",
    "Newest first. The technical details of each one are in [driver/README.md](driver/README.md).", ""] + head + line) + "\n")
print(f"overall {overall}%:", ", ".join(f"{m['id']} {m['pct']}%" for m in data["milestones"]))
