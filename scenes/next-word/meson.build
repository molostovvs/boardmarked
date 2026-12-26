copies = []
foreach f : ['scene.toml', 'common.glsl', 'paper.vert', 'paper.frag', 'thread.frag', 'attention.vert', 'futures.vert', 'line.vert', 'words.vert',
    'words.frag', 'attention.png', 'futures.png', 'labels.png', 'words.png']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/next-word')
endforeach
custom_target('next-word shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/next-word')
