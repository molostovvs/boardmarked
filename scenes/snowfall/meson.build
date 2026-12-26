copies = []
foreach f : ['scene.toml', 'common.glsl', 'near.glsl', 'stroke.glsl', 'tree.glsl', 'far-trees.vert', 'flakes.vert', 'middle-trees.vert', 'nearer-trees.vert', 'nearest-trees.vert', 'powder.vert', 'flakes.frag', 'forest.frag', 'keep.frag', 'powder.frag', 'trees.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/snowfall')
endforeach
custom_target('snowfall shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/snowfall')
