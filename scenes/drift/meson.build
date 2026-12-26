copies = []
foreach f : ['scene.toml', 'paper.vert', 'paper.frag', 'particles.vert', 'particles.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/drift')
endforeach
custom_target('drift shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/drift')
