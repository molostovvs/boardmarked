#include "desktop.h"
#include "plasma-window-management-server-protocol.h"
#include <limits.h>
#include <signal.h>

enum { W = 64, H = 32 };
enum { ID, MILLISECONDS, FRAME, TONE, LIGHT, SHADE, STEP };
enum { NO_PREFERENCE, PREFERS_DARK, PREFERS_LIGHT, FULLY_LIGHT = 1000 };

static const char probe_shader[] =
    "vec4 number(int n) { return vec4(n & 255, n >> 8 & 255, n >> 16 & 255, 255) / 255.0; }\n"
    "void mainImage(out vec4 o, in vec2 f) {\n"
    "    int x = int(f.x);\n"
    "    o = vec4(f / iResolution.xy, 0.5, 1);\n"
    "    if (f.y < iResolution.y - 1.0) return;\n"
    "    if (x == 0) o = number(param_id);\n"
    "    if (x == 1) o = number(int(round(iTime * 1000.0)));\n"
    "    if (x == 2) o = number(iFrame);\n"
    "    if (x == 3) o = number(param_tone);\n"
    "    if (x == 4) o = number(int(round(iLight * 1000.0)));\n"
    "    if (x == 5) o = number(param_shade);\n"
    "    if (x == 6) o = number(int(round(iTimeDelta * 1000.0)));\n"
    "}\n";

static int number_in(const struct frame *f, int cell) {
    uint32_t bgr = f->corner[cell];
    return (bgr >> 16 & 255) | (bgr & 0xff00) | (bgr & 255) << 16;
}

static int shown(const struct screen *s, int cell) { return number_in(latest(s), cell); }

static void write_shader(const char *id, const char *text) { put_file(text, "data/boardmarked/scenes/%s/image.frag", id); }

static void write_probe(const char *id, int number) {
    char toml[512];
    snprintf(toml, sizeof toml, "frag = \"image.frag\"\n[params.id]\ntype = \"int\"\ndefault = %d\n[params.tone]\ntype = \"int\"\ndefault = 0\n"
             "[params.shade]\ntype = \"int\"\ndefault = 100\nlight = 200\nmin = 0\nmax = 300\n", number);
    write_shader(id, probe_shader);
    put_file(toml, "data/boardmarked/scenes/%s/scene.toml", id);
}

static void write_probe_that_takes_long_to_open(const char *id, int number) {
    char text[2048];
    snprintf(text, sizeof text, "%sconst float NOT_IN_THE_CACHE = %f;\n", probe_shader, seconds_now());
    write_probe(id, number);
    write_shader(id, text);
}

static void write_config(const char *text) { put_file(text, "config/boardmarked/config.toml"); }

static void prepare(const char *config) {
    write_probe("one", 1);
    write_probe("two", 2);
    write_probe("three", 3);
    write_config(config);
    hyprland_open();
}

static struct screen *start(const char *config) {
    prepare(config);
    struct screen *s = plug("DP-1", W, H);
    start_daemon();
    WAIT(s->frames > 0);
    return s;
}

static void wait_for_field(const char *output, const char *key, const char *value) {
    while (strcmp(field(output, key), value)) {}
}

static void check_no_new_frames_for(struct screen *s, double seconds) {
    int before = s->frames;
    round_trips_for(seconds);
    CHECK(s->frames == before);
}

static void wait_for_frames(struct screen *s, int n) {
    int before = s->frames;
    WAIT(s->frames >= before + n);
}

static void check_frames_follow_each_other(const struct screen *s, int from, int longest_step_ms) {
    for (int i = from + 1; i < s->frames; i++) {
        int step = number_in(&s->frame[i], MILLISECONDS) - number_in(&s->frame[i - 1], MILLISECONDS);
        CHECK(number_in(&s->frame[i], FRAME) == number_in(&s->frame[i - 1], FRAME) + 1);
        CHECK(step >= 0 && step <= longest_step_ms);
    }
}

static void covering_stops_frames_and_uncovering_starts_them_100_times(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    for (int i = 0; i < 100; i++) {
        set_windows(s, 1);
        round_trip();
        check_no_new_frames_for(s, i ? 0.01 : 0.3);
        int before = s->frames;
        set_windows(s, 0);
        WAIT(s->frames > before);
    }
}

static void covered_wallpaper_frees_its_images(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    CHECK(s->images > 0);
    set_windows(s, 1);
    WAIT(s->images == 0);
    CHECK_STR(field("DP-1", "state"), "covered");
    set_windows(s, 0);
    wait_for_frames(s, 2);
    CHECK_STR(field("DP-1", "state"), "running");
}

static void status_tells_the_spread_of_the_gpu_times(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    while (!strcmp(field("DP-1", "gpu_ms_max"), "null")) {}
    wait_for_frames(s, 200);
    set_windows(s, 1);
    WAIT(s->images == 0);
    double p50 = atof(field("DP-1", "gpu_ms_p50")), p95 = atof(field("DP-1", "gpu_ms_p95")), max = atof(field("DP-1", "gpu_ms_max"));
    CHECK(p50 > 0 && p50 <= p95 && p95 <= max);
    write_config("scene = \"two\"\nfps = 0\n");
    wait_for_field("DP-1", "scene", "two");
    CHECK_STR(field("DP-1", "gpu_ms_max"), "null");
}

static void covered_at_start_draws_one_frame(void) {
    prepare("scene = \"one\"\nfps = 240\n");
    struct screen *s = plug("DP-1", W, H);
    s->windows = 1;
    start_daemon();
    WAIT(s->frames > 0);
    WAIT(s->images == 0);
    check_no_new_frames_for(s, 0.1);
    CHECK(s->frames == 1);
}

static void cover_the_first_screen_once(void) {
    if (desktop.questions > 1) return;
    struct screen *s = wl_container_of(desktop.screens.next, s, link);
    s->windows = 1;
    hyprland_event("openwindow>>5612,1,kitty,vim\n");
}

static void window_that_opens_after_the_first_question_is_seen(void) {
    prepare("scene = \"one\"\nfps = 240\n");
    struct screen *s = plug("DP-1", W, H);
    desktop.after_answer = cover_the_first_screen_once;
    start_daemon();
    WAIT(desktop.questions >= 2);
    WAIT(s->frames > 0);
    WAIT(s->images == 0);
    CHECK_STR(field("DP-1", "state"), "covered");
}

