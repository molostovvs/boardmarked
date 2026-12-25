#!/usr/bin/env python3
"""Builds the Rust programs for Meson and tells Ninja which sources they come from, so that Ninja starts cargo only
after a change.

usage: cargo.py DEPFILE OUTDIR OUTPUTS CARGO-BUILD-COMMAND...   (OUTPUTS: names with commas)
"""
import json, os, shutil, subprocess, sys

depfile, out_dir, outputs, *command = sys.argv[1:]
outputs = outputs.split(",")
cargo = subprocess.run(command + ["--message-format=json-render-diagnostics"], stdout=subprocess.PIPE)
if cargo.returncode:
    sys.exit(cargo.returncode)
programs = {}
for line in cargo.stdout.splitlines():
    if program := json.loads(line).get("executable"):
        programs[os.path.basename(program)] = program
sources = set()
for name in outputs:
    out = f"{out_dir}/{name}"
    # A program that runs at the moment cannot be written, but replaced.
    shutil.copy(programs[name], out + ".new")
    os.replace(out + ".new", out)
    with open(programs[name] + ".d") as f:
        for line in f:
            sources.add(line.split(": ", 1)[1].strip())
with open(depfile, "w") as f:
    f.write(f"{out_dir}/{outputs[0]}: {' '.join(sorted(sources))}\n")
