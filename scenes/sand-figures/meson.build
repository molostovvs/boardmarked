copies = []
foreach f : ['scene.toml', 'common.glsl', 'vibration.frag', 'grains-move.frag', 'plate.frag', 'grains.vert', 'grains.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/sand-figures')
endforeach
custom_target('sand-figures shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/sand-figures')