static void each_monitor_is_covered_on_its_own(void) {
    prepare("scene = \"one\"\nfps = 240\n[outputs.HDMI-A-1]\nscene = \"two\"\n");
    struct screen *left = plug("DP-1", W, H), *right = plug("HDMI-A-1", 48, 80);
    start_daemon();
    WAIT(left->frames > 0 && right->frames > 0);
    CHECK(shown(left, ID) == 1 && shown(right, ID) == 2);
    CHECK(latest(left)->w == W && latest(left)->h == H && latest(right)->w == 48 && latest(right)->h == 80);
    for (int i = 0; i < 2; i++) {
        struct screen *covered = i ? right : left, *visible = i ? left : right;
        visible->windows = 0;
        set_windows(covered, 3);
        round_trip();
        int before = covered->frames;
        wait_for_frames(visible, 30);
        CHECK(covered->frames == before);
        CHECK_STR(field(covered->name, "state"), "covered");
        CHECK_STR(field(visible->name, "state"), "running");
    }
}

static void only_an_open_special_workspace_covers(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    s->special_windows = 2;
    round_trip();
    wait_for_frames(s, 20);
    s->special_open = true;
    round_trip();
    round_trip();
    check_no_new_frames_for(s, 0.1);
}

static void fullscreen_mode_draws_behind_normal_windows(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\npause = \"fullscreen\"\n");
    set_windows(s, 2);
    round_trip();
    wait_for_frames(s, 20);
    s->fullscreen = true;
    round_trip();
    round_trip();
    check_no_new_frames_for(s, 0.1);
    write_config("scene = \"one\"\nfps = 240\npause = \"never\"\n");
    wait_for_frames(s, 20);
}

static void stale_hyprland(const char *instance, pid_t pid) {
    char lock[64];
    snprintf(lock, sizeof lock, "%d\nwayland-0\n", pid);
    put_file(lock, "hypr/%s/hyprland.lock", instance);
}

static void finds_the_hyprland_of_its_compositor(void) {
    prepare("scene = \"one\"\nfps = 240\n");
    stale_hyprland("0000000000000000000000000000000000000000_1766600000_1111111111", 1);
    stale_hyprland("ffffffffffffffffffffffffffffffffffffffff_1766800000_2222222222", 1);
    put_file("", "hypr/fffffffffffffffffffffffffffffffffffffffe_1766800000_2222222222/hyprland.log");
    struct screen *s = plug("DP-1", W, H);
    start_daemon_with((const char *const[]){"HYPRLAND_INSTANCE_SIGNATURE=0000000000000000000000000000000000000000_1766600000_1111111111", NULL});
    WAIT(s->frames > 0);
    set_windows(s, 1);
    round_trip();
    check_no_new_frames_for(s, 0.1);
}

static void lost_event_stream_is_opened_again(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    for (int streams = 2; streams < 5; streams++) {
        set_windows(s, streams % 2);
        hyprland_drop_event_streams();
        WAIT(desktop.event_streams == streams);
    }
    set_windows(s, 1);
    round_trip();
    check_no_new_frames_for(s, 0.1);
    set_windows(s, 0);
    wait_for_frames(s, 5);
}

static void unknown_answer_of_hyprland_warns_and_draws(void) {
    prepare("scene = \"one\"\nfps = 240\n");
    desktop.answers_nonsense = true;
    struct screen *s = plug("DP-1", W, H);
    s->windows = 1;
    start_daemon();
    wait_for_frames(s, 20);
    CHECK(daemon_said("warning: no answer from Hyprland, drawing even when covered"));
}

static void draws_without_hyprland(void) {
    write_probe("one", 1);
    write_config("scene = \"one\"\nfps = 240\n");
    struct screen *s = plug("DP-1", W, H);
    start_daemon();
    wait_for_frames(s, 20);
    CHECK_STR(field("DP-1", "state"), "running");
}

enum { PLAIN = ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_CLOSEABLE, MAXIMIZED = PLAIN | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MAXIMIZED,
       MINIMIZED = MAXIMIZED | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_MINIMIZED, PANEL = 2 };

static struct screen *start_in_kde(const char *config, int version_of_desktops) {
    write_probe("one", 1);
    write_config(config);
    kde_open(version_of_desktops);
    struct screen *s = plug("DP-1", W, H);
    s->x = 1000;
    start_daemon();
    WAIT(s->frames > 0);
    return s;
}

static void check_covered(const struct screen *s) {
    wait_for_field(s->name, "state", "covered");
    WAIT(s->images == 0);
}

static void check_running(struct screen *s) {
    wait_for_field(s->name, "state", "running");
    wait_for_frames(s, 2);
    CHECK_STR(field(s->name, "state"), "running");
}

static void windows_of_kde_cover_when_they_hide_nearly_everything(void) {
    struct screen *s = start_in_kde("scene = \"one\"\nfps = 240\n", KDE_WITH_A_DESKTOP_PER_MONITOR);
    struct kde_window *left = kde_open_window(1000, 0, W / 2, H - PANEL, PLAIN);
    check_running(s);
    struct kde_window *right = kde_open_window(1000 + W / 2, 0, W / 2, H - PANEL, PLAIN);
    check_covered(s);
    kde_move(right, 1000 + W / 2, 0, W / 2, H / 2);
    check_running(s);
    kde_set_state(right, MAXIMIZED);
    check_covered(s);
    kde_set_state(right, MINIMIZED);
    check_running(s);
    kde_set_state(right, MAXIMIZED);
    check_covered(s);
    kde_show_only_the_desktop(true);
    check_running(s);
    kde_show_only_the_desktop(false);
    check_covered(s);
    kde_close_window(right);
    check_running(s);
    kde_move(left, 1000, 0, W, H);
    check_covered(s);
}

static void fullscreen_mode_draws_behind_many_windows_of_kde(void) {
    struct screen *s = start_in_kde("scene = \"one\"\nfps = 240\npause = \"fullscreen\"\n", KDE_WITH_A_DESKTOP_PER_MONITOR);
    struct kde_window *window = kde_open_window(1000, 0, W, H, PLAIN);
    check_running(s);
    kde_set_state(window, PLAIN | ORG_KDE_PLASMA_WINDOW_MANAGEMENT_STATE_FULLSCREEN);
    check_covered(s);
}

static void kde_covers_each_monitor_on_its_own(void) {
    struct screen *s = start_in_kde("scene = \"one\"\nfps = 240\n", KDE_WITH_A_DESKTOP_PER_MONITOR), *scaled = plug_scaled("DP-2", W, H, W / 2, H / 2, WL_OUTPUT_TRANSFORM_NORMAL);
    scaled->x = 1000 + W;
    WAIT(scaled->frames > 0);
    struct kde_window *window = kde_open_window(1000 + W, 0, W / 2, H / 2, PLAIN);
    check_covered(scaled);
    check_running(s);
    kde_move(window, 1000, 0, W, H);
    check_covered(s);
    check_running(scaled);
    kde_move(window, 1000, 0, W + W / 2, H);
    check_covered(s);
    check_covered(scaled);
}

