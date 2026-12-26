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
if software_vulkan != '' and not fs.exists(software_vulkan)
  error('software_vulkan: there is no file ' + software_vulkan)
endif
foreach file : ['/usr/share/vulkan/icd.d/lvp_icd.json', '/usr/share/vulkan/icd.d/lvp_icd.' + host_machine.cpu_family() + '.json']
  if software_vulkan == '' and fs.exists(file)
    software_vulkan = file
  endif
endforeach
can_draw = software_vulkan != ''
if not can_draw
  software_vulkan = '/nonexistent'
  test('drawing', python, args: ['-c', 'print("skipped all tests that draw: the software driver lavapipe is missing"); raise SystemExit(77)'])
endif
cache_dir = meson.current_build_dir() / 'cache'
gpu = environment({'BOARDMARKED_DATA': meson.project_build_root(), 'BIN': boardmarkedd.full_path(), 'XDG_CACHE_HOME': cache_dir})
without_leaks_at_exit = 'detect_leaks=0:halt_on_error=1'
software = environment({'ASAN_OPTIONS': without_leaks_at_exit, 'BOARDMARKED_DATA': meson.project_build_root(), 'XDG_CACHE_HOME': cache_dir, 'VK_DRIVER_FILES': software_vulkan,
  'VK_LOADER_LAYERS_DISABLE': '~implicit~', 'LP_NUM_THREADS': '0'})
add_test_setup('default', is_default: true, exclude_suites: ['gpu'])

