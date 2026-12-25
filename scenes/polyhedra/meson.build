copies = []
foreach f : ['scene.toml', 'lines.vert', 'lines.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/polyhedra')
endforeach
custom_target('polyhedra shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/polyhedra')
