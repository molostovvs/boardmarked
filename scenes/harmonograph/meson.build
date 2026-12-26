copies = []
foreach f : ['scene.toml', 'paper.vert', 'paper.frag', 'curve.vert', 'curve.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/harmonograph')
endforeach
custom_target('harmonograph shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/harmonograph')
