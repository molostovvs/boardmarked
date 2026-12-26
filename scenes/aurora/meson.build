copies = []
foreach f : ['scene.toml', 'common.glsl', 'rays.vert', 'rays.frag', 'glow.vert', 'glow.frag', 'morning.glsl', 'landscape.frag', 'blotches.frag', 'night.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/aurora')
endforeach
custom_target('aurora shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/aurora')
