copies = []
foreach f : ['scene.toml', 'movement.glsl', 'surface.glsl', 'polish.glsl', 'polish.frag', 'plate.frag', 'parts.vert', 'parts.frag', 'hairspring.vert',
  'hairspring.frag', 'bridge.vert', 'bridge.frag', 'marks.vert', 'marks.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/watch')
endforeach
custom_target('watch shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/watch')
