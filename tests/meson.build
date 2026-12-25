# Programs that need neither a desktop nor a GPU. look.py, cover.py and the shell scripts here need both: run them by hand.
sources = {
  'config': ['../src/config.c', '../src/library.c'],
  'hyprland': ['../src/hyprland.c'],
  'ipc': ['../src/ipc.c'],
  'watch': ['../src/watch.c'],
}
foreach name, parts : sources
  test(name, executable('test-' + name, 'test-' + name + '.c', parts, include_directories: '../src', dependencies: [toml, cc.find_library('m')],
    c_args: ['-DDATA_DIR="/nonexistent"', '-Wno-format-truncation'], build_by_default: false))
endforeach
