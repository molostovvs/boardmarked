# Internals

Facts from outside that the code depends on and cannot show: what drivers and compositors do. The code has no comments,
so this is where to look when something seems pointless. Each entry starts with the name that you find in the code.

## Daemon

- `hypr_ask`: Hyprland sends frame callbacks to a layer that windows cover completely, too. So the daemon has to ask what
  covers a monitor.
- `last_frame_may_not_be_on_screen`: Hyprland 0.57 can stop updating a surface for good when a new swapchain replaces one
  whose last frame is not on the screen yet. So the images stay until the frame callback has come.
- `forget_callback_that_was_never_committed`: the driver commits the surface when it presents. A present that failed did not
  commit the callback either, so it will never come.
- `ignored_by_compositor`: a compositor sends no frame callbacks to a surface that nobody can see, for example on a monitor
  that is off. That is the only sign of it outside of Hyprland and KDE. Behind windows Sway 1.12 sends none, niri 26.04 one
  each 995 ms, and KWin 6.8 all of them.
- `ask_again_without_a_frame`: a late callback comes from niri, which sends one per second also to a hidden surface, or from a
  compositor that shows the surface again. Only the time of the next answer tells which one it is. The damage makes sure
  that a compositor which draws only changes answers at all.
- `kde.c`: KWin tells its windows only through a protocol that was made for the taskbar of Plasma. The wallpaper and the
  panels of Plasma are layers and not in that list.
- `boardmarkedd.desktop`: KWin 6.1 to 6.7 offer that protocol only to a program whose desktop file asks for it, and find the
  file by the path in `Exec`. KWin 6.8 offers it to every program outside of a sandbox.
- `WINDOWS_VERSION`: Plasma 5.27 and 6.0 both have version 16 of that protocol. The desktop of Plasma 5.27 is a window in the
  list, so it would always cover the wallpaper.
- `current_activity`: with the activity manager of Plasma each window is in an activity, also when there is only one. Only
  D-Bus tells the current one.
- `ONLY_WHEN_IT_RUNS`: a question over D-Bus would start the activity manager, also in a KWin without Plasma.
- `EVERY_MONITOR`: before version 4 of the protocol all monitors show the same virtual desktop.
- `POINTS_LEFT_FOR_PANELS_AND_GAPS`: tiled windows leave gaps, and a panel lies beside them, not in the list. So the daemon
  looks at 32 x 32 points, and a tenth of them may be in sight.
- `needs_a_frame` in `create_surface`: also a covered monitor gets one picture, so that it is never without one when a window
  moves away.
- `compositor_can_scale`: without a viewport a compositor takes one pixel of the image for each unit of its layout.
- `animation_seconds` adds up the frames that were drawn instead of reading the clock, so a wallpaper that was hidden goes on
  where it stopped.
- `common_tick_after`: ticks are multiples of the period, so that monitors with the same rate wake the daemon up together.
- `exit_without_handlers_of_the_driver`: the exit handlers of a graphics driver may hang after a lost device, or while a
  thread still compiles in the driver.
- `block_quit_signals_also_in_later_threads`: threads inherit the mask, so a signal interrupts only the `ppoll` that allows it.
- `driver_has_read_events_for_us`: the Vulkan driver reads from the same Wayland connection.
- `compositor_can_wait_for_the_next_frame`: an event that is not urgent is read together with the next frame, because each
  wakeup costs more than reading it.
- `SECONDS_FOR_EDITORS_TO_FINISH`: editors change a file in several steps.
- `SECONDS_TO_KEEP_IMAGES_FOR_MORE_CHANGES`: a slider sends many changes, and new images for each one would be slow.
- `hypr_find`: `HYPRLAND_INSTANCE_SIGNATURE` is not enough, because tmux and systemd can hand on the one of a dead session.
  The process at the other end of the Wayland socket is the right Hyprland.
- `never_changes_the_cover`: these events come often, for example with every new title of a terminal. An event that is cut
  at the end of the buffer may not be recognized, which only costs one more question.
