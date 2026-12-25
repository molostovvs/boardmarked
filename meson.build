project('boardmarked', 'c', version: '0.1.0', license: 'AGPL-3.0-or-later', meson_version: '>=1.3.0',
  default_options: ['c_std=gnu17', 'buildtype=debugoptimized', 'warning_level=2', 'b_lto=false'])

cc = meson.get_compiler('c')
add_project_arguments(cc.get_supported_arguments('-Wno-unused-parameter', '-Wno-missing-field-initializers'), language: 'c')

data_dir = get_option('prefix') / get_option('datadir') / 'boardmarked'
glslc = find_program('glslc')
fs = import('fs')
python = find_program('python3')
scanner = dependency('wayland-scanner', native: true)
protocols = dependency('wayland-protocols').get_variable('pkgdatadir')

subdir('src')
subdir('scenes')
subdir('tests')

# `meson devenv -C build` runs the uninstalled programs with the scenes of this checkout.
dev = environment()
dev.set('BOARDMARKED_DATA', meson.project_build_root())
dev.prepend('PATH', meson.project_build_root() / 'src')
meson.add_devenv(dev)