static void windows_on_a_hidden_desktop_of_kde_do_not_cover(void) {
    struct screen *s = start_in_kde("scene = \"one\"\nfps = 240\n", KDE_WITH_ONE_DESKTOP_FOR_ALL_MONITORS);
    struct kde_window *window = kde_open_window(1000, 0, W, H, MAXIMIZED);
    kde_enter_desktop(window, "first");
    check_covered(s);
    kde_show_desktop(s, "second");
    check_running(s);
    kde_enter_desktop(window, "second");
    check_covered(s);
    kde_leave_desktop(window, "second");
    check_running(s);
    kde_leave_desktop(window, "first");
    check_covered(s);
}

static void windows_on_a_desktop_of_another_monitor_do_not_cover(void) {
    struct screen *s = start_in_kde("scene = \"one\"\nfps = 240\n", KDE_WITH_A_DESKTOP_PER_MONITOR), *other = plug("DP-2", W, H);
    WAIT(other->frames > 0);
    kde_show_desktop(other, "second");
    struct kde_window *window = kde_open_window(1000, 0, W, H, MAXIMIZED);
    kde_enter_desktop(window, "second");
    check_running(s);
    kde_show_desktop(s, "second");
    check_covered(s);
}

static void windows_in_a_hidden_activity_of_kde_do_not_cover(void) {
    bus_open();
    struct screen *s = start_in_kde("scene = \"one\"\nfps = 240\ntheme = \"dark\"\n", KDE_WITH_A_DESKTOP_PER_MONITOR);
    struct kde_window *window = kde_open_window(1000, 0, W, H, MAXIMIZED);
    check_covered(s);
    kde_enter_activity(window, "work");
    check_running(s);
    activity_manager_starts("work");
    check_covered(s);
    set_activity("home");
    check_running(s);
    kde_enter_activity(window, "home");
    check_covered(s);
}

static void animation_time_stands_still_while_covered(void) {
    enum { STEP_MS = 34, COVERED_MS = 500 };
    struct screen *s = start("scene = \"one\"\nfps = 30\n");
    wait_for_frames(s, 3);
    set_windows(s, 1);
    round_trip();
    int last = s->frames - 1;
    round_trips_for(COVERED_MS / 1000.0);
    set_windows(s, 0);
    wait_for_frames(s, 2);
    check_frames_follow_each_other(s, last, STEP_MS);
}

static void never_faster_than_the_configured_fps(void) {
    enum { FPS = 20, FRAMES = 12, UNCERTAIN_AT_THE_ENDS = 2 };
    struct screen *s = start("scene = \"one\"\nfps = 20\n");
    double began = seconds_now();
    wait_for_frames(s, FRAMES);
    CHECK(seconds_now() - began >= (double)(FRAMES - UNCERTAIN_AT_THE_ENDS) / FPS);
    CHECK_STR(field("DP-1", "fps"), "20");
}

static void fps_is_at_most_the_refresh_rate(void) {
    prepare("scene = \"one\"\nfps = 240\n");
    struct screen *s = plug("DP-1", W, H);
    s->refresh_mhz = 59940;
    start_daemon();
    wait_for_frames(s, 3);
    CHECK_STR(field("DP-1", "fps"), "59.94");
    CHECK(shown(s, MILLISECONDS) - number_in(&s->frame[s->frames - 2], MILLISECONDS) >= 16);
}

static void no_frame_before_the_compositor_asks(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\npause = \"never\"\n");
    s->holds_callbacks = true;
    wait_for_frames(s, 1);
    check_no_new_frames_for(s, 0.3);
    WAIT(s->images == 0);
    CHECK_STR(field("DP-1", "state"), "covered");
    release_callbacks(s);
    wait_for_frames(s, 5);
    CHECK_STR(field("DP-1", "state"), "running");
}

static void compositor_that_asks_once_per_second_hides_the_wallpaper(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\npause = \"never\"\n");
    s->holds_callbacks = true;
    wait_for_frames(s, 1);
    WAIT(s->images == 0);
    int before = s->frames;
    for (int i = 0; i < 3; i++) {
        double hidden_until = seconds_now() + 0.7;
        while (seconds_now() < hidden_until) round_trip();
        answer_callbacks_but_hold_the_next(s);
        WAIT(!wl_list_empty(&s->held_callbacks));
    }
    CHECK(s->frames == before && s->images == 0);
    CHECK_STR(field("DP-1", "state"), "covered");
    release_callbacks(s);
    wait_for_frames(s, 5);
    CHECK_STR(field("DP-1", "state"), "running");
}

static void fps_0_draws_one_frame(void) {
    struct screen *s = start("scene = \"one\"\nfps = 0\n");
    WAIT(s->images == 0);
    check_no_new_frames_for(s, 0.1);
    CHECK(s->frames == 1);
    CHECK_STR(field("DP-1", "state"), "still");
}

static void setting_changes_one_frame_of_a_stopped_wallpaper(void) {
    struct screen *s = start("scene = \"one\"\nfps = 0\n");
    WAIT(s->images == 0);
    write_config("scene = \"one\"\nfps = 0\n[scenes.one.params]\ntone = 7\n");
    WAIT(s->frames > 1);
    CHECK(shown(s, TONE) == 7);
    write_config("scene = \"one\"\nfps = 240\n[scenes.one.params]\ntone = 7\n");
    wait_for_frames(s, 5);
    set_windows(s, 1);
    WAIT(s->images == 0);
    int before = s->frames;
    write_config("scene = \"one\"\nfps = 240\n[scenes.one.params]\ntone = 8\n");
    WAIT(shown(s, TONE) == 8);
    check_no_new_frames_for(s, 0.1);
    CHECK(s->frames == before + 1);
}

static void settings_change_without_a_restart(void) {
    enum { LONGEST_STEP_MS = 51 };
    struct screen *s = start("scene = \"one\"\nfps = 60\n");
    wait_for_frames(s, 3);
    write_config("scene = \"one\"\nfps = 60\n[scenes.one]\nspeed = 3\n[scenes.one.params]\ntone = 1\n");
    WAIT(shown(s, TONE) == 1);
    wait_for_frames(s, 2);
    CHECK(shown(s, MILLISECONDS) - number_in(&s->frame[s->frames - 2], MILLISECONDS) == 50);
    write_config("scene = \"one\"\nfps = 120\n[scenes.one.params]\ntone = 70000\n");
    WAIT(shown(s, TONE) == 70000);
    wait_for_frames(s, 2);
    CHECK(shown(s, MILLISECONDS) - number_in(&s->frame[s->frames - 2], MILLISECONDS) <= 9);
    write_config("scene = \"one\"\nfps = 120\n[scenes.one]\nscale = 0.5\n");
    WAIT(latest(s)->w == W / 2 && latest(s)->h == H / 2);
    CHECK(s->viewport_w == W && s->viewport_h == H);
    check_frames_follow_each_other(s, 0, LONGEST_STEP_MS);
}

