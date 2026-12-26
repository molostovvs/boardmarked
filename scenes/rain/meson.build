copies = []
foreach f : ['scene.toml', 'boat.glsl', 'common.glsl', 'shore.glsl', 'rings.vert', 'splashes.vert', 'streaks.vert', 'lake.frag', 'rings.frag', 'splashes.frag', 'streaks.frag', 'wind.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/rain')
endforeach
custom_target('rain shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/rain')
