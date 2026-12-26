configure_file(input: 'boardmarked.service.in', output: 'boardmarked.service', configuration: {'bindir': bin_dir},
  install: true, install_dir: get_option('prefix') / 'lib/systemd/user')
configure_file(input: 'boardmarkedd.desktop.in', output: 'boardmarkedd.desktop', configuration: {'bindir': bin_dir},
  install: true, install_dir: share_dir / 'applications')

if gui
  install_data('boardmarked.desktop', install_dir: share_dir / 'applications')
  install_data('boardmarked.svg', install_dir: share_dir / 'icons/hicolor/scalable/apps')
  install_data('../crates/boardmarked-gui/fonts/OFL.txt', rename: 'LICENSE.B612', install_dir: license_dir)
  install_data('io.github.molostovvs.boardmarked.metainfo.xml', install_dir: share_dir / 'metainfo')
endif

install_man('boardmarkedd.1')
man_dir = get_option('prefix') / get_option('mandir')
directory_with_a_page_per_command = 'man1'
custom_target('man pages and completions', input: '../docs/config.md',
  output: [directory_with_a_page_per_command, 'boardmarked.5', 'boardmarked', '_boardmarked', 'boardmarked.fish'],
  command: [rust[1], '@OUTDIR@', '@INPUT@'], build_by_default: true, install: true,
  install_dir: [man_dir, man_dir / 'man5', share_dir / 'bash-completion/completions', share_dir / 'zsh/site-functions',
    share_dir / 'fish/vendor_completions.d'])

install_data('../docs/config.md', '../docs/ipc.md', '../docs/scenes.md', install_dir: share_dir / 'doc/boardmarked')
install_subdir('../skills', install_dir: data_dir)

install_data('../LICENSE', '../protocol/LICENSE.LGPL-2.1', install_dir: license_dir)
install_data('../protocol/LICENSE', '../third_party/stb/LICENSE', '../third_party/tomlc17/LICENSE', install_dir: license_dir,
  rename: ['LICENSE.wayland-protocols', 'LICENSE.stb', 'LICENSE.tomlc17'])