static void last_of_many_changes_wins(void) {
    struct screen *s = start("scene = \"one\"\n");
    char text[128];
    for (int i = 1; i <= 50; i++) {
        snprintf(text, sizeof text, "scene = \"%s\"\n[scenes.one.params]\ntone = %d\n", i % 2 ? "two" : "one", i);
        write_config(text);
        wl_event_loop_dispatch(desktop.loop, 1);
    }
    WAIT(shown(s, ID) == 1 && shown(s, TONE) == 50);
}

static void broken_config_keeps_the_picture(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    write_config("scene = \"two\"\n\nsceen = 1\n");
    wait_for_field(NULL, "error", "line 3: unknown key \"sceen\"");
    wait_for_frames(s, 5);
    CHECK(shown(s, ID) == 1);
    check_frames_follow_each_other(s, 0, 5);
    write_config("scene = \"two\"\n");
    WAIT(shown(s, ID) == 2);
    CHECK_STR(field(NULL, "error"), "null");
}

static void wrong_setting_of_a_scene_changes_nothing_else(void) {
    prepare("scene = \"one\"\nfps = 240\n[outputs.DP-2]\nenabled = false\n[scenes.one.params]\ntone = 7\n[scenes.two.params]\ngone = 1\n");
    struct screen *s = plug("DP-1", W, H), *off = plug("DP-2", W, H);
    start_daemon();
    WAIT(s->frames > 0);
    CHECK(shown(s, ID) == 1 && shown(s, TONE) == 7);
    CHECK_STR(field("DP-2", "state"), "disabled");
    CHECK(off->surfaces_created == 0);
    CHECK_STR(field(NULL, "error"), "null");
    CHECK_STR(field("DP-1", "error"), "null");
}

static void broken_shader_keeps_the_picture(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    write_shader("one", "void mainImage(out vec4 o, in vec2 f) {\n    o = vec4(1);\n    o.x = foo;\n}\n");
    wait_for_field("DP-1", "error", "one/image.frag:3: 'foo' : undeclared identifier");
    CHECK_STR(field("DP-1", "scene"), "one");
    wait_for_frames(s, 5);
    CHECK(shown(s, ID) == 1);
    check_frames_follow_each_other(s, 0, 5);
}

static void scene_that_is_too_slow_keeps_the_picture(void) {
    write_probe("slow", 4);
    write_shader("slow", "void mainImage(out vec4 o, in vec2 f) { float x = f.x; for (int i = 0; i < 60000; i++) x += sin(x + f.y); o = vec4(x); }\n");
    prepare("scene = \"one\"\nfps = 240\n");
    struct screen *s = plug("DP-1", 344, 144);
    start_daemon();
    WAIT(s->frames > 0);
    write_config("scene = \"slow\"\nfps = 240\n");
    while (!strstr(field("DP-1", "error"), "slow: too slow: a frame at 344x144 would take about ")) {}
    CHECK_STR(field("DP-1", "scene"), "one");
    wait_for_frames(s, 5);
    CHECK(shown(s, ID) == 1);
    write_config("scene = [\"slow\", \"two\"]\nfps = 240\n");
    WAIT(shown(s, ID) == 2);
}

static void scene_that_is_too_slow_in_the_other_theme_is_not_shown(void) {
    write_probe("slow", 4);
    write_shader("slow", "void mainImage(out vec4 o, in vec2 f) { float x = f.x; if (iLight > 0.5) for (int i = 0; i < 60000; i++) x += sin(x + f.y); o = vec4(x); }\n");
    prepare("scene = [\"slow\", \"two\"]\nevery = \"0\"\nfps = 240\n");
    struct screen *s = plug("DP-1", 344, 144);
    start_daemon();
    WAIT(s->frames > 0);
    CHECK(shown(s, ID) == 2);
    CHECK(strstr(field("DP-1", "error"), "slow: too slow: a frame at 344x144 would take about ") != NULL);
}

static void scene_that_becomes_too_slow_is_taken_away(void) {
    write_probe("later", 4);
    write_shader("later", "void mainImage(out vec4 o, in vec2 f) { float x = f.x; if (iTime > 0.5) for (int i = 0; i < 30000; i++) x += sin(x + f.y); o = vec4(4, 0, 0, 255) / 255.0 + x * 1e-30; }\n");
    prepare("scene = [\"later\", \"two\"]\nfps = 240\n");
    struct screen *s = plug("DP-1", 344, 144);
    start_daemon();
    WAIT(shown(s, ID) == 4);
    WAIT(shown(s, ID) == 2);
    CHECK_STR(field("DP-1", "scene"), "two");
}

static void edited_scene_goes_on_at_the_same_time(void) {
    struct screen *s = start("scene = \"one\"\nfps = 60\n");
    wait_for_frames(s, 10);
    write_probe("one", 100);
    WAIT(shown(s, ID) == 100);
    int step = shown(s, MILLISECONDS) - number_in(&s->frame[s->frames - 2], MILLISECONDS);
    CHECK(step >= 0 && step <= 17);
}

static void missing_scene_keeps_the_picture_until_it_appears(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    write_config("scene = \"gone\"\nfps = 240\n");
    while (!strstr(field("DP-1", "error"), "there is no scene \"gone\"")) {}
    CHECK_STR(field("DP-1", "scene"), "one");
    wait_for_frames(s, 5);
    write_probe("gone", 9);
    WAIT(shown(s, ID) == 9);
    CHECK_STR(field("DP-1", "error"), "null");
}

static void list_goes_on_after_a_missing_scene(void) {
    struct screen *s = start("scene = [\"gone\", \"two\"]\nfps = 240\n");
    CHECK(shown(s, ID) == 2);
    CHECK(strstr(field("DP-1", "error"), "there is no scene \"gone\"") != NULL);
}

static void next_and_previous_answer_with_the_scene_on_the_screen(void) {
    struct screen *s = start("scene = [\"one\", \"two\", \"three\"]\nevery = \"0\"\nfps = 240\n");
    static const struct { const char *request; int id; } steps[] =
        {{"next", 2}, {"next DP-1", 3}, {"next", 1}, {"previous", 3}, {"previous DP-1", 2}};
    for (size_t i = 0; i < sizeof steps / sizeof *steps; i++) {
        CHECK(strstr(request(steps[i].request), "\"error\": null, \"theme\"") != NULL);
        CHECK(shown(s, ID) == steps[i].id);
    }
    CHECK_STR(request("next DP-7"), "{\"error\": \"no such output: DP-7\"}\n");
    CHECK_STR(request("jump"), "{\"error\": \"unknown request: jump\"}\n");
    CHECK(shown(s, ID) == 2);
}

