# Internals

Facts from outside that the code depends on and cannot show: what drivers and compositors do. The code has no comments,
so this is where to look when something seems pointless. Each entry starts with the name that you find in the code.

## Daemon

## Vulkan

## Terrain

## Shader engine

## Rust programs

- `print` in the command: `println!` panics when the reader of a pipe, for example `head`, ends first.
- `follow_links`: `fs::canonicalize` fails for a link to a file that does not exist yet, as in a new dotfiles repository.
- `directory_of_the_user_alone`: the name of the temporary picture can be guessed. In `/tmp` another user could place a
  link under it.
- `DAEMON_ID_BYTES`: the daemon keeps the id of a scene in 64 bytes with the zero at the end.
- `ipc::TIMEOUT`: the daemon answers from its event loop, so within a frame. Longer means that it hangs.
- `man_page_from_markdown`: knows only the Markdown of `docs/config.md`: headings, paragraphs, lists, tables with two
  columns, code, bold words and links. A dot or a quote at the start of a line is a request to the formatter of man pages.
- `debug = "line-tables-only"`: enough for a backtrace, and it links much faster than full debug information.

## Packaging and CI

- `tools/cargo.py`: Ninja gets the sources from the `.d` files of cargo and starts cargo only after a change. A program
  that runs at the moment cannot be written, only replaced.
- `AssertEnvironment` in `boardmarked.service`: with a failed condition `systemctl start` succeeds. With a failed assertion
  it fails, and `boardmarked-gui` then starts the daemon itself.
- `NoNewPrivileges` and the lines after it: only settings that need no user namespace, because the service would not start
  where the kernel does not allow one. `MemoryDenyWriteExecute` would break graphics drivers, which write code at run time.
- `license` in `PKGBUILD`: HPND is for the layer shell protocol, OFL for the font of the window. The licenses of the crates
  are in `RUST-LICENSES`.
- `libxkbcommon` in `PKGBUILD`: `boardmarked-gui` loads it at run time, so `ldd` and `namcap` do not see it.
- `sha256sums` in `PKGBUILD`: `updpkgsums` writes the sum once the release exists.
- `check` in `PKGBUILD`: names the tests that work without a graphics card. `scenes` skips what needs one.
- `mesa-vulkan-drivers` in `ci.yml`: its software driver is the only one there. `cycle terrain` takes minutes with it.
- `ASAN_OPTIONS` in `ci.yml`: `check` and `render` leave their memory to the end of the process. The `cycle` tests find what
  grows, but AddressSanitizer changes what they measure.

## Tests
