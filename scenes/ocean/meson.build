copies = []
foreach f : ['scene.toml', 'common.glsl', 'ripples.frag', 'clouds.frag', 'sky.frag', 'sea.vert', 'sea.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/ocean')
endforeach
custom_target('ocean shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/ocean')
