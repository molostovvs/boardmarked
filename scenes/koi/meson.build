copies = []
foreach f : ['scene.toml', 'common.glsl', 'swimming.glsl', 'waves.vert', 'waves.frag', 'bottom.frag', 'paper.frag', 'shadows.vert', 'shadows.frag', 'pond.frag',
    'fish.vert', 'fish.frag', 'strokes.vert', 'strokes.frag', 'floating.vert', 'floating.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/koi')
endforeach
custom_target('koi shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/koi')
