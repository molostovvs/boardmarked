copies = []
foreach f : ['scene.toml', 'terrain.glsl', 'terrain.vert', 'terrain.frag', 'glow.vert', 'glow.frag', 'blur.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/terrain-next')
endforeach
custom_target('terrain-next shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/terrain-next')
