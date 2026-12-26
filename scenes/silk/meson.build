copies = []
foreach f : ['scene.toml', 'network.glsl', 'table.vert', 'sorted-blocks.frag', 'layers.frag', 'cloth.frag', 'weave.glsl', 'lower.vert', 'cast.vert', 'cast.frag',
  'upper.vert', 'thread.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/silk')
endforeach
custom_target('silk shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/silk')
