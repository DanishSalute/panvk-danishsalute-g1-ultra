"""Writes random compute shaders that keep many values alive, to test how the compiler assigns registers and orders instructions.
usage: python regtest.py <glslc> <output folder> [how many] [first seed]      Run them with regtest.c.
Only integer arithmetic, so every correct driver gives exactly the same result."""
import os, random, subprocess, sys
glslc, out, count, first = sys.argv[1], sys.argv[2], int((sys.argv + [0] * 5)[3] or 60), int((sys.argv + [0] * 5)[4] or 1)
os.makedirs(out, exist_ok=True)

def shader(seed):
    r = random.Random(seed); live = r.choice([6, 12, 18, 24, 28, 32, 36, 44, 60, 80]); names = []; body = []; n = 0
    def pick(): return r.choice(names)
    def vec(k): return f"uvec{k}({', '.join(pick() for _ in range(k))})"
    def scalar():
        k = r.randrange(12); c = r.randrange(1, 1 << 31) | 1
        if k < 3: return f"{pick()} * {c}u + {pick()}"
        if k == 3: return f"({pick()} ^ {pick()}) + {pick()}"
        if k == 4: return f"({pick()} >> {r.randrange(1, 31)}) + {pick()}"
        if k == 5: return f"({pick()} < {pick()}) ? {pick()} : {pick()}"
        if k == 6: return f"bitfieldReverse({pick()}) - {pick()}"
        if k == 7: w = r.choice([2, 3, 4]); return f"b.v[({pick()} + gl_GlobalInvocationID.x) & 63u].{'xyzw'[r.randrange(4)]} ^ {pick()}"
        if k == 8: return f"max({pick()}, {pick()}) ^ {c}u"
        if k == 9: return f"u.v[{r.randrange(64)}].{'xyzw'[r.randrange(4)]} + {pick()}"
        if k == 10: return f"uint(bitCount({pick()})) * {pick()}"
        return f"{pick()} & ~{pick()} | {c}u"
    def new(code, indent="  "):
        nonlocal n
        body.append(f"{indent}uint t{n} = {code};"); names.append(f"t{n}"); n += 1
    for i in range(0, live, 4):   # wide loads, used in pieces much later
        body.append(f"  uvec4 w{i} = b.v[(gl_GlobalInvocationID.x * {r.randrange(1, 64)}u + {i}u) & 63u];"); names += [f"w{i}.{c}" for c in "xyzw"]
    for step in range(r.randrange(20, 160)):
        k = r.random()
        if k < 0.75: new(scalar())
        elif k < 0.85:  # wide store and load, needs neighbouring registers
            w = r.choice([2, 3, 4]); slot = r.randrange(16)
            body.append(f"  s[gl_LocalInvocationID.x].v[{slot}].{'xyzw'[:w]} = {vec(w)};"); body.append(f"  uvec{w} w{n}_ = s[gl_LocalInvocationID.x].v[{slot}].{'xyzw'[:w]} * 3u;"); names += [f"w{n}_.{c}" for c in "xyzw"[:w]]; n += 1
        elif k < 0.93:  # a branch that changes some of the values
            t = r.sample([x for x in names if x[0] == "t"] or ["w0.x"], 1)
            body.append(f"  if (({pick()} & {1 << r.randrange(8)}u) != 0u) {{ {t[0]} = {scalar()}; {t[0]} ^= {scalar()}; }} else {t[0]} += {pick()};")
        else:
            t = r.choice([x for x in names if x[0] == "t"] or ["w0.x"])
            body.append(f"  for (uint i = 0u; i < ({pick()} & 7u); i++) {t} = {t} * 31u + ({pick()} ^ i);")
        while len(names) > live: names.pop(r.randrange(len(names)))
    body.append("  uint h = 0u;"); body += [f"  h = h * 16777619u ^ ({x});" for x in names]
    return f"""#version 450
layout(local_size_x = 32) in;
layout(set = 0, binding = 0, std430) readonly buffer B {{ uvec4 v[64]; }} b;
layout(set = 0, binding = 1, std430) buffer O {{ uint v[]; }} o;
layout(set = 0, binding = 2) uniform U {{ uvec4 v[64]; }} u;
struct S {{ uvec4 v[16]; }}; shared S s[32];
void main() {{
""" + "\n".join(body) + "\n  o.v[gl_GlobalInvocationID.x] = h;\n}\n"

for seed in range(first, first + count):
    src = f"{out}/{seed:04}.comp"; open(src, "w", newline="\n").write(shader(seed))
    subprocess.run([glslc, "-O", src, "-o", f"{out}/{seed:04}.spv"], check=True)
