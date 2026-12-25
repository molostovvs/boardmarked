project('boardmarked', 'c', version: '0.1.0', license: 'AGPL-3.0-or-later', meson_version: '>=1.3.0',
  default_options: ['c_std=gnu17', 'buildtype=debugoptimized', 'warning_level=2', 'b_lto=false'])

cc = meson.get_compiler('c')
add_project_arguments(cc.get_supported_arguments('-Wno-unused-parameter', '-Wno-missing-field-initializers'), language: 'c')

bin_dir = get_option('prefix') / get_option('bindir')
share_dir = get_option('prefix') / get_option('datadir')
data_dir = share_dir / 'boardmarked'
license_dir = share_dir / 'licenses/boardmarked'
glslc = find_program('glslc')
cargo = find_program('cargo', version: '>=1.90')
fs = import('fs')
python = find_program('python3')
scanner = dependency('wayland-scanner', native: true)
protocols = dependency('wayland-protocols').get_variable('pkgdatadir')

gui = get_option('gui') and fs.is_dir('crates/boardmarked-gui')
subdir('crates')
subdir('data')

subdir('src')
subdir('scenes')
subdir('tests')

# `meson devenv -C build` runs the uninstalled programs with the scenes of this checkout.
dev = environment()
dev.set('BOARDMARKED_DATA', meson.project_build_root())
dev.prepend('PATH', meson.project_build_root() / 'src', meson.project_build_root() / 'crates')
meson.add_devenv(dev)
