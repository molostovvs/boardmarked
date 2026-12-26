copies = []
foreach f : ['scene.toml', 'common.glsl', 'paths.frag', 'glow.frag', 'blur.frag', 'hole.vert', 'hole.frag', 'stars.vert', 'stars.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/black-hole')
endforeach
custom_target('black hole shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/black-hole')
