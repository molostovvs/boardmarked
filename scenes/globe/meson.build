copies = []
foreach f : ['scene.toml', 'globe.glsl', 'points.vert', 'points.frag', 'arcs.vert', 'arcs.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/globe')
endforeach
custom_target('globe shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/globe')