static void next_while_a_scene_opens_goes_to_the_one_after_it(void) {
    write_probe_that_takes_long_to_open("slow", 4);
    struct screen *s = start("scene = [\"one\", \"slow\", \"two\"]\nevery = \"0\"\nfps = 240\n");
    struct conversation *first = say("next"), *second = say("next");
    WAIT(first->ended && second->ended);
    hang_up(first);
    hang_up(second);
    wait_for_frames(s, 2);
    CHECK(shown(s, ID) == 2);
    for (int i = 0; i < s->frames; i++) CHECK(number_in(&s->frame[i], ID) != 4);
}

static void next_changes_only_the_named_monitor(void) {
    prepare("scene = [\"one\", \"two\"]\nevery = \"0\"\nfps = 240\n");
    struct screen *left = plug("DP-1", W, H), *right = plug("DP-2", W, H);
    start_daemon();
    WAIT(left->frames > 0 && right->frames > 0);
    request("next DP-2");
    CHECK(shown(right, ID) == 2);
    wait_for_frames(left, 5);
    CHECK(shown(left, ID) == 1);
}

static void show_answers_with_the_named_scene_on_the_screen(void) {
    struct screen *s = start("scene = [\"one\", \"two\", \"three\"]\nevery = \"0\"\nfps = 240\n");
    CHECK(strstr(request("show three"), "\"scene\": \"three\"") != NULL);
    CHECK(shown(s, ID) == 3);
    CHECK_STR(request("show four"), "{\"error\": \"the config does not name this scene: four\"}\n");
    write_config("scene = [\"three\", \"two\"]\nevery = \"0\"\nfps = 240\n");
    CHECK(strstr(request("show two DP-1"), "\"scene\": \"two\"") != NULL);
    CHECK(shown(s, ID) == 2);
}

static void status_knows_the_config_that_was_saved_before_it(void) {
    start("scene = \"one\"\n");
    for (int i = 0; i < 20; i++) {
        write_config("sceen = 1\n");
        CHECK(strstr(request("status"), "unknown key") != NULL);
        write_config("scene = \"one\"\n");
        CHECK(strstr(request("status"), "unknown key") == NULL);
    }
}

static void show_finds_a_scene_that_appeared_after_the_start(void) {
    struct screen *s = start("scene = \"all\"\nevery = \"0\"\nfps = 240\n");
    write_probe("appeared", 77);
    CHECK(strstr(request("show appeared"), "\"scene\": \"appeared\"") != NULL);
    CHECK(shown(s, ID) == 77);
}

static void reload_goes_on_with_a_scene_that_did_not_change(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    wait_for_frames(s, 20);
    int frame = shown(s, FRAME);
    write_config("scene = \"one\"\nfps = 240\n[scenes.one.params]\ntone = 9\n");
    request("reload");
    WAIT(shown(s, TONE) == 9);
    wait_for_frames(s, 5);
    CHECK(shown(s, FRAME) > frame);
}

static void reload_opens_a_scene_that_did_change(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    write_probe("one", 11);
    CHECK(strstr(request("reload"), "\"scene\": \"one\"") != NULL);
    CHECK(shown(s, ID) == 11);
}

static void watching_program_hears_every_change(void) {
    struct screen *s = start("scene = \"one\"\nfps = 60\n");
    struct conversation *watcher = say("watch");
    WAIT(strstr(watcher->text, "\"state\": \"running\""));
    set_windows(s, 1);
    WAIT(strstr(watcher->text, "\"state\": \"covered\""));
    write_config("sceen = 1\n");
    WAIT(strstr(watcher->text, "unknown key"));
    CHECK(!watcher->ended);
    hang_up(watcher);
}

static void settings_window_alone_covers_only_without_a_watching_program(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    s->title_of_last_window = "boardmarked";
    set_windows(s, 1);
    WAIT(s->images == 0);
    struct conversation *watcher = say("watch");
    wait_for_frames(s, 20);
    set_windows(s, 2);
    WAIT(s->images == 0);
    set_windows(s, 1);
    wait_for_frames(s, 20);
    hang_up(watcher);
    WAIT(s->images == 0);
    CHECK_STR(field("DP-1", "state"), "covered");
}

static void playlist_counts_only_visible_time(void) {
    enum { EVERY_SECONDS = 1 };
    struct screen *s = start("scene = [\"one\", \"two\"]\nevery = \"1s\"\nfps = 60\n");
    set_windows(s, 1);
    round_trip();
    int covered_id = shown(s, ID), covered_frames = s->frames;
    round_trips_for(EVERY_SECONDS * 1.5);
    CHECK(s->frames == covered_frames);
    CHECK_STR(field("DP-1", "scene"), covered_id == 1 ? "one" : "two");
    set_windows(s, 0);
    WAIT(s->frames > covered_frames && shown(s, ID) == 3 - covered_id);
    CHECK(shown(s, MILLISECONDS) == 0);
}

static void shuffle_shows_every_scene_once_in_a_round(void) {
    struct screen *s = start("scene = [\"one\", \"two\", \"three\"]\nevery = \"0\"\nshuffle = true\nfps = 0\n");
    int seen = 1 << shown(s, ID);
    for (int i = 0; i < 2; i++) {
        request("next");
        seen |= 1 << shown(s, ID);
    }
    CHECK(seen == (1 << 1 | 1 << 2 | 1 << 3));
}

static void new_monitor_gets_a_wallpaper_and_a_removed_one_leaves(void) {
    struct screen *first = start("scene = \"one\"\nfps = 240\n"), *second = plug("DP-2", 80, 40);
    WAIT(second->frames > 3);
    CHECK_STR(field("DP-2", "width"), "80");
    unplug(second);
    WAIT(!second->surface);
    wait_for_field("DP-2", "width", "no such output");
    wait_for_frames(first, 5);
    unplug(first);
    WAIT(!first->surface);
    struct screen *third = plug("DP-1", 40, 80);
    WAIT(third->frames > 3);
    CHECK(latest(third)->w == 40 && latest(third)->h == 80);
}

static void monitors_that_come_and_go_quickly_do_no_harm(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    for (int i = 0; i < 20; i++) {
        struct screen *guest = plug("DP-2", W, H);
        for (int k = 0; k < i; k++) round_trip();
        unplug(guest);
    }
    wait_for_field("DP-2", "width", "no such output");
    wait_for_frames(s, 5);
}

static void monitor_that_leaves_while_its_scene_opens_does_no_harm(void) {
    write_probe_that_takes_long_to_open("slow", 4);
    write_probe_that_takes_long_to_open("slower", 5);
    struct screen *s = start("scene = \"one\"\nfps = 240\n[outputs.DP-2]\nscene = \"slow\"\n[outputs.DP-3]\nscene = \"slower\"\n");
    struct screen *leaves = plug("DP-2", W, H);
    WAIT(leaves->surface);
    unplug(leaves);
    WAIT(!leaves->surface);
    CHECK(leaves->frames == 0);
    struct screen *opens_later = plug("DP-3", W, H);
    WAIT(opens_later->frames > 0);
    CHECK(shown(opens_later, ID) == 5);
    wait_for_frames(s, 5);
}

