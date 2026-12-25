#!/usr/bin/env python3
import argparse
import pathlib
import subprocess
import tempfile

from PIL import Image

parser = argparse.ArgumentParser(description="Renders a scene to a small animated picture that repeats without a jump.")
parser.add_argument("scene")
parser.add_argument("output", type=pathlib.Path, help="a .webp or .avif file")
parser.add_argument("--start", type=float, default=40.0, help="animation time of the first frame, in seconds")
parser.add_argument("--seconds", type=float, default=6.0)
parser.add_argument("--fps", type=int, default=20)
parser.add_argument("--speed", type=float, default=1.0)
parser.add_argument("--width", type=int, default=860)
parser.add_argument("--height", type=int, default=360)
parser.add_argument("--quality", type=int, default=70)
parser.add_argument("--param", action="append", default=[], metavar="NAME=VALUE")
args = parser.parse_args()

SUPERSAMPLING = 2
frames = round(args.seconds * args.fps)
overlap = args.fps
times = [f"{args.start + i * args.speed / args.fps:.4f}" for i in range(frames + overlap)]

with tempfile.TemporaryDirectory(dir="/var/tmp") as directory:
    size = f"{args.width * SUPERSAMPLING}x{args.height * SUPERSAMPLING}"
    params = [word for param in args.param for word in ("--param", param)]
    subprocess.run(["boardmarkedd", "render", args.scene, f"{directory}/f", "--size", size, *params, *times], check=True)

    def frame(index):
        return Image.open(f"{directory}/f-{times[index]}.ppm")

    for i in range(frames):
        picture = frame(i)
        if i < overlap:
            picture = Image.blend(frame(frames + i), picture, (i + 0.5) / overlap)
        picture.resize((args.width, args.height), Image.LANCZOS).save(f"{directory}/{i:04}.png")

    webp = ["-c:v", "libwebp_anim", "-q:v", str(args.quality), "-compression_level", "6"]
    avif = ["-c:v", "libsvtav1", "-crf", str(100 - args.quality), "-preset", "4", "-pix_fmt", "yuv420p10le"]
    encoder = avif if args.output.suffix == ".avif" else webp
    subprocess.run(["ffmpeg", "-v", "error", "-y", "-framerate", str(args.fps), "-i", f"{directory}/%04d.png",
                    *encoder, "-loop", "0", str(args.output)], check=True)
