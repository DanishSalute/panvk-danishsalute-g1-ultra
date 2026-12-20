"""Writes random pairs of vertex and pixel shaders, to test what the compiler does with the values passed between them.
usage: python linktest.py <glslc> <output folder> [how many] [first seed]      Run them with linktest.c.
Some values are constant, used twice, never read or spread over arrays and partial locations, which is what a compiler can simplify.
Half of the vertex shaders have a loop and a branch, because the compiler splits those into position and other outputs differently.
A pixel shader may also read what the vertex shader does not have. Vulkan does not define that, the phone's own driver gives 0 and games need it."""
import os, random, subprocess, sys
glslc, out, count, first = sys.argv[1], sys.argv[2], int((sys.argv + [0] * 5)[3] or 60), int((sys.argv + [0] * 5)[4] or 1)
os.makedirs(out, exist_ok=True)

def pair(seed):
    r = random.Random(seed); decl_v, decl_f, body, reads = [], [], [], []; made = []; loc = 0; flow = r.random() < 0.5
    for i in range(r.randrange(2, 12)):
        base = r.choice(["float", "float", "float", "int", "uint"]); n = r.randrange(1, 5); array = r.choice([0, 0, 0, 0, 2, 3])
        flat = "flat " if base != "float" or r.random() < 0.3 else r.choice(["", "", "noperspective ", "centroid "])
        t = base if n == 1 else ("vec" if base == "float" else base[0] + "vec") + str(n)
        comp = r.randrange(0, 5 - n) if n < 4 and not array and r.random() < 0.4 else 0; where = f"location = {loc}" + (f", component = {comp}" if comp else "")
        size = f"[{array}]" if array else ""; written = r.random() < 0.9; read = r.random() < 0.65
        if written: decl_v.append(f"layout({where}) {flat}out {t} v{i}{size};")
        if read: decl_f.append(f"layout({where}) {flat}in {t} v{i}{size};")
        loc += array or 1
        for a in range(array or 1):
            name = f"v{i}" + (f"[{a}]" if array else "")
            parts = []
            for c in range(n):
                k = r.random()
                if k < 0.35: e = f"{r.randrange(0, 200)}"
                elif k < 0.5 and made: e = r.choice(made)
                else: e = f"int(p.v[{r.randrange(4)}]) + {r.randrange(0, 50)}" + (" + k" if flow and r.random() < 0.5 else "")
                made.append(e); parts.append(f"{base}({e})")
            if written: body.append(f"  {name} = {parts[0] if n == 1 else t + '(' + ', '.join(parts) + ')'};")
            if read:
                for c in sorted(r.sample(range(n), r.randrange(1, n + 1))): x = name + ('.' + 'xyzw'[c] if n > 1 else ''); reads.append(f"uint(round({x}) * 2.0 + 3.0)" if base == "float" else f"uint({x})")
    push = "layout(push_constant) uniform P { uint v[4]; } p;\n"
    vs = "#version 450\n" + push + "\n".join(decl_v) + "\nvoid main() {\n" + ("  int k = 0; for (int i = 0; i < int(p.v[0] & 3u) + 2; i++) if ((int(p.v[1]) + i) % 3 != 0) k += i * 2 + 1;\n" if flow else "") + "  gl_Position = vec4(vec2(gl_VertexIndex & 1, gl_VertexIndex >> 1) * 4.0 - 1.0, 0, 1 + gl_VertexIndex * 0.5); gl_Position.xy *= gl_Position.w;\n" + ("  if (k > 5) gl_Position.z = 0.25 * gl_Position.w; else k += 3;\n" if flow else "") + "\n".join(body) + "\n}\n"
    fs = "#version 450\n" + "\n".join(decl_f) + "\nlayout(location = 0) out uint o;\nvoid main() {\n  uint h = 7u;\n" + "".join(f"  h = h * 16777619u ^ {x};\n" for x in reads) + "  o = h;\n}\n"
    return vs, fs

for seed in range(first, first + count):
    for text, kind in zip(pair(seed), ("vert", "frag")):
        src = f"{out}/{seed:04}.{kind}"; open(src, "w", newline="\n").write(text); subprocess.run([glslc, src, "-o", f"{src}.spv"], check=True)