server_protocols = []
foreach xml : [meson.project_source_root() / 'protocol/wlr-layer-shell-unstable-v1.xml', meson.project_source_root() / 'protocol/plasma-window-management.xml',
    meson.project_source_root() / 'protocol/org-kde-plasma-virtual-desktop.xml', protocols / 'stable/viewporter/viewporter.xml']
  server_protocols += custom_target(fs.stem(xml) + '-server-protocol.h', input: xml, output: fs.stem(xml) + '-server-protocol.h',
    command: [wayland_scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
endforeach

cases = [
  'covering_stops_frames_and_uncovering_starts_them_100_times',
  'covered_wallpaper_frees_its_images',
  'status_tells_the_spread_of_the_gpu_times',
  'covered_at_start_draws_one_frame',
  'window_that_opens_after_the_first_question_is_seen',
  'each_monitor_is_covered_on_its_own',
  'only_an_open_special_workspace_covers',
  'fullscreen_mode_draws_behind_normal_windows',
  'finds_the_hyprland_of_its_compositor',
  'lost_event_stream_is_opened_again',
  'unknown_answer_of_hyprland_warns_and_draws',
  'draws_without_hyprland',
  'windows_of_kde_cover_when_they_hide_nearly_everything',
  'fullscreen_mode_draws_behind_many_windows_of_kde',
  'kde_covers_each_monitor_on_its_own',
  'windows_on_a_hidden_desktop_of_kde_do_not_cover',
  'windows_on_a_desktop_of_another_monitor_do_not_cover',
  'windows_in_a_hidden_activity_of_kde_do_not_cover',
  'animation_time_stands_still_while_covered',
  'never_faster_than_the_configured_fps',
  'fps_is_at_most_the_refresh_rate',
  'no_frame_before_the_compositor_asks',
  'compositor_that_asks_once_per_second_hides_the_wallpaper',
  'fps_0_draws_one_frame',
  'setting_changes_one_frame_of_a_stopped_wallpaper',
  'settings_change_without_a_restart',
  'last_of_many_changes_wins',
  'broken_config_keeps_the_picture',
  'wrong_setting_of_a_scene_changes_nothing_else',
  'broken_shader_keeps_the_picture',
  'scene_that_is_too_slow_keeps_the_picture',
  'scene_that_is_too_slow_in_the_other_theme_is_not_shown',
  'scene_that_becomes_too_slow_is_taken_away',
  'edited_scene_goes_on_at_the_same_time',
  'missing_scene_keeps_the_picture_until_it_appears',
  'list_goes_on_after_a_missing_scene',
  'next_and_previous_answer_with_the_scene_on_the_screen',
  'next_while_a_scene_opens_goes_to_the_one_after_it',
  'next_changes_only_the_named_monitor',
  'changes_of_the_scene_leave_no_pools_of_memory_behind',
  'show_answers_with_the_named_scene_on_the_screen',
  'status_knows_the_config_that_was_saved_before_it',
  'show_finds_a_scene_that_appeared_after_the_start',
  'reload_goes_on_with_a_scene_that_did_not_change',
  'reload_opens_a_scene_that_did_change',
  'watching_program_hears_every_change',
  'settings_window_alone_covers_only_without_a_watching_program',
  'playlist_counts_only_visible_time',
  'shuffle_shows_every_scene_once_in_a_round',
  'new_monitor_gets_a_wallpaper_and_a_removed_one_leaves',
  'monitors_that_come_and_go_quickly_do_no_harm',
  'monitor_that_leaves_while_its_scene_opens_does_no_harm',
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
  'first_frame_has_the_theme_of_the_desktop',
  'visible_wallpaper_changes_the_theme_softly',
  'covered_wallpaper_changes_the_theme_in_one_frame',
  'wallpaper_that_is_covered_on_the_way_gets_the_whole_theme',
  'still_wallpaper_changes_the_theme_in_one_frame',
  'slow_wallpaper_shows_the_new_theme_soon',
  'theme_of_the_config_needs_no_bus',
  'portal_that_never_answers_delays_nothing',
  'old_portal_is_asked_in_the_old_way',
  'portal_that_starts_again_is_asked_again',
  'bus_that_goes_away_changes_nothing',
  'each_theme_has_its_own_settings',
  'every_frame_has_the_step_of_a_moving_wallpaper',
  'highest_speed_works_with_a_buffer_across_the_end_of_the_loop',
]
defined = []
foreach name : cases
  defined += 'CASE(@0@)'.format(name)
endforeach
test_daemon = executable('test-daemon', 'test-daemon.c', 'desktop.c', server_protocols, protocol_sources, dependencies: dependency('wayland-server'),
  c_args: ['-DCASES=' + ' '.join(defined), '-DDAEMON="@0@"'.format(boardmarkedd.full_path()), '-DBUILD_ROOT="@0@"'.format(meson.project_build_root()),
    '-DCACHE="@0@"'.format(cache_dir), '-DSOFTWARE_VULKAN="@0@"'.format(software_vulkan), '-DASAN_OPTIONS="@0@"'.format(without_leaks_at_exit)], build_by_default: false)
foreach name : can_draw ? cases : []
  test(name, test_daemon, args: name, env: software, suite: 'daemon', depends: boardmarkedd, timeout: 120)
endforeach

faults = shared_module('faults', 'faults.c', dependencies: [dependency('vulkan').partial_dependency(compile_args: true, includes: true), cc.find_library('dl')], build_by_default: false)
fault_cases = [
  'files_of_a_removed_monitor_are_forgotten',
  'repaired_scene_replaces_the_fallback',
  'scene_with_a_wrong_setting_shows_the_default',
  'shader_in_a_new_subdirectory_is_watched',
  'scene_directory_that_comes_back_is_opened',
  'stays_covered_while_hyprland_does_not_answer',
  'another_scene_does_not_wait_for_one_that_compiles_forever',
  'corrected_shader_does_not_wait_for_one_that_compiles_forever',
  'only_a_few_scenes_that_compile_forever_run_at_once',
  'missing_memory_for_the_swapchain_keeps_the_picture',
  'missing_memory_for_the_buffers_keeps_the_picture',
  'error_of_the_driver_blames_the_scene',
  'stack_overflow_in_the_compiler_blames_the_scene',
  'lost_compositor_blames_no_scene',
  'scene_of_a_disabled_monitor_is_not_blamed',
  'suboptimal_swapchain_is_replaced_after_the_callback',
  'next_does_not_wait_while_the_monitor_is_off',
  'slow_rate_shows_a_new_setting_soon',
  'slow_rate_changes_the_scene_in_time',
  'status_is_text_in_utf_8',
]
defined = []
foreach name : fault_cases
  defined += 'CASE(@0@)'.format(name)
endforeach
test_faults = executable('test-faults', 'test-faults.c', 'desktop.c', server_protocols, protocol_sources, dependencies: dependency('wayland-server'),
  c_args: ['-DCASES=' + ' '.join(defined), '-DDAEMON="@0@"'.format(boardmarkedd.full_path()), '-DBUILD_ROOT="@0@"'.format(meson.project_build_root()),
    '-DCACHE="@0@"'.format(cache_dir), '-DSOFTWARE_VULKAN="@0@"'.format(software_vulkan), '-DASAN_OPTIONS="@0@:verify_asan_link_order=0"'.format(without_leaks_at_exit),
    '-DFAULTS="@0@"'.format(faults.full_path())], build_by_default: false)
foreach name : can_draw ? fault_cases : []
  test(name, test_faults, args: name, env: software, suite: 'faults', depends: [boardmarkedd, faults], timeout: 120)
endforeach

test('scenes', python, args: [files('scenes.py'), boardmarkedd], env: software, timeout: 120)
test('scenes on the GPU', python, args: [files('scenes.py'), boardmarkedd], env: gpu, suite: 'gpu', timeout: 300, is_parallel: false)

cycle = executable('cycle', 'cycle.c', '../src/compile.c', '../src/library.c', '../src/shader.c', '../src/spirv.c', '../src/vk.c', full_vert,
  c_args: ['-DDATA_DIR="@0@"'.format(data_dir)], include_directories: ['../src', stb], link_with: stb_image,
  dependencies: [toml, dependency('vulkan'), cc.find_library('m')])
foreach id : scenes_with_shaders_bin
  if can_draw
    test('scene ' + id, python, args: [files('shipped-scenes.py'), boardmarkedd, meson.project_build_root() / 'scenes' / id], env: software, timeout: 120)
  endif
  test('memory of ' + id + ' on the GPU', cycle, args: [id, '60'], env: gpu, suite: 'gpu', timeout: 120, is_parallel: false)
endforeach
if can_draw and get_option('b_sanitize') == 'none'
  test('memory of polyhedra', cycle, args: ['polyhedra', '60'], env: software, timeout: 120)
endif

test('covering on the live desktop', python, args: files('cover.py'), env: gpu, suite: 'gpu', timeout: 300, is_parallel: false)
benchmark('cost on the live desktop', files('live.sh'), env: gpu, suite: 'gpu', timeout: 900)
benchmark('GPU time of a frame', files('bench.sh'), env: gpu, suite: 'gpu', timeout: 300)

test('no comments', python, args: files('../tools/lint-comments.py'), suite: 'lint')
