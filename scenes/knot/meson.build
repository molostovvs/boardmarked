copies = []
foreach f : ['scene.toml', 'paper.vert', 'paper.frag', 'knot.glsl', 'shading.vert', 'shading.frag', 'strands.vert', 'strands.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/knot')
endforeach
custom_target('knot shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/knot')
