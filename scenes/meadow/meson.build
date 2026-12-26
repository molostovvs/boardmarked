copies = []
foreach f : ['scene.toml', 'common.glsl', 'plant.glsl', 'far.vert', 'fireflies.vert', 'middle.vert', 'near.vert', 'distance.frag', 'fireflies.frag', 'plants.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/meadow')
endforeach
custom_target('meadow shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/meadow')