- `LONGEST_WAIT_FOR_HYPRLAND_US`: a Hyprland that hangs must not hang the daemon.
- `lock_until_the_process_ends`: the kernel drops the lock with the process, so whoever holds it may replace the socket
  that a crashed daemon left behind.
- `ipc_answer` writes without waiting: an answer is much smaller than the buffer of a socket.
- `MOST_DIRECTORIES_AND_LINKS`: somebody may name a home directory as a scene.
- `watch_file` walks along the path like the kernel does. A change can happen where a symlink stands, where a part is
  missing, and in the directory of the file itself. What to watch can change with every event, so the paths are named again
  after each one, and before the files are read: a change in between would be lost.
- `is_helper_file_of_an_editor`: editors put hidden and backup files next to the one they save.
- `crash_open`: after a crash systemd starts the daemon again, and the scene that broke the graphics driver would break it
  again, until systemd gives up. So the daemon leaves the names of the scenes on screen in a file, and does not open those again.
- `crash_enter_thread`: a full stack leaves no room for the signal handler, so each thread needs another stack for it.
- `M_ARENA_MAX`: glibc gives each thread that allocates a pool of its own and keeps it for later threads. A scene opens in a
  thread, and the pool kept up to 30 MB of what the driver of NVIDIA had needed to compile its shaders.
- `give_free_memory_back`: glibc returns free memory to the system only from the end of a pool. After all scenes both
  measures together leave 33 MB instead of 48 MB, or 52 MB instead of 86 MB when the driver had to compile the shaders. The
  compiler of NVIDIA keeps 15 MB of that until the process ends.

- `session_bus.c` speaks D-Bus itself, because it needs five calls and three signals. `libsystemd` took 0.18 MB more memory and
  0.15 ms more at every start, also with `theme = "dark"`, and not every system has it.
- `session_bus_open` sends everything at once and waits for nothing: the bus reads the login and the calls after it in order. The
  portal may need seconds to start, because the first question starts it, or never answer.
- `read_in_old_portals`: before version 2 of its settings the portal has no `ReadOne`, and `Read` puts the value into two
  variants.
- `preference_changes` names the setting (`arg0`, `arg1`), so that the bus does not wake the daemon up for fonts and cursors.
- `portal_starts`: the theme can change while the portal is away. So it is asked again when it comes back.
- `session_bus_open` in `read_config`: a bus that went away usually ends with the session, so only a change of the config looks
  for a new one. Until then the last theme stays.
- `read_config` in `run` comes before the connection to the compositor, so the answer of the portal is there before the first
  frame.
- `shows_the_theme` makes a frame necessary until the whole way is done. So a wallpaper that gets covered on the way does not
  stop between the themes, and one with a low rate does not need many seconds for it.

## Vulkan

- `disable_layers_for_games`: overlays and frame generators install layers into every Vulkan process.
- `driver_found_no_device`: a driver without a device of its own can make `vkEnumeratePhysicalDevices` fail.
- `DEVICE_OF_THE_COMPOSITOR`: images from another graphics card are copied for each frame. The main device in the feedback
  of linux-dmabuf says which one the compositor uses. When it does not say it, the integrated one is the usual one.
- `vk_try_allocate` puts everything in one block, because the NVIDIA driver rounds every block up to 2 MiB.
- `vk_pipeline` returns NULL: a driver may refuse a shader that is correct SPIR-V.
- `scene_open` runs on a thread of its own while another scene draws. Two threads must not use the same
  queue or command pool of Vulkan, so `scene_open` records and submits nothing.
- `vk_close_output`: the compositor goes on showing the last frame of a closed swapchain.
- `LONG_ENOUGH_TO_SEE_RETURNED_IMAGES_NS`: without explicit sync, the NVIDIA driver does not look for images that the
  compositor gave back when the timeout is below 1 us, and the wallpaper stands still after two frames.
- `spare` in `acquire_from_swapchain`: which image arrives is known only afterwards, so there is one semaphore more than
  images. The one that the image had before is free: `vk_acquire` waits for the submission that waited for it.
