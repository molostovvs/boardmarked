copies = []
foreach f : ['scene.toml', 'common.glsl', 'film.frag', 'crystals.vert', 'crystals.frag', 'window.vert', 'window.frag', 'branches.png', 'grains.png']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/frost')
endforeach
custom_target('frost shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/frost')
