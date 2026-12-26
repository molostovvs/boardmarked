copies = []
foreach f : ['scene.toml', 'common.glsl', 'disk.glsl', 'twigs.vert', 'twigs.frag', 'leaves.vert', 'leaves.frag', 'near.frag', 'far.frag',
             'plaster.glsl', 'plaster.frag', 'wall.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/leaf-shadows')
endforeach
custom_target('leaf-shadows shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/leaf-shadows')
