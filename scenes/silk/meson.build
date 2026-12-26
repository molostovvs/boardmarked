copies = []
foreach f : ['scene.toml', 'cloth.glsl', 'air.frag', 'shadow.vert', 'shadow.frag', 'threads.vert', 'threads.frag', 'threads.png']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/silk')
endforeach
custom_target('silk shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/silk')
