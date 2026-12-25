#!/usr/bin/env python3
import json, os, shutil, subprocess, sys


def replace_even_while_it_runs(program, new):
    shutil.copy(new, program + ".new")
    os.replace(program + ".new", program)


depfile, out_dir, output_names, *cargo_build = sys.argv[1:]
outputs = output_names.split(",")
cargo = subprocess.run(cargo_build + ["--message-format=json-render-diagnostics"], stdout=subprocess.PIPE)
if cargo.returncode:
    sys.exit(cargo.returncode)
programs = {}
for line in cargo.stdout.splitlines():
    if program := json.loads(line).get("executable"):
        programs[os.path.basename(program)] = program
sources = set()
for name in outputs:
    replace_even_while_it_runs(f"{out_dir}/{name}", programs[name])
    with open(programs[name] + ".d") as f:
        for line in f:
            sources.add(line.split(": ", 1)[1].strip())
with open(depfile, "w") as f:
    f.write(f"{out_dir}/{outputs[0]}: {' '.join(sorted(sources))}\n")
