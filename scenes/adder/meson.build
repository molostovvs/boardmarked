copies = []
foreach f : ['scene.toml', 'common.glsl', 'addition.glsl', 'value.glsl', 'path.glsl', 'thread.glsl', 'wave.glsl', 'ground.frag',
  'straight.vert', 'crossing.vert', 'thread.frag', 'veil.vert', 'veil.frag', 'bits.vert', 'bits.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/adder')
endforeach
custom_target('adder shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/adder')
