copies = []
foreach f : ['scene.toml', 'common.glsl', 'light.glsl', 'film.vert', 'film.frag', 'window.frag', 'barbs.vert', 'stems.vert', 'branches.frag',
    'sparks.vert', 'sparks.frag', 'branches.png']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/frost')
endforeach
custom_target('frost shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/frost')
