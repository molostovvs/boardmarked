copies = []
foreach f : ['scene.toml', 'map.vert', 'map.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/contours')
endforeach
custom_target('contours shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/contours')
