# Cargo builds in a directory of its own here: `cargo build` in the source tree stays independent of Meson.
cargo_target = meson.project_build_root() / 'target'
cargo_sources = files('../Cargo.lock', '../Cargo.toml', 'boardmarked/Cargo.toml', 'boardmarked-cli/Cargo.toml')
programs = ['boardmarked', 'generate']
packages = ['-p', 'boardmarked-cli']
if gui
  cargo_sources += files('boardmarked-gui/Cargo.toml')
  programs += 'boardmarked-gui'
  packages += ['-p', 'boardmarked-gui']
endif

rust = custom_target('Rust programs', output: programs, depfile: 'rust.d', depend_files: cargo_sources, console: true,
  command: [python, files('../tools/cargo.py'), '@DEPFILE@', '@OUTDIR@', ','.join(programs),
    cargo, 'build', '--locked', '--manifest-path', files('../Cargo.toml'), '--target-dir', cargo_target,
    '--profile', get_option('debug') ? 'dev' : 'release', packages, '--bins', '--example', 'generate'],
  build_by_default: true, install: true, install_dir: [bin_dir, false, gui ? bin_dir : []])

custom_target('RUST-LICENSES', output: 'RUST-LICENSES', depend_files: cargo_sources,
  command: [python, files('../tools/licenses.py'), '@OUTPUT@', cargo, files('../Cargo.toml')],
  build_by_default: true, install: true, install_dir: license_dir)
