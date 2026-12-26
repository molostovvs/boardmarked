copies = []
foreach f : ['scene.toml', 'common.glsl', 'haze.vert', 'haze.frag', 'background.frag', 'lines.vert', 'lines.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/lattice')
endforeach
custom_target('lattice shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/lattice')