static void new_size_of_a_monitor_gives_a_picture_of_that_size(void) {
    struct screen *s = start("scene = \"one\"\nfps = 60\n");
    resize(s, 96, 54);
    WAIT(latest(s)->w == 96 && latest(s)->h == 54);
    CHECK_STR(field("DP-1", "width"), "96");
    set_windows(s, 1);
    round_trip();
    resize(s, 50, 30);
    WAIT(latest(s)->w == 50 && latest(s)->h == 30);
    check_frames_follow_each_other(s, 0, 17);
}

static void scaled_and_rotated_monitors_get_real_pixels(void) {
    prepare("scene = \"one\"\nfps = 240\n");
    struct screen *scaled = plug_scaled("DP-1", 96, 54, 64, 36, WL_OUTPUT_TRANSFORM_NORMAL);
    struct screen *rotated = plug_scaled("DP-2", 96, 54, 36, 64, WL_OUTPUT_TRANSFORM_90);
    start_daemon();
    WAIT(scaled->frames > 0 && rotated->frames > 0);
    CHECK(latest(scaled)->w == 96 && latest(scaled)->h == 54 && scaled->viewport_w == 64 && scaled->viewport_h == 36);
    CHECK(latest(rotated)->w == 54 && latest(rotated)->h == 96 && rotated->viewport_w == 36 && rotated->viewport_h == 64);
    CHECK_STR(field("DP-2", "width"), "54");
}

static void disabled_monitor_is_left_alone(void) {
    prepare("scene = \"one\"\nfps = 240\n[outputs.DP-2]\nenabled = false\n");
    struct screen *on = plug("DP-1", W, H), *off = plug("DP-2", W, H);
    start_daemon();
    wait_for_frames(on, 5);
    CHECK_STR(field("DP-2", "state"), "disabled");
    CHECK(off->surfaces_created == 0);
    write_config("scene = \"one\"\nfps = 240\n");
    wait_for_frames(off, 5);
    write_config("scene = \"one\"\nfps = 240\n[outputs.DP-2]\nenabled = false\n");
    WAIT(!off->surface && off->images == 0);
    wait_for_frames(on, 5);
}

static void pause_and_resume_by_request(void) {
    struct screen *s = start("scene = \"one\"\nfps = 60\n");
    wait_for_frames(s, 2);
    CHECK(strstr(request("pause"), "\"state\": \"paused\"") != NULL);
    round_trip();
    int last = s->frames - 1;
    check_no_new_frames_for(s, 0.1);
    CHECK(strstr(request("resume"), "\"state\": \"running\"") != NULL);
    wait_for_frames(s, 2);
    check_frames_follow_each_other(s, last, 17);
}

static void second_daemon_is_refused(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    CHECK(run_daemon((const char *const[]){NULL}) == 1);
    CHECK(daemon_said("boardmarkedd is already running"));
    wait_for_frames(s, 5);
    CHECK_STR(field("DP-1", "scene"), "one");
}

static void starts_beside_the_files_of_a_killed_daemon(void) {
    start("scene = \"one\"\nfps = 0\n");
    kill(desktop.daemon, SIGKILL);
    CHECK(end_of_daemon() == -SIGKILL);
    CHECK(has_file("boardmarked.sock"));
    start_daemon();
    struct screen *s = wl_container_of(desktop.screens.next, s, link);
    wait_for_frames(s, 1);
    CHECK_STR(field("DP-1", "scene"), "one");
    CHECK_STR(field("DP-1", "error"), "null");
}

static void scene_of_a_crash_is_not_opened_again_before_a_reload(void) {
    struct screen *s = start("scene = \"one\"\nfps = 0\n");
    kill(desktop.daemon, SIGSEGV);
    CHECK(end_of_daemon() == -SIGSEGV);
    for (int i = 0; i < 2; i++) {
        start_daemon();
        wait_for_frames(s, 1);
        CHECK_STR(field("DP-1", "scene"), "terrain");
        CHECK(strstr(field("DP-1", "error"), "one: the daemon or the graphics driver crashed with this scene") != NULL);
        kill(desktop.daemon, SIGTERM);
        CHECK(end_of_daemon() == 0);
    }
    start_daemon();
    wait_for_frames(s, 1);
    CHECK(strstr(request("reload"), "\"scene\": \"one\"") != NULL);
    CHECK(shown(s, ID) == 1);
    CHECK_STR(field("DP-1", "error"), "null");
}

static void lost_compositor_ends_with_an_error(void) {
    start("scene = \"one\"\nfps = 60\n");
    wl_display_destroy_clients(desktop.display);
    CHECK(end_of_daemon() == 1);
    CHECK(daemon_said("the connection to the compositor is lost"));
}

static void sigterm_and_quit_end_without_an_error(void) {
    struct screen *s = start("scene = \"one\"\nfps = 60\n");
    kill(desktop.daemon, SIGTERM);
    CHECK(end_of_daemon() == 0);
    CHECK(!has_file("boardmarked.sock"));
    start_daemon();
    wait_for_frames(s, 1);
    CHECK(strstr(request("quit"), "\"scene\": \"one\"") != NULL);
    CHECK(end_of_daemon() == 0);
    CHECK(!has_file("boardmarked.sock"));
}

static void check_picture_is_the_rendered_one(const struct screen *s, const char *scene) {
    char size[32], prefix[96], path[104];
    int w = latest(s)->w, h = latest(s)->h, rendered_w = 0, rendered_h = 0, worst = 0;
    snprintf(size, sizeof size, "%dx%d", w, h);
    snprintf(prefix, sizeof prefix, "%s/render", desktop.dir);
    CHECK(run_daemon((const char *const[]){"render", scene, prefix, "--size", size, "0", NULL}) == 0);
    snprintf(path, sizeof path, "%s-0.ppm", prefix);
    FILE *f = fopen(path, "rb");
    CHECK(f && fscanf(f, "P6 %d %d 255", &rendered_w, &rendered_h) == 2 && fgetc(f) == '\n' && rendered_w == w && rendered_h == h);
    for (int i = 0; f && i < w * h; i++)
        for (int shift = 16; shift >= 0; shift -= 8) {
            int difference = abs((int)(s->picture[i] >> shift & 255) - fgetc(f));
            if (difference > worst) worst = difference;
        }
    CHECK(f && fgetc(f) == EOF && !fclose(f));
    CHECK(worst <= 1);
}

static void window_shows_what_render_writes(void) {
    struct screen *s = start("scene = \"one\"\nfps = 0\n");
    check_picture_is_the_rendered_one(s, "one");
    CHECK((s->picture[W * H - 1] & 0xffffff) == 0xfd0480);
}

