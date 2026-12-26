copies = []
foreach f : ['scene.toml', 'common.glsl', 'distance.glsl', 'plant.glsl', 'sky-and-field.vert', 'woods.vert', 'horizon.vert', 'farthest.vert', 'far.vert', 'fireflies.vert', 'middle.vert', 'near.vert', 'sky-and-field.frag', 'woods.frag', 'horizon.frag', 'fireflies.frag', 'plants.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/meadow')
endforeach
custom_target('meadow shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/meadow')
