#!/usr/bin/env python3
import pathlib, subprocess, sys, tempfile, tomllib

STEP_SECONDS = 1 / 30
DEFAULT_LOOP_SECONDS = 14400
AWAY_FROM_ANY_SYMMETRY = 0.37
DARK_LEVEL = 8
LEAST_BRIGHT_SHARE = 0.001
LEAST_COLORS = 16
LARGEST_JUMP_IN_STEPS = 3
ROUNDING_LEVELS = 0.05


def pixels(path):
    with open(path, "rb") as f:
        f.readline()
        return f.read()


def distance(a, b):
    return sum(abs(x - y) for x, y in zip(a, b)) / len(a)


def faults_of_picture(picture):
    colors = {picture[i:i + 3] for i in range(0, len(picture), 3)}
    if sum(value > DARK_LEVEL for value in picture) < LEAST_BRIGHT_SHARE * len(picture):
        yield "is black"
    elif len(colors) < LEAST_COLORS:
        yield f"has only {len(colors)} colors"


def faults_of_motion(first, later, before_last, last, next_loop):
    step, jump = distance(before_last, last), distance(last, next_loop)
    print(f"a step changes {step:.3f} levels, the end of the loop {jump:.3f}, a later moment {distance(first, later):.3f}")
    if first == later:
        yield "nothing moves"
    if jump > LARGEST_JUMP_IN_STEPS * step + ROUNDING_LEVELS:
        yield "the end of the loop does not meet its start"


daemon, scene = sys.argv[1], pathlib.Path(sys.argv[2])
declared = tomllib.loads((scene / "scene.toml").read_text())
loop = declared.get("loop", DEFAULT_LOOP_SECONDS)
times = [f"{t:.4f}" for t in (0, loop * AWAY_FROM_ANY_SYMMETRY, loop - 2 * STEP_SECONDS, loop - STEP_SECONDS, loop)]
with tempfile.TemporaryDirectory(prefix="boardmarked-test-") as directory:
    subprocess.run([daemon, "render", scene, f"{directory}/f", "--size", "344x144", *times], check=True)
    first, later, before_last, last, next_loop = (pixels(f"{directory}/f-{t}.ppm") for t in times)
faults = [f"the first picture {fault}" for fault in faults_of_picture(first)]
faults += [f"the later picture {fault}" for fault in faults_of_picture(later)]
faults += faults_of_motion(first, later, before_last, last, next_loop)
sys.exit("\n".join(faults) or 0)