static void without_a_config_the_window_shows_terrain_as_render_does(void) {
    struct screen *s = plug("DP-1", 172, 72);
    s->holds_callbacks = true;
    start_daemon();
    WAIT(s->frames > 0);
    check_picture_is_the_rendered_one(s, "terrain");
    CHECK_STR(field("DP-1", "scene"), "terrain");
}

static void buffer_of_a_scene_outlives_the_covered_time(void) {
    put_file("fps = 60\n[[pass]]\ntarget = \"a\"\nformat = \"rgba32f\"\nfrag = \"count.frag\"\nchannels = [\"a\"]\n"
             "[[pass]]\nfrag = \"image.frag\"\nchannels = [{ source = \"a\", filter = \"nearest\" }]\n", "data/boardmarked/scenes/counter/scene.toml");
    put_file("void mainImage(out vec4 o, in vec2 f) { o = texelFetch(iChannel0, ivec2(f), 0) + vec4(1, 0, 0, 0); }\n",
             "data/boardmarked/scenes/counter/count.frag");
    write_shader("counter", "void mainImage(out vec4 o, in vec2 f) { int n = int(texelFetch(iChannel0, ivec2(f), 0).x); o = vec4(n & 255, n >> 8, 0, 255) / 255.0; }\n");
    struct screen *s = start("scene = \"counter\"\n");
    wait_for_frames(s, 5);
    set_windows(s, 1);
    WAIT(s->images == 0);
    set_windows(s, 0);
    wait_for_frames(s, 5);
    for (int i = 0; i < s->frames; i++) CHECK(number_in(&s->frame[i], 0) == i + 1);
}

static int pools_of_other_threads(pid_t process) {
    static const unsigned long RESERVED_FOR_A_POOL = 64ul << 20;
    char path[64], line[PATH_MAX + 128], access[5];
    unsigned long start, end, used_from = 0, used_to = 0;
    int pools = 0;
    snprintf(path, sizeof path, "/proc/%d/maps", process);
    FILE *f = fopen(path, "r");
    CHECK(f != NULL);
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, "%lx-%lx %4s", &start, &end, access) != 3) continue;
        bool is_rest_of_a_pool = !strcmp(access, "---p") && start == used_to && used_from % RESERVED_FOR_A_POOL == 0 && end >= used_from + RESERVED_FOR_A_POOL;
        pools += is_rest_of_a_pool;
        used_from = used_to = 0;
        if (!strcmp(access, "rw-p")) { used_from = start; used_to = end; }
    }
    fclose(f);
    return pools;
}

static void changes_of_the_scene_leave_no_pools_of_memory_behind(void) {
    start("scene = [\"one\", \"two\", \"three\"]\nevery = \"0\"\nfps = 240\n");
    for (int i = 0; i < 6; i++) request("next");
    CHECK(pools_of_other_threads(desktop.daemon) == 0);
}

static struct screen *start_with_portal(const char *config, int scheme) {
    desktop.color_scheme = scheme;
    bus_open();
    return start(config);
}

static void check_theme(const struct screen *s, bool light) {
    CHECK(shown(s, LIGHT) == (light ? FULLY_LIGHT : 0));
    CHECK(shown(s, SHADE) == (light ? 200 : 100));
    CHECK_STR(field(NULL, "theme"), light ? "light" : "dark");
}

static void first_frame_has_the_theme_of_the_desktop(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 240\n", PREFERS_LIGHT);
    CHECK(number_in(&s->frame[0], LIGHT) == FULLY_LIGHT);
    wait_for_frames(s, 5);
    check_theme(s, true);
    CHECK(desktop.bus_connections == 1 && desktop.questions_to_portal == 1);
}

static void check_soft_way(const struct screen *s, int from, bool to_light) {
    int between = 0;
    for (int i = from; i < s->frames; i++) {
        int before = number_in(&s->frame[i - 1], LIGHT), now = number_in(&s->frame[i], LIGHT);
        CHECK(to_light ? now >= before : now <= before);
        bool rounded_to_the_half = now == FULLY_LIGHT / 2;
        CHECK(rounded_to_the_half || number_in(&s->frame[i], SHADE) == (now > FULLY_LIGHT / 2 ? 200 : 100));
        between += now != 0 && now != FULLY_LIGHT;
    }
    CHECK(between > 3);
}

static void visible_wallpaper_changes_the_theme_softly(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 60\n[scenes.one]\nspeed = 0\n", PREFERS_DARK);
    wait_for_frames(s, 5);
    check_theme(s, false);
    for (int light = 1; light >= 0; light--) {
        int before = s->frames, there = light ? FULLY_LIGHT : 0;
        double began = seconds_now();
        set_color_scheme(light ? PREFERS_LIGHT : NO_PREFERENCE);
        WAIT(shown(s, LIGHT) == there);
        CHECK(latest(s)->arrived_seconds - began >= 0.95);
        check_soft_way(s, before, light);
        check_theme(s, light);
    }
    check_frames_follow_each_other(s, 0, 0);
}

static void covered_wallpaper_changes_the_theme_in_one_frame(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 240\n", PREFERS_DARK);
    wait_for_frames(s, 5);
    set_windows(s, 1);
    WAIT(s->images == 0);
    for (int light = 1; light >= 0; light--) {
        int before = s->frames;
        set_color_scheme(light ? PREFERS_LIGHT : PREFERS_DARK);
        WAIT(s->frames > before);
        WAIT(s->images == 0);
        check_no_new_frames_for(s, 0.1);
        CHECK(s->frames == before + 1);
        check_theme(s, light);
    }
}

static void wallpaper_that_is_covered_on_the_way_gets_the_whole_theme(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 240\n", PREFERS_DARK);
    set_color_scheme(PREFERS_LIGHT);
    WAIT(shown(s, LIGHT) > 0);
    CHECK(shown(s, LIGHT) < FULLY_LIGHT);
    set_windows(s, 1);
    WAIT(s->images == 0);
    check_theme(s, true);
}

static void still_wallpaper_changes_the_theme_in_one_frame(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 0\n", PREFERS_DARK);
    set_color_scheme(PREFERS_LIGHT);
    WAIT(s->frames == 2);
    check_theme(s, true);
    write_config("scene = \"one\"\nfps = 240\n");
    wait_for_frames(s, 2);
    request("pause");
    int before = s->frames;
    set_color_scheme(PREFERS_DARK);
    WAIT(s->frames > before);
    check_no_new_frames_for(s, 0.1);
    CHECK(s->frames == before + 1);
    check_theme(s, false);
}

static void slow_wallpaper_shows_the_new_theme_soon(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 0.00001\n", PREFERS_DARK);
    double began = seconds_now();
    set_color_scheme(PREFERS_LIGHT);
    WAIT(shown(s, LIGHT) == FULLY_LIGHT);
    CHECK(seconds_now() - began < 50);
    CHECK(shown(s, MILLISECONDS) == 0);
}

