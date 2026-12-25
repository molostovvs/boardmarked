#!/usr/bin/env python3
"""Cover and uncover the wallpaper without touching the workspaces.  usage: tests/cover.py [CYCLES] [RAPID_CYCLES]

Runs ./terrain-waves against a stand-in for the Hyprland sockets. Prints the time from the "visible" event to
the first committed frame, and the memory after many cycles. Exits 1 when a resume takes longer than one frame
(33 ms), when memory grows, or when the program dies.
"""
import fcntl, os, random, re, socket, statistics, subprocess, sys, tempfile, threading, time

CYCLES = int(sys.argv[1]) if len(sys.argv) > 1 else 40
RAPID = int(sys.argv[2]) if len(sys.argv) > 2 else 200
runtime = os.environ["XDG_RUNTIME_DIR"]
wayland = os.path.join(runtime, os.environ.get("WAYLAND_DISPLAY", "wayland-0"))
lock = open("/var/tmp/anim-wallpaper/gpu.lock", "w")
fcntl.flock(lock, fcntl.LOCK_EX)      # do not disturb a measurement of another worktree
random.seed(1)
windows = 1
DAY = 86400 * 10**6
commits = []                          # times of wl_surface.commit, us since midnight UTC like in the WAYLAND_DEBUG log


def clock():
    return time.time_ns() // 1000 % DAY


def serve(s):
    while True:
        c, _ = s.accept()
        c.recv(100)
        c.sendall(b"workspace ID 1 (1) on monitor X:\n\tmonitorID: 0\n\twindows: %d\n" % windows)
        c.close()


def read_log(pipe):
    for line in pipe:
        m = re.search(r"\[(\d+):(\d+):(\d+)\.(\d{6})\].*wl_surface[#@]\d+\.commit\(", line)
        if m:
            commits.append(((int(m[1]) * 60 + int(m[2])) * 60 + int(m[3])) * 10**6 + int(m[4]))


def show(n):
    global windows
    windows = n
    at = clock()
    events.sendall(b"workspace>>1\n")
    return at


def memory():
    out = subprocess.run(["nvidia-smi"], capture_output=True, text=True).stdout
    vram = next((int(l.split()[-2][:-3]) for l in out.splitlines() if f" {p.pid} " in l), 0)
    anon = int(re.search(r"RssAnon:\s+(\d+)", open(f"/proc/{p.pid}/status").read())[1]) // 1024
    return vram, anon, len(os.listdir(f"/proc/{p.pid}/fd"))


with tempfile.TemporaryDirectory(dir="/var/tmp") as d:
    hypr = f"{d}/hypr/x"
    os.makedirs(hypr)
    real = socket.socket(socket.AF_UNIX)
    real.connect(wayland)
    peer = int.from_bytes(real.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12)[:4], "little")
    real.close()
    open(f"{hypr}/hyprland.lock", "w").write(f"{peer}\n")
    ask, ev = socket.socket(socket.AF_UNIX), socket.socket(socket.AF_UNIX)
    ask.bind(f"{hypr}/.socket.sock"); ask.listen()
    ev.bind(f"{hypr}/.socket2.sock"); ev.listen()
    threading.Thread(target=serve, args=(ask,), daemon=True).start()
    p = subprocess.Popen(["./terrain-waves", "run"], stderr=subprocess.PIPE, text=True,
                         env=os.environ | {"XDG_RUNTIME_DIR": d, "WAYLAND_DISPLAY": wayland, "WAYLAND_DEBUG": "1"})
    threading.Thread(target=read_log, args=(p.stderr,), daemon=True).start()
    try:
        events, _ = ev.accept()
        time.sleep(1)
        ms = []
        for i in range(CYCLES):
            n = len(commits)
            at = show(0)
            while len(commits) == n:
                if p.poll() is not None or (clock() - at) % DAY > 5e6:
                    sys.exit("no frame after the visible event")
                time.sleep(0.001)
            ms.append((commits[n] - at) % DAY / 1000)
            time.sleep(random.uniform(0.05, 0.3))
            drawing = memory() if i == CYCLES - 1 else None
            show(1)
            time.sleep(random.uniform(0.05, 1.5))
        print(f"resume ms over {CYCLES} cycles: p50 {statistics.median(ms):.1f}  max {max(ms):.1f}")
        covered = [memory()]
        for _ in range(3):            # the driver fills its caches in the first part, a leak grows in every part
            for i in range(RAPID):
                show(i % 2)
                time.sleep(random.uniform(0, 0.04))
            show(1)
            time.sleep(1)
            if p.poll() is not None:
                sys.exit(f"died with {p.returncode}")
            covered.append(memory())
        print(f"VRAM MiB, anonymous MB, fds: drawing {drawing}  covered {covered[0]}  "
              f"after each {RAPID} rapid switches {covered[1:]}")
        a, b = covered[-2:]
        sys.exit(max(ms) > 33 or b[0] > covered[0][0] or b[1] > a[1] + 2 or b[2] > a[2])
    finally:
        p.kill()
