copies = []
foreach f : ['scene.toml', 'common.glsl', 'floor.vert', 'floor.frag', 'shadows.vert', 'shadows.frag', 'waves.vert', 'waves.frag',
    'arcs.vert', 'arcs.frag', 'earlier.vert', 'earlier.frag', 'balls.vert', 'balls.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/pendulums')
endforeach
custom_target('pendulums shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/pendulums')
