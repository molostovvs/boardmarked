copies = []
foreach f : ['scene.toml', 'common.glsl', 'space.vert', 'milky-way.frag', 'space.frag', 'stars.vert', 'stars.frag', 'dial.vert', 'dial.frag', 'orbits.vert', 'orbits.frag', 'asteroids.vert', 'asteroids.frag', 'bodies.vert', 'bodies.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/solar-system')
endforeach
custom_target('solar-system shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/solar-system')
