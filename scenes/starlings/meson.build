copies = []
foreach f : ['scene.toml', 'common.glsl', 'sky.frag', 'marsh.frag', 'birds.vert', 'birds.frag', 'reeds.vert', 'reeds.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/starlings')
endforeach
custom_target('starlings shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/starlings')
