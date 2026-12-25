copies = []
foreach f : ['scene.toml', 'rings.vert', 'rings.frag', 'water.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/rain')
endforeach
custom_target('rain shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/rain')
