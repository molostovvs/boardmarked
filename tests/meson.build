# look.py, cover.py and the shell scripts here need a desktop and a GPU: run them by hand.

# These need neither.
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

# These need a GPU.
test('scenes', python, args: [files('scenes.py'), boardmarkedd], timeout: 300, is_parallel: false)

# Opens, draws, covers, uncovers and closes scenes many times: memory must not grow.
cycle = executable('cycle', 'cycle.c', '../src/compile.c', '../src/library.c', '../src/shader.c', '../src/spirv.c', '../src/terrain.c', '../src/vk.c', shaders,
  c_args: ['-DDATA_DIR="@0@"'.format(data_dir)], include_directories: ['../src', stb], link_with: stb_image,
  dependencies: [toml, dependency('vulkan'), cc.find_library('m')])
foreach id : ['terrain'] + scenes_with_shaders_bin
  test('cycle ' + id, cycle, args: [id, '60'], env: {'BOARDMARKED_DATA': meson.project_build_root()}, timeout: 120, is_parallel: false)
endforeach
