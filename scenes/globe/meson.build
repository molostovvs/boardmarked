copies = []
foreach f : ['scene.toml', 'common.glsl', 'earth.frag', 'aurora.vert', 'aurora.frag', 'earth.jpg', 'lights.png', 'glow.png']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/globe')
endforeach
custom_target('globe shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/globe')