- `FRAMES_BETWEEN_TIMED_ONES`: timestamps make a frame about 2 % longer.
- `vk_new_gpu_ms_without_still_passes`: the first frame of new images also draws the `still` passes. Windows that come and go
  would make it a large part of the measured frames. It asks the fence, because the queries hold the times of an earlier frame
  until the GPU begins the new one.
- `VK_IMAGE_LAYOUT_PRESENT_SRC_KHR` needs no stage in `vk_barrier`, because the semaphore for presenting covers it.

## Terrain

- `ROWS`, `COLUMNS`: a GPU takes in only so many triangles per clock, however small they are. Nearly all the time of this
  scene goes there, and hardly any into its pixels, so a finer mesh costs time even where nobody sees it.
- `cull = "back"` in `scene.toml` saves a tenth of the GPU time and changes no pixel: the rows go from far to near, so the
  near side of a hill covers its far side anyway.
- `line_spacing` comes from the slope of the ground, not from `fwidth`: a GPU takes derivatives from blocks of 2 x 2 pixels,
  and at the edge of a hill such a block sees two hills. That draws dotted edges that flicker.
- `EDGE_ON_SPACING`, `FACING_THAT_COVERS`: the buffer for the glow takes one sample for 4 x 4 pixels of the screen, without
  antialiasing. A bright slope that comes out from behind a hill switched on whole rows of samples at once, and the glow
  jumped. So slopes give less light when they are seen edge-on, and the edge of a hill is transparent in that buffer. A
  wider blur did not help, and mipmaps cost 0.1 ms.
- `whole_turns`: a wave fits into the loop only when it turns a whole number of times.

## Meadow

- `MOST_FIREFLIES`, `GRAINS_ON_A_SIDE`: loops with a constant count, because the driver of Intel unrolls only those. A loop up to
  `param_fireflies` reads the table `FIREFLY_CHANCE` from memory in each pass, and took more time than the rest of the vertex shader.
- `draw_plant_of_many`: the integrated graphics of Intel need longer for 30000 instances with 10 vertices than for 1000 with
  300, so one instance holds many small plants. `middle.vert` has 16 vertices for a plant and gains nothing from it.
- `sky-and-field.vert`: sky and near field are so smooth that a coarse grid shows the same colors. Only the field near the horizon
  is finer than that, and `horizon.frag` computes it for each pixel.
- `spikelets` looks only at the grains on the side of the pixel, and `pitches_down_to_the_lowest_grain` is the most that a grain
  with its awn reaches up from its foot. Most of the time of a pixel goes there.

## Cloud sea

- `is_deep_in_clouds`: more than half of the mountains lie below the clouds, and shading them there took most of the time on
  integrated graphics. A strip ends early only when both of its rows are deep, because the front slopes of far mountains are
  steep, and the shore line lies in the middle of a strip there.
- `OVERLAP`: only the crest of a strip fades out over a pixel. The others end where the next one begins, and without half a pixel
  more there would be holes where a strip is twisted.
- `veil`: the clouds between a mountain and the camera change slowly, so the vertex shader looks for them. It hands on the
  logarithm of the mist, because the mist itself grows by a power of e in each `MIST_HEIGHT` and cannot be linear in between.
- `FARTHEST_WITH_NARROW_STRIPS`: the front slopes of the mountains behind it are single strips, much too high for a value that is
  linear in between, so the fragment shader looks for the clouds there. Few pixels are that far away.
- `PIXELS_OF_A_COLUMN`: triangles that are only some pixels wide cost integrated graphics more than their pixels.
- `MASSIFS` as the end of the loop in `ridges.vert`: the driver of Intel unrolls a loop with a constant count. Another one reads
  `FIRST_ROW` from memory in each pass.

## Shader engine

- `bottom_row_first`, `top_row_first`: WebGL stores a buffer with its bottom row first and shaders from there count on
  it. The screen of Vulkan starts at the top. So only a pass to the screen is flipped, together with `gl_FragCoord` and
  the sign of `dFdy`.
