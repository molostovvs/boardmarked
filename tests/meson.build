test('scenes', python, args: [files('scenes.py'), boardmarkedd], timeout: 300, is_parallel: false)

# Opens, draws, covers, uncovers and closes scenes many times: memory must not grow.
cycle = executable('cycle', 'cycle.c', '../src/compile.c', '../src/library.c', '../src/shader.c', '../src/spirv.c', '../src/terrain.c', '../src/vk.c', shaders,
  c_args: ['-DDATA_DIR="@0@"'.format(data_dir)], include_directories: ['../src', stb], link_with: stb_image,
  dependencies: [toml, dependency('vulkan'), cc.find_library('m')])
foreach id : ['terrain'] + shader_scenes
  test('cycle ' + id, cycle, args: [id, '60'], env: {'BOARDMARKED_DATA': meson.project_build_root()}, timeout: 120, is_parallel: false)
endforeach
