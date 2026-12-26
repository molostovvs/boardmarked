copies = []
foreach f : ['scene.toml', 'common.glsl', 'veil.glsl', 'ground.glsl', 'ridges.vert', 'clouds.frag', 'ground.frag', 'heights.frag', 'light.frag', 'ridges.frag', 'view.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/cloud-sea')
endforeach
custom_target('cloud-sea shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/cloud-sea')
