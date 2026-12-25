fs.copyfile('scene.toml', install: true, install_dir: data_dir / 'scenes/terrain')
custom_target('terrain.bin', input: '../../tools/terrain-bake.py', output: 'terrain.bin', build_by_default: true,
  command: [python, '@INPUT@', '21', '@OUTPUT@'], install: true, install_dir: data_dir / 'scenes/terrain')
