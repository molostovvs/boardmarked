copies = []
foreach f : ['scene.toml', 'common.glsl', 'outline.glsl', 'bell.vert', 'bell.frag', 'arms.vert', 'arms.frag', 'tentacles.vert', 'tentacles.frag',
    'snow.vert', 'snow.frag', 'small.frag', 'blur.frag', 'paper.frag', 'water.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/jellyfish')
endforeach
custom_target('jellyfish shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/jellyfish')
