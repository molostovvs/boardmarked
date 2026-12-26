copies = []
foreach f : ['scene.toml', 'country.glsl', 'kinds.glsl', 'noise.frag', 'sky.frag', 'land_vertex.glsl', 'land.glsl', 'far.vert', 'far.frag',
  'plain.vert', 'plain.frag', 'village.vert', 'village.frag', 'near.vert', 'near.frag', 'trees.png']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/night-train')
endforeach
custom_target('night-train shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/night-train')
