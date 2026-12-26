copies = []
foreach f : ['scene.toml', 'common.glsl', 'field.glsl', 'air.frag', 'sky.frag', 'cells.vert', 'cells.frag', 'stars.vert', 'stars.frag', 'cells.png']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/shoreline')
endforeach
custom_target('shoreline shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/shoreline')