- `MARK_R`, `MARK_G`, `MARK_B`: hardly a color that a shader draws by itself.
- `LARGEST_OFFSET_ALIGNMENT`: Vulkan does not allow a device to ask for more than 256 bytes.
- `LOOP_LIMIT`: a shader that runs for some seconds makes the driver reset the GPU (Xid 109 on NVIDIA), and the whole
  desktop stands still until then. Vulkan cannot interrupt a draw, so the loops of a shader count themselves. The counter
  has no name in GLSL, so no shader can change it. `bm_loops` in GLSL only gives its value to `bm_finish`.
- `is_allowed` looks at the SPIR-V, because macros and continued lines can hide words in the text of a shader. With
  `GL_EXT_spirv_intrinsics` a shader could contain any instruction, also a loop that is not counted. `glslang` writes the
  name of an extension into the SPIR-V when the shader names it.
- `may_enable_all_extensions`: `#extension all : warn` allows `GL_EXT_spirv_intrinsics` too, and only new versions of
  `glslang` write its name into the SPIR-V then. A macro cannot make a directive, so the text is enough to find this one.
- `MOST_INSTRUCTIONS`: drivers replace each call by the function. 30 functions that call the one before twice are 1.7 KB of
  GLSL and filled 15 GB in half a minute. Near this limit a pipeline took 0.5 s and 90 MB on NVIDIA and 0.2 s on lavapipe.
  Exception: 800 writes to changing places of an array of 64 `vec4` took NVIDIA 17 s, but little memory.
- `INSTRUCTIONS_FOR_A_NUMBER_IN_MEMORY`: a local array of 100 million numbers took 7 GB in the driver of NVIDIA. Lavapipe needs
  0.4 s for one of 4000 numbers and 9 s for 16000.
- `MOST_INSTRUCTIONS_OF_AN_UNROLLED_LOOP`: short loops inside of short loops multiply, so a large one is counted like a long one.
- `MOST_INSTRUCTIONS_FOR_ALL_VERTICES`: the work of vertices does not shrink with the picture, so even the first small draw of
  `stops_the_desktop` does all of it. At this limit a pass takes 2 to 7 ms on an RTX 3070 Ti.
- `passes_of_short_counting_loop`: a driver unrolls a short loop only when nothing inside of it is counted, so these are
  counted once, before they begin.
- `goes_into_fract`, `NO_CONTRACTION`: a driver may join a multiplication and an addition, which rounds once instead of
  twice, and it decides that anew at each place. Then `hash(i + 1.0)` in one pixel differs from `hash(i)` in the next, and
  `fract(sin(x) * 43758.5)` makes a visible seam of it.
- `bm_dot`: NVIDIA rounds the sum inside of `dot()` differently from place to place, also with `NO_CONTRACTION`. The
  same happens in `length()`, which stays as it is: its error is too small to see in usual noise.
- `bm_finish`: NaN in a color is black in WebGL, and undefined in Vulkan.
- `PATCH_VERSION`: is a part of the cache key. SPIR-V in the caches of users stays as it was until this number changes.
- `TRIES_BEFORE_A_REFUSAL`, `fastest_gpu_ms`: the measured time includes the waiting for other programs. On a busy machine a
  single wait looked like a slow shader, and 6 to 12 of 126 good pictures were refused.
- `SECONDS_BETWEEN_FRAMES_THAT_ARE_ALL_TIMED`: `FRAMES_BETWEEN_TIMED_ONES` frames of a scene that became slow later take a
  minute or more. One slow frame can be the waiting for a game, so a scene is taken away only when it stays slow.
- `ms_when_small_draws_only_wait`: a GPU draws some thousand pixels at the same time, so 16 x 16 pixels of a slow shader take
  as long as 64 x 64. Two small sizes with the same time say nothing about a large one, which may stop the GPU (Xid 109).
- `growing_widths`: the time of an unknown shader is only safe to find out in small steps, because a long draw stops the
  desktop. `expected_ms` needs two sizes: a part of the time, such as that of the vertices, does not grow with the picture.
