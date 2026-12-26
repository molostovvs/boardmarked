copies = []
foreach f : ['scene.toml', 'common.glsl', 'disk.frag', 'plate.frag', 'stars.vert', 'stars.frag', 'marks.vert', 'marks.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/galaxy')
endforeach
custom_target('galaxy shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/galaxy')
