copies = []
foreach f : ['scene.toml', 'country.glsl', 'kinds.glsl', 'noise.frag', 'sky.frag', 'land.vert', 'land.frag', 'trees.png']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/night-train')
endforeach
custom_target('night-train shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/night-train')
