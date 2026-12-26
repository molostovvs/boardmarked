copies = []
foreach f : ['scene.toml', 'common.glsl', 'relief.frag', 'daylight.vert', 'clouds.frag', 'view.frag', 'table.glsl', 'on-land.glsl', 'network.glsl',
    'roads.vert', 'roads.frag', 'travellers.vert', 'travellers.frag', 'glow.vert', 'glow.frag', 'towns.glsl', 'towns.vert', 'town-glow.vert', 'towns.frag',
    'terrain.png', 'moonlight.png', 'roads.png', 'distances.png']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/roads')
endforeach
custom_target('roads shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/roads')