static void theme_of_the_config_needs_no_bus(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 240\ntheme = \"light\"\n", PREFERS_DARK);
    wait_for_frames(s, 5);
    check_theme(s, true);
    CHECK(desktop.bus_connections == 0);
    write_config("scene = \"one\"\nfps = 240\ntheme = \"dark\"\n");
    WAIT(shown(s, LIGHT) == 0);
    check_theme(s, false);
    CHECK(desktop.bus_connections == 0);
    desktop.color_scheme = PREFERS_LIGHT;
    write_config("scene = \"one\"\nfps = 240\n");
    WAIT(shown(s, LIGHT) == FULLY_LIGHT);
    CHECK(bus_is_connected());
    write_config("scene = \"one\"\nfps = 240\ntheme = \"light\"\n");
    WAIT(!bus_is_connected());
    check_theme(s, true);
}

static void portal_that_never_answers_delays_nothing(void) {
    desktop.portal_is_silent = true;
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 240\n", PREFERS_LIGHT);
    wait_for_frames(s, 5);
    CHECK(desktop.questions_to_portal == 1);
    check_theme(s, false);
    set_color_scheme(PREFERS_LIGHT);
    WAIT(shown(s, LIGHT) == FULLY_LIGHT);
}

static void old_portal_is_asked_in_the_old_way(void) {
    desktop.portal_is_old = true;
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 240\n", PREFERS_LIGHT);
    WAIT(shown(s, LIGHT) == FULLY_LIGHT);
    CHECK(desktop.questions_to_portal == 2);
}

static void portal_that_starts_again_is_asked_again(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 240\n", PREFERS_DARK);
    desktop.color_scheme = PREFERS_LIGHT;
    portal_restart();
    WAIT(shown(s, LIGHT) == FULLY_LIGHT);
    CHECK(desktop.questions_to_portal == 2);
}

static void bus_that_goes_away_changes_nothing(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 240\n", PREFERS_LIGHT);
    bus_close();
    round_trips_for(0.1);
    wait_for_frames(s, 5);
    check_theme(s, true);
    bus_open();
    desktop.color_scheme = PREFERS_DARK;
    write_config("scene = \"one\"\nfps = 120\n");
    WAIT(shown(s, LIGHT) == 0);
}

static void each_theme_has_its_own_settings(void) {
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 0\n[scenes.one.params]\nshade = 7\ntone = 3\n[scenes.one.light_params]\nshade = 8\n", PREFERS_DARK);
    CHECK(shown(s, SHADE) == 7 && shown(s, TONE) == 3);
    set_color_scheme(PREFERS_LIGHT);
    WAIT(s->frames == 2);
    CHECK(shown(s, SHADE) == 8 && shown(s, TONE) == 3);
    write_config("scene = \"one\"\nfps = 0\n[scenes.one.params]\nshade = 7\ntone = 4\n[scenes.one.light_params]\nshade = 301\n");
    WAIT(s->frames == 3);
    CHECK(shown(s, SHADE) == 200 && shown(s, TONE) == 4);
    CHECK_STR(field("DP-1", "error"), "config.toml: line 7: shade must be a whole number from 0 to 300");
}

static void every_frame_has_the_step_of_a_moving_wallpaper(void) {
    enum { STEP_MS = 160 };
    struct screen *s = start_with_portal("scene = \"one\"\nfps = 100\n[scenes.one]\nspeed = 16\n", PREFERS_DARK);
    wait_for_frames(s, 3);
    set_windows(s, 1);
    WAIT(s->images == 0);
    set_color_scheme(PREFERS_LIGHT);
    WAIT(shown(s, LIGHT) == FULLY_LIGHT);
    for (int i = 0; i < s->frames; i++) CHECK(number_in(&s->frame[i], STEP) == STEP_MS);
    CHECK(shown(s, MILLISECONDS) == number_in(&s->frame[s->frames - 2], MILLISECONDS));
    write_config("scene = \"one\"\nfps = 100\n[scenes.one]\nspeed = 0\n[scenes.one.params]\ntone = 1\n");
    WAIT(shown(s, TONE) == 1);
    CHECK(shown(s, STEP) == 0);
}

static void highest_speed_works_with_a_buffer_across_the_end_of_the_loop(void) {
    enum { STEP_MS = 533, LOOP_MS = 2000, STEPS = 12 };
    put_file("loop = 2\nfps = 30\n[[pass]]\ntarget = \"a\"\nformat = \"rgba32f\"\nfrag = \"sum.frag\"\nchannels = [\"a\"]\n"
             "[[pass]]\nfrag = \"image.frag\"\nchannels = [{ source = \"a\", filter = \"nearest\" }]\n", "data/boardmarked/scenes/fast/scene.toml");
    put_file("void mainImage(out vec4 o, in vec2 f) { o = texelFetch(iChannel0, ivec2(f), 0) + vec4(iTimeDelta, 0, 0, 0); }\n",
             "data/boardmarked/scenes/fast/sum.frag");
    write_shader("fast", "vec4 number(float s) { int n = int(round(s * 1000.0)); return vec4(n & 255, n >> 8 & 255, n >> 16 & 255, 255) / 255.0; }\n"
                         "void mainImage(out vec4 o, in vec2 f) { int x = int(f.x); o = number(x == 0 ? texelFetch(iChannel0, ivec2(f), 0).x : x == 1 ? iTime : iTimeDelta); }\n");
    struct screen *s = start("scene = \"fast\"\n[scenes.fast]\nspeed = 16\n");
    wait_for_frames(s, STEPS);
    CHECK(number_in(&s->frame[0], 0) == 0 && number_in(&s->frame[0], 2) == 0);
    for (int i = 1; i <= STEPS; i++) {
        int time = i * 1600 / 3;
        CHECK(number_in(&s->frame[i], 2) == STEP_MS);
        CHECK(abs(number_in(&s->frame[i], 0) - time) <= 1);
        CHECK(abs(number_in(&s->frame[i], MILLISECONDS) - time % LOOP_MS) <= 1);
    }
}

static const struct test { const char *name; void (*run)(void); } tests[] = {
#define CASE(name) {#name, name},
CASES
};

int main(int argc, char **argv) {
    for (size_t i = 0; i < sizeof tests / sizeof *tests; i++)
        if (argc == 2 && !strcmp(argv[1], tests[i].name)) {
            desktop_open();
            tests[i].run();
            desktop_close();
            return failures != 0;
        }
    fprintf(stderr, "usage: test-daemon CASE, one of:\n");
    for (size_t i = 0; i < sizeof tests / sizeof *tests; i++) fprintf(stderr, "    %s\n", tests[i].name);
    return 2;
}
