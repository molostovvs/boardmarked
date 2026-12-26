# Contributing

boardmarked exists because an animated wallpaper can cost almost nothing. Everything here follows from that.

## What it will not become

- No wallpapers from videos, GIFs or web pages. Other programs do that.
- Nothing heavy. Every change has to keep GPU time, video memory, RAM, CPU time and wakeups at or below what they were.

## Issues

Issues are welcome, and so are issues that an LLM wrote. That holds most of all for bugs, when a frontier model found or
analyzed them. Let it reproduce the bug, and say which model it was.

A bug report needs:

- what you did, what you saw, and what you expected
- the output of `boardmarked status` and of `journalctl --user -u boardmarked -b`
- compositor, graphics card and driver, each with its version

## Pull requests

Open an issue first. A pull request without one gets closed. Name the issue in the pull request.

[AGENTS.md](AGENTS.md) has the rules for the code and the commands for the tests, for people too. When a change touches
drawing, add the numbers of `boardmarked check SCENE` from before and after.

## Scenes

Your own scene needs no pull request: it is a directory in `~/.local/share/boardmarked/scenes`, and nothing has to be
compiled again. [docs/scenes.md](docs/scenes.md) says how. To get a scene into boardmarked itself, open an issue with a
picture and the output of `boardmarked check SCENE`.