- `scene_is_shipped`: compiled shaders in a scene from the internet could hold anything. Drivers do not check SPIR-V, and
  `patch_spirv` with its `LOOP_LIMIT` works only on what `glslc` wrote.
- `disarm_hidden_includes`: `glslc` always allows `#include`, also without the extension, and would open any file of the
  user. The preprocessor accepts comments and continued lines between and inside of the words of a directive, so the search
  knows them. It ignores whether a `#` is itself in a comment, where a space in its place changes nothing.
- `limit_glslc`: nested macros of a few lines need all memory of the machine. When memory is missing, `glslc` ends without
  any message. `posix_spawn` cannot set limits, so they come right after the start.
- `sigemptyset` in `start_glslc`: the daemon blocks SIGTERM, a child inherits that, and `systemctl stop` would wait for it.
- `wraps_around`: a counter in a shader has 32 bits and starts again at the other end, so such a loop may never end.
- `find_jump_around`: a thing that pops changes its block of pixels once, and hardly in the frames beside it. Something that
  moves fast or flickers changes it in the frames beside it too. The built-in scenes stay below 0.8 levels, one small ring
  that pops changes 1.2 to 2.3.
- `share_that_disturbs_text`: black text has a contrast of 5 on a gray of half brightness, and less on a darker one, which is
  hard to read. A picture can still be too dark for the light theme when all text on it is readable: a gray of 160 next to
  white windows looks like a dirty one.
- `LEAST_CONTRAST`, `TOO_DARK_PEAK`: 40 levels below white and 40 above black are about the same step for the eye, and in
  both cases thin lines are just visible.
- `opened_scene_stops_the_desktop` tries both themes, because the desktop can change its theme at any time later.
- `shares_of_the_loop`: authors divide a loop into whole numbers of cycles, so mistakes gather at its simple fractions.
- `fastest_ms_with_still_passes_at`: the first draw is the longest, so the limit of `stops_the_desktop` belongs to it. The time
  of a frame does not: `still` passes that take longer than `SAFE_MS` once looked like the time of each frame.
- `median_gpu_ms_at_full_clocks`: an idle GPU runs at a low clock, and needs some time under load to leave it.
- `check` draws in a child process, because a bad shader can crash the driver inside of the process.

## Rust programs

- `tiny-skia`, a feature of `iced` in `boardmarked-gui/Cargo.toml`: the window draws in software because it is still most
  of the time. With `wgpu` the same window took 89 MB instead of 18 MB, its first frame came after 260 ms instead of
  26 ms, and dragging a slider for 2 s cost 889 ms of CPU time instead of 313 ms.
- `Crisp`, `px`: tiny-skia blurs a line that lies between two pixels. So one unit of iced is one pixel of the screen
  (`scale_factor` in `main.rs` cancels the scale of the compositor), and every widget starts and ends at a whole pixel.
- `pictures::scale`: tiny-skia places a picture that it has to scale up to a pixel beside its frame, and draws it slower
  and rougher than one that already has the right size.
- `Glide`: iced moves the content by a whole notch of the wheel at once, 60 px. `Glide` spreads it over the next frames, in
  whole pixels, and asks for no more frames as soon as the content stops. A touchpad sends small steps already, so they pass
  through.
- `first_and_largest_damage`: iced_tiny_skia repaints the parts that changed, and does not see that they overlap. A step of the
  scenes gave up to 102 parts and cost 95 ms, a repaint of the whole window 3 ms. iced merges the parts in the order of the
  distance of their center from the corner of the window. So an empty layer that is larger than the scroll area lies around
  that corner, comes first and takes in the others. Its size follows from the places of the widgets, so it counts as
  changed only when something moved.
- `focus` in `style.rs`: tiny-skia blends a transparent border like any other, over the whole area of a card.
- `Effect::MeasureWindow`: after a change of the scale, iced 0.14 converts the size in `Resized` by the scale from before.
  Only a question for the size gets the right one.
- `desktop::follow` speaks D-Bus itself. The feature `linux-theme-detection` of iced does the same with 37 more crates and an
  executor of its own. The method `Read` of the portal is older than `ReadOne` and puts the answer into two variants, so
  `number_in_a_variant` looks for the inner one.
