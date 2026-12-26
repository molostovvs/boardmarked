copies = []
foreach f : ['scene.toml', 'common.glsl', 'faces.glsl', 'solid.glsl', 'planes.glsl', 'tiles.glsl', 'echo.vert', 'solid.vert', 'background.frag', 'echo.frag', 'solid.frag']
  copies += fs.copyfile(f, install: true, install_dir: data_dir / 'scenes/polyhedra')
endforeach
custom_target('polyhedra shaders', input: copies, output: 'shaders.bin', command: [boardmarkedd, 'compile', '@OUTDIR@', '@OUTPUT@'],
  build_by_default: true, install: true, install_dir: data_dir / 'scenes/polyhedra')
