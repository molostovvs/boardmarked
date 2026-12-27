# boardmarked

Animated wallpaper for Wayland compositors with wlr-layer-shell. The point of the project is a low cost: every
change has to keep GPU time, video memory, RAM, CPU and wakeups at or below what they were.

- `src/` — `boardmarkedd`, the daemon, in C: Vulkan 1.3, Wayland, nothing else. `vk.h` is the only file that knows
  swapchains, `scene.h` is the interface of a scene, and `shader.c` draws it. `main.c` is the event loop, `monitor.c`
  decides for one monitor what to draw and when. `compile.c` turns the GLSL files of a scene into SPIR-V with `glslc` and
  a cache, `spirv.c` makes the result safe to run. `cost.c` finds out how long a frame takes without stopping the desktop.
- `scenes/` — the scenes that come with boardmarked.
- `crates/` — Rust: `boardmarked` (library), `boardmarked-cli` (the `boardmarked` command and its MCP server),
  `boardmarked-gui`. `generate.rs` writes the shell completions and the man pages; `boardmarked.5` comes from
  `docs/config.md`, so write there only the Markdown it knows.
- `skills/` — for agents of the users, not of this project. `boardmarked guide` and the MCP tool `guide` print it.
- `docs/internals.md` — why the code does what looks pointless: driver and compositor traps.
- `docs/config.md`, `docs/scenes.md`, `docs/ipc.md` — the formats. They are the contract between the parts: change
  the document and every reader of the format in the same commit.

The config file is the only state. Programs write settings there; the daemon only reads it.

## Build and test

```sh
meson setup build
ninja -C build
meson test -C build
BOARDMARKED_DATA=$PWD/build build/src/boardmarkedd
cargo clippy --workspace --all-targets -- -D warnings && cargo test --workspace
tools/lint-comments.py
```

`ninja` also builds the Rust programs, with a target directory of its own; `-Dgui=false` leaves out the window.

`meson test` needs no GPU, no desktop and no network: `tests/test-daemon.c` runs the real daemon on the fake compositor and
the fake Hyprland and KDE of `tests/desktop.c`, and the software driver lavapipe draws. It is found when it is installed
(`vulkan-swrast` on Arch, `mesa-vulkan-drivers` elsewhere), or with `-Dsoftware_vulkan=lvp_icd.json`; without it these
tests are skipped. A new test function there also goes into `cases` in `tests/meson.build`.
`meson test -C build --suite gpu` runs the tests for the real GPU and the live desktop, `--benchmark --suite gpu` the
measurements. `meson setup build-asan -Db_sanitize=address,undefined` runs the same tests with sanitizers.
`SNAPSHOTS=DIR cargo test -p boardmarked-gui -- --ignored draws` draws the window in many states, without a desktop.
`tools/showcase.py SCENE docs/images/SCENE.webp` renders a clip for the README, with the `boardmarkedd` from `PATH`.

`packaging/release.sh` builds the archive and the `install.sh` of a release. A tag `v*` makes `.github/workflows/release.yml`
publish both; the version is in `meson.build`, `Cargo.toml`, both `packaging/arch*/PKGBUILD` and the metainfo. After it, copy
each `PKGBUILD` to its repository in the AUR, and run `updpkgsums` and `makepkg --printsrcinfo > .SRCINFO` there. Run `install.sh` only
in a container: it stops the wallpaper of the user who runs it.

## Rules

- No comments in code, in any language: no `//`, `/* */`, `#`, doc comments or docstrings. `tools/lint-comments.py`
  enforces it; only `third_party/` and `protocol/` are exempt. Say it in the code: a precise name, a named constant or
  enum instead of a number, a small function, a type, a test whose name states the rule. A trap that comes from outside,
  such as a driver bug, goes to `docs/internals.md` under the name of the constant or function that handles it. Read that
  file before you simplify something that looks pointless. No substitutes: no text in unused strings, no `#if 0`. The one
  exception is the version behind a pinned action: Dependabot reads and updates it.
- `main` takes only pull requests whose CI passes, from the owner too. A tag `v*` and its release cannot be changed later.
- A new version of a crate has to be 7 days old: `.cargo/config.toml` holds it back, and `.github/dependabot.yml` does the
  same for its pull requests. Do not go around it, except for a security fix.
- A covered wallpaper submits no frames and frees its images, except buffers that hold the previous frame. A visible one
  never wakes up more than once per frame.
- Close a swapchain only after the frame callback of its last frame. Otherwise Hyprland can stop updating the surface.
- Animation time comes from the frames drawn, not from the clock, so a hidden scene continues where it stopped.
- Ship only shaders written for this project, or under a license that allows it. The default license on Shadertoy
  (CC BY-NC-SA 3.0) does not.