- `LONGEST_WAIT_FOR_THE_THEME`: the portal answers within a few ms, so the first picture has the right theme already. The first
  question of a session may have to start the portal, and the window does not wait for that.
- `graphics_cards`: the times of the scenes were measured on the cards that are named there, so another card makes them void.
- `OneThread`: the thread pool of iced starts one thread for each core, for the few streams that this window has.
- `started_once`: iced asks for a start function that could run again, but calls it once.
- `only_settings` in `hypr_cover`: Hyprland tells for a workspace only the title of its last window, so the title of the
  window is fixed, and the daemon believes it only while a program watches on the socket.
- `disk::watch`: inotify can watch only what exists, so the directories are created first. Watching their parents would
  wake the window up for the files of other programs. Hidden files are the unfinished ones of editors.
- `daemon::start` writes the output of the daemon to `boardmarkedd.log` in the cache directory. With a pipe that nobody
  reads after the start, the daemon would stop at the write that fills it.
- `trash::put` follows <https://specifications.freedesktop.org/trash-spec/>: creating the `.trashinfo` file reserves the
  name, and the date is local time, which the standard library does not know, so `date` gives it.
- Files cannot be dropped on the window: winit 0.30 has no drag and drop on Wayland.
- Hyprland pings every window each 1.5 s, which wakes the window up without drawing. Compositors without pings let it
  sleep.
- `print` in the command: `println!` panics when the reader of a pipe, for example `head`, ends first.
- `follow_links`: `fs::canonicalize` fails for a link to a file that does not exist yet, as in a new dotfiles repository.
- `lock_out_our_other_programs`: locks the directory of the config, because the file itself is replaced by every change. A
  file system that has no locks only loses the protection against our own programs. Editors do not know the lock, so
  `write_if` compares the file once more right before the rename.
- `MOST_DIRECTORIES`: somebody may name a home directory as a scene, and each directory costs a watch of inotify.
- `read_in_background`: a program that waits for a full pipe never ends. And `glslc`, which boardmarkedd starts, holds the
  pipes open after boardmarkedd is stopped, so nothing waits for them then.
- `COSTLY_TO_TRY_AGAIN`: a scene that is too slow, or that crashes the driver, would make the desktop slow at every start of
  the window. A fast failure, such as a missing `glslc`, costs nothing and may be over the next time.
- `directory_of_the_user_alone`: the name of the temporary picture can be guessed. In `/tmp` another user could place a
  link under it.
- `DAEMON_ID_BYTES`: the daemon keeps the id of a scene in 64 bytes with the zero at the end.
- `ipc::TIMEOUT`: the daemon answers from its event loop, so within a frame. Longer means that it hangs.
- `man_page_from_markdown`: knows only the Markdown of `docs/config.md`: headings, paragraphs, lists, tables with two
  columns, code, bold words and links. A dot or a quote at the start of a line is a request to the formatter of man pages.
- `debug = "line-tables-only"`: enough for a backtrace, and it links much faster than full debug information.

## Packaging and CI

- `tools/cargo.py`: Ninja gets the sources from the `.d` files of cargo and starts cargo only after a change. A program
  that runs at the moment cannot be written, only replaced.
- `AssertEnvironment` in `boardmarked.service`: with a failed condition `systemctl start` succeeds. With a failed assertion
  it fails, and `boardmarked-gui` then starts the daemon itself.
- `Slice=background.slice` in `boardmarked.service`: when the processor is busy, everything else goes first.
- `NoNewPrivileges` and the lines after it: only settings that need no user namespace, because the service would not start
  where the kernel does not allow one. `MemoryDenyWriteExecute` would break graphics drivers, which write code at run time.
- `gnu2x` in `meson.build` is C23. Meson 1.3 and GCC 13 of Ubuntu 24.04 do not know the name `gnu23`.
- `ubuntu-24.04` in `release.yml`: the glibc of the build decides on which systems the released program starts. `gcc-14` is the
  newest compiler of that image.
