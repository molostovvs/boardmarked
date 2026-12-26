wayland_scanner = find_program(scanner.get_variable('wayland_scanner'))
protocol_sources = []
foreach xml : [meson.project_source_root() / 'protocol/wlr-layer-shell-unstable-v1.xml', meson.project_source_root() / 'protocol/plasma-window-management.xml',
    meson.project_source_root() / 'protocol/org-kde-plasma-virtual-desktop.xml', protocols / 'stable/xdg-shell/xdg-shell.xml',
    protocols / 'stable/viewporter/viewporter.xml', protocols / 'unstable/linux-dmabuf/linux-dmabuf-unstable-v1.xml']
  name = fs.stem(xml)
  protocol_sources += custom_target(name + '-protocol.c', input: xml, output: name + '-protocol.c',
    command: [wayland_scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
  protocol_sources += custom_target(name + '-client-protocol.h', input: xml, output: name + '-client-protocol.h',
    command: [wayland_scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
endforeach

full_vert = custom_target('full.vert', input: 'shaders/full.vert', output: 'full.vert.inc',
  command: [glslc, '-O', '--target-env=vulkan1.3', '-mfmt=num', '-o', '@OUTPUT@', '@INPUT@'])

tomlc17 = static_library('tomlc17', '../third_party/tomlc17/tomlc17.c', c_args: '-w')
stb = include_directories('../third_party/stb', is_system: true)
stb_image = static_library('stb_image', '../third_party/stb/stb_image.c', include_directories: stb, c_args: '-w')
toml = declare_dependency(link_with: tomlc17, include_directories: include_directories('../third_party/tomlc17'))

boardmarkedd = executable('boardmarkedd', 'main.c', 'compile.c', 'config.c', 'cost.c', 'crash.c', 'gpu.c', 'hyprland.c', 'ipc.c', 'kde.c', 'library.c', 'monitor.c',
  'offscreen.c', 'playlist.c', 'session_bus.c', 'shader.c', 'spirv.c', 'status.c', 'vk.c', 'watch.c', protocol_sources, full_vert,
  c_args: ['-DDATA_DIR="@0@"'.format(data_dir), '-DVERSION="@0@"'.format(meson.project_version())],
  include_directories: stb, link_with: stb_image,
  dependencies: [toml, dependency('wayland-client'), dependency('vulkan'), dependency('threads'), cc.find_library('m')],
  install: true)
