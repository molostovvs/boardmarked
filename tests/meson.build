sources = {
  'config': ['../src/config.c', '../src/library.c'],
  'hyprland': ['../src/hyprland.c'],
  'ipc': ['../src/ipc.c'],
  'watch': ['../src/watch.c'],
}
foreach name, parts : sources
  test(name, executable('test-' + name, 'test-' + name + '.c', parts, include_directories: '../src', dependencies: [toml, cc.find_library('m')],
    c_args: ['-DDATA_DIR="/nonexistent"', '-Wno-format-truncation'], build_by_default: false))
endforeach

software_vulkan = get_option('software_vulkan')
foreach file : ['/usr/share/vulkan/icd.d/lvp_icd.json', '/usr/share/vulkan/icd.d/lvp_icd.x86_64.json', '/usr/share/vulkan/icd.d/lvp_icd.aarch64.json']
  if software_vulkan == '' and fs.exists(file)
    software_vulkan = file
  endif
endforeach

server_protocols = []
foreach xml : [meson.project_source_root() / 'protocol/wlr-layer-shell-unstable-v1.xml', protocols / 'stable/viewporter/viewporter.xml']
  server_protocols += custom_target(fs.stem(xml) + '-server-protocol.h', input: xml, output: fs.stem(xml) + '-server-protocol.h',
    command: [wayland_scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
endforeach

cases = [
  'covering_stops_frames_and_uncovering_starts_them_100_times',
  'covered_wallpaper_frees_its_images',
  'covered_at_start_draws_one_frame',
  'window_that_opens_after_the_first_question_is_seen',
  'each_monitor_is_covered_on_its_own',
  'only_an_open_special_workspace_covers',
  'fullscreen_mode_draws_behind_normal_windows',
  'finds_the_hyprland_of_its_compositor',
  'lost_event_stream_is_opened_again',
  'unknown_answer_of_hyprland_warns_and_draws',
  'draws_without_hyprland',
  'animation_time_stands_still_while_covered',
  'never_faster_than_the_configured_fps',
  'fps_is_at_most_the_refresh_rate',
  'no_frame_before_the_compositor_asks',
  'fps_0_draws_one_frame',
  'setting_changes_one_frame_of_a_stopped_wallpaper',
  'settings_change_without_a_restart',
  'last_of_many_changes_wins',
  'broken_config_keeps_the_picture',
  'broken_shader_keeps_the_picture',
  'edited_scene_goes_on_at_the_same_time',
  'missing_scene_keeps_the_picture_until_it_appears',
  'list_goes_on_after_a_missing_scene',
  'next_and_previous_answer_with_the_scene_on_the_screen',
  'next_changes_only_the_named_monitor',
  'playlist_counts_only_visible_time',
  'shuffle_shows_every_scene_once_in_a_round',
  'new_monitor_gets_a_wallpaper_and_a_removed_one_leaves',
  'monitors_that_come_and_go_quickly_do_no_harm',
  'new_size_of_a_monitor_gives_a_picture_of_that_size',
  'scaled_and_rotated_monitors_get_real_pixels',
  'disabled_monitor_is_left_alone',
  'pause_and_resume_by_request',
  'second_daemon_is_refused',
  'starts_beside_the_files_of_a_killed_daemon',
  'scene_of_a_crash_is_not_opened_again_before_a_reload',
  'lost_compositor_ends_with_an_error',
  'sigterm_and_quit_end_without_an_error',
  'window_shows_what_render_writes',
  'without_a_config_the_window_shows_terrain_as_render_does',
  'buffer_of_a_scene_outlives_the_covered_time',
]
defined = []
foreach name : cases
  defined += 'CASE(@0@)'.format(name)
endforeach
test_daemon = executable('test-daemon', 'test-daemon.c', 'desktop.c', server_protocols, protocol_sources, dependencies: dependency('wayland-server'),
  c_args: ['-DCASES=' + ' '.join(defined), '-DDAEMON="@0@"'.format(boardmarkedd.full_path()), '-DBUILD_ROOT="@0@"'.format(meson.project_build_root()),
    '-DCACHE="@0@"'.format(meson.current_build_dir() / 'cache'), '-DSOFTWARE_VULKAN="@0@"'.format(software_vulkan)], build_by_default: false)
foreach name : cases
  test(name, test_daemon, args: name, suite: 'daemon', depends: boardmarkedd, timeout: 120)
endforeach
