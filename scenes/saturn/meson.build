copies = []
foreach f : ['scene.toml', 'common.glsl', 'sky.frag', 'far-moons.frag', 'rings.vert', 'rings.frag', 'pieces.vert', 'pieces.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/saturn')
endforeach
custom_target('saturn shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/saturn')
