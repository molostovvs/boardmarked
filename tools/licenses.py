#!/usr/bin/env python3
"""Writes the licenses of all crates in the Rust programs into one file.

usage: licenses.py OUTPUT CARGO CARGO.TOML
"""
import json, os, re, subprocess, sys

output, cargo, manifest = sys.argv[1:]


def run(*args):
    return subprocess.check_output([cargo, *args, "--locked", "--manifest-path", manifest], text=True)


with open(os.path.join(os.path.dirname(manifest), "LICENSE")) as f:
    mit = f.read().split("\n\n", 2)[2].strip()
host = re.search(r"^host: (.+)$", subprocess.check_output(["rustc", "-vV"], text=True), re.M)[1]
tree = run("tree", "--workspace", "--edges=normal", "--prefix=none", "--format={p}")
used = {tuple(line.split()[:2]) for line in tree.splitlines() if line}
packages = json.loads(run("metadata", "--format-version=1", "--filter-platform", host))["packages"]
packages = [crate for crate in packages if crate["source"] and (crate["name"], "v" + crate["version"]) in used]

crates, texts = [], {}
for crate in sorted(packages, key=lambda crate: (crate["name"], crate["version"])):
    name, license, by = f"{crate['name']} {crate['version']}", crate["license"] or "see below", ", ".join(crate["authors"])
    crates.append(f"{name}: {license}" + (f", by {by}" if by else "") + (f", {crate['repository']}" if crate["repository"] else ""))
    root = os.path.dirname(crate["manifest_path"])
    files = {file for file in os.listdir(root) if re.match(r"(?i)(un)?licen[sc]e|copying|copyright|notice", file)}
    if crate["license_file"]:
        files.add(crate["license_file"])
    files = [path for path in (os.path.join(root, file) for file in sorted(files)) if os.path.isfile(path)]
    for path in files:
        with open(path, encoding="utf-8", errors="replace") as f:
            texts.setdefault(f.read().strip(), []).append(name)
    if not files and "MIT" in license:
        texts.setdefault(f"MIT License\n\nCopyright (c) {by or 'the authors'}\n\n{mit}", []).append(name)

rule = "\n\n" + "-" * 80 + "\n"
with open(output, "w", encoding="utf-8") as f:
    f.write("The programs boardmarked and boardmarked-gui contain these Rust crates:\n\n" + "\n".join(crates))
    for text, names in texts.items():
        f.write(f"{rule}{', '.join(names)}:\n\n{text}")
    f.write("\n")