- `license` in `PKGBUILD`: HPND is for the layer shell protocol, OFL for the font of the window. The licenses of the crates
  are in `RUST-LICENSES`.
- `libxkbcommon` in `PKGBUILD`: `boardmarked-gui` loads it at run time, so `ldd` and `namcap` do not see it.
- `sha256sums` in `PKGBUILD`: `updpkgsums` writes the sum once the release exists.
- `check` in `PKGBUILD`: names the tests that work without a graphics card. `scenes` skips what needs one.
- `mesa-vulkan-drivers` in `ci.yml`: its software driver is the only one there, and `tests/meson.build` finds it. The suite
  `gpu` does not run there.
- `ASAN_OPTIONS` in `ci.yml`: `check` and `render` leave their memory to the end of the process. The tests of the daemon do
  not pass the options on, so leaks of the daemon are found, and those of them that call `render` are left out there. So are
  the tests of memory: AddressSanitizer changes what they measure.
- `--no-suite lint` in `ci.yml`: the lint asks Git for the files, and the containers have no Git. It has a job of its own.

## Tests

- `anonymous_kb_without_free_heap`: the NVIDIA driver maps files whose pages come and go, so the resident size of a process
  says nothing about a leak. Memory without a file does. `malloc` keeps about 1 MB of free heap and gives it back at moments
  of its own. When that came just before the first reading, the test saw growth of 1 MB without a leak.
- `ENDLESS_LOOPS` do not end by themselves. Without `LOOP_LIMIT` they stop the GPU of the desktop that runs the test.
- `check.h` exists because `NDEBUG` removes `assert`.
- `desktop.c` is a compositor with only `wl_shm`: lavapipe then sends its pictures as shared memory, so a test reads the
  pixels of every frame. It uses the time of the kernel only to give up or to watch for frames that must not come.
- `take_frames_sent_earlier`: frames come on the Wayland socket and questions on that of Hyprland. The loop may see the
  question first, although the frame was sent before it.
- `bus_open`: a bus and a portal in one, written byte by byte, because the containers of CI have no bus. It answers only what
  the daemon asks. `session_bus.c` was tried by hand with `dbus-broker` and `dbus-daemon`.
- `kde_open`: a KWin that tells only what the daemon listens to. `kde.c` was tried by hand with Plasma 6.8 and with KWin 6.7.5.
- `release_callbacks`, `wl_buffer_send_release`: Mesa waits for a free buffer, so the fake compositor returns the old one with
  every new one.
- `SMALLER_THAN_THE_GUARD_PAGE`: larger steps can jump over the page after the stack that nobody may write to. The next
  memory then belongs to somebody else, and there is no signal.
- `keep_faults_out_of_child_processes`: with sanitizers `libfaults.so` needs AddressSanitizer, which does not start under the
  memory limit of `glslc`.
- `put_lock_file_of_this_process`: the daemon finds Hyprland by the process that listens on the Wayland socket, which is the
  test itself. `INSTANCE` has the length of a real name, so that the paths are as close to the limit of a socket as there.
- `spawn_daemon` unblocks all signals: `wl_event_loop_add_signal` blocks `SIGCHLD`, and a child inherits that.
- `noticed`: the kernel queues the events of inotify before the call that causes them returns, so there is nothing to wait for.
- `LP_NUM_THREADS=0`: lavapipe then draws in the thread of its queue. For small pictures on a busy machine that is faster
  than waking up other threads.
- `SOFTWARE` in `scenes.py`: how fast a scene is depends on the load of the machine, so only the real GPU has to say that a
  scene is fast enough. There the tests run one after the other, because other processes would change the times.
- `AWAY_FROM_ANY_SYMMETRY`: some scenes look the same again after half of their loop.
- `without_leaks_at_exit`: `render` and `check` leave their memory to the end of the process.
- `let_nsight_attach` in `trace.sh`: Nsight attaches with an implicit layer, and the daemon turns those off.
- `SHOWS_A_LEAK` in `cover.py`: the NVIDIA driver fills its caches in the first part. A leak grows in every part.
