#include "desktop.h"
#include <math.h>
#include <signal.h>
#include <unistd.h>

enum { W = 64, H = 32 };
enum { ID, MILLISECONDS, TONE };

static const char probe_shader[] =
    "vec4 number(int n) { return vec4(n & 255, n >> 8 & 255, n >> 16 & 255, 255) / 255.0; }\n"
    "void mainImage(out vec4 o, in vec2 f) {\n"
    "    int x = int(f.x);\n"
    "    o = x == 0 ? number(param_id) : x == 1 ? number(int(round(iTime * 1000.0))) : number(param_tone);\n"
    "}\n";

static int shown(const struct screen *s, int cell) {
    uint32_t bgr = latest(s)->corner[cell];
    return (bgr >> 16 & 255) | (bgr & 0xff00) | (bgr & 255) << 16;
}

static void write_description(const char *id, int number, const char *shader, const char *tone) {
    char toml[256];
    snprintf(toml, sizeof toml, "frag = \"%s\"\n[params.id]\ntype = \"int\"\ndefault = %d\n[params.%s]\ntype = \"int\"\ndefault = 0\n", shader, number, tone);
    put_file(toml, "data/boardmarked/scenes/%s/scene.toml", id);
}

static void write_shader(const char *id, const char *text) { put_file(text, "data/boardmarked/scenes/%s/image.frag", id); }

static void write_probe(const char *id, int number) {
    write_shader(id, probe_shader);
    write_description(id, number, "image.frag", "tone");
}

static void write_scene_with_a_buffer(const char *id) {
    put_file("[[pass]]\ntarget = \"a\"\nfrag = \"image.frag\"\n[[pass]]\nfrag = \"image.frag\"\nchannels = [\"a\"]\n",
             "data/boardmarked/scenes/%s/scene.toml", id);
    write_shader(id, "void mainImage(out vec4 o, in vec2 f) { o = texelFetch(iChannel0, ivec2(f), 0); }\n");
}

static void write_config(const char *text) { put_file(text, "config/boardmarked/config.toml"); }
static void begin_fault(const char *name) { put_file("", "fault-%s", name); }

static void remove_path(const char *name) {
    char command[256];
    snprintf(command, sizeof command, "rm -r '%s/%s'", desktop.dir, name);
    CHECK(!system(command));
}

static void end_fault(const char *name) {
    char file[128];
    snprintf(file, sizeof file, "fault-%s", name);
    remove_path(file);
}

static void start_with_faults(void) {
    start_daemon_with((const char *const[]){"LD_PRELOAD=" FAULTS, NULL});
}

static void prepare(const char *config) {
    write_probe("one", 1);
    write_probe("two", 2);
    write_config(config);
    hyprland_open();
}

static struct screen *start(const char *config) {
    prepare(config);
    struct screen *s = plug("DP-1", W, H);
    start_with_faults();
    WAIT(s->frames > 0);
    return s;
}

static void wait_for_frames(struct screen *s, int n) {
    int before = s->frames;
    WAIT(s->frames >= before + n);
}

static void wait_for_error(const char *output, const char *part) { while (!strstr(field(output, "error"), part)) {} }
static void wait_for_no_error(const char *output) { while (strcmp(field(output, "error"), "null")) {} }

static double seconds_for(const char *line) {
    double began = seconds_now();
    request(line);
    return seconds_now() - began;
}

static struct screen *start_and_switch_the_monitor_off(const char *config) {
    struct screen *s = start(config);
    s->holds_callbacks = true;
    wait_for_frames(s, 1);
    WAIT(s->images == 0);
    return s;
}

static void files_of_a_removed_monitor_are_forgotten(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n[outputs.DP-2]\nscene = \"two\"\n"), *guest = plug("DP-2", W, H);
    WAIT(guest->frames > 0);
    unplug(guest);
    WAIT(!guest->surface);
    write_probe("two", 20);
    wait_for_frames(s, 60);
    write_probe("one", 10);
    WAIT(shown(s, ID) == 10);
}

static void repaired_scene_replaces_the_fallback(void) {
    prepare("scene = \"mine\"\nfps = 240\n");
    write_probe("mine", 5);
    write_shader("mine", "broken\n");
    struct screen *s = plug("DP-1", W, H);
    start_with_faults();
    WAIT(s->frames > 0);
    CHECK_STR(field("DP-1", "scene"), "terrain");
    write_shader("mine", probe_shader);
    WAIT(shown(s, ID) == 5);
    wait_for_no_error("DP-1");
}

static void scene_with_a_wrong_setting_shows_the_default(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n[scenes.one.params]\ntone = 7\n");
    write_shader("one", "void mainImage(out vec4 o, in vec2 f) { o = vec4(param_id, 0, param_shade, 255) / 255.0; }\n");
    write_description("one", 3, "image.frag", "shade");
    WAIT(shown(s, ID) == 3);
    wait_for_error("DP-1", "config.toml: line 4: scene \"one\" has no parameter \"tone\"");
    CHECK_STR(field(NULL, "error"), "null");
    write_config("scene = \"one\"\nfps = 240\n[scenes.one.params]\nshade = 7\n");
    WAIT(shown(s, ID) == (3 | 7 << 16));
    CHECK_STR(field("DP-1", "error"), "null");
}

static void shader_in_a_new_subdirectory_is_watched(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    write_description("one", 3, "parts/deep/image.frag", "tone");
    wait_for_error("DP-1", "parts/deep/image.frag");
    put_file(probe_shader, "data/boardmarked/scenes/one/parts/deep/image.frag");
    WAIT(shown(s, ID) == 3);
    put_file("void mainImage(out vec4 o, in vec2 f) { o = vec4(9, 0, 0, 255) / 255.0; }\n", "data/boardmarked/scenes/one/parts/deep/image.frag");
    WAIT(shown(s, ID) == 9);
}

static void scene_directory_that_comes_back_is_opened(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    remove_path("data/boardmarked/scenes/one");
    wait_for_error("DP-1", "there is no scene \"one\"");
    CHECK_STR(field("DP-1", "scene"), "one");
    write_probe("one", 8);
    WAIT(shown(s, ID) == 8);
    wait_for_no_error("DP-1");
}

static void stays_covered_while_hyprland_does_not_answer(void) {
    enum { LONGER_THAN_A_QUESTION_MAY_TAKE_US = 1200000 };
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    set_windows(s, 1);
    WAIT(s->images == 0);
    int frames = s->frames;
    hyprland_event("openwindow>>5612,1,kitty,vim\n");
    usleep(LONGER_THAN_A_QUESTION_MAY_TAKE_US);
    int questions = desktop.questions;
    s->windows = 0;
    WAIT(desktop.questions >= questions + 2);
    CHECK(s->frames == frames);
    wait_for_frames(s, 5);
}

static void another_scene_does_not_wait_for_one_that_compiles_forever(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    begin_fault("compiler-never-ends");
    write_config("scene = \"terrain\"\nfps = 240\n");
    WAIT(!has_file("fault-compiler-never-ends"));
    write_config("scene = \"two\"\nfps = 240\n");
    WAIT(shown(s, ID) == 2);
    CHECK_STR(field("DP-1", "error"), "null");
}

static void corrected_shader_does_not_wait_for_one_that_compiles_forever(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    begin_fault("compiler-never-ends");
    write_probe("one", 6);
    WAIT(!has_file("fault-compiler-never-ends"));
    write_probe("one", 7);
    WAIT(shown(s, ID) == 7);
}

static void only_a_few_scenes_that_compile_forever_run_at_once(void) {
    enum { MOST_ABANDONED = 3 };
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    for (int i = 0; i <= MOST_ABANDONED; i++) {
        begin_fault("compiler-never-ends");
        write_config("scene = \"two\"\nfps = 240\n");
        if (i < MOST_ABANDONED) WAIT(!has_file("fault-compiler-never-ends"));
        else request("status");
        write_config("scene = \"one\"\nfps = 240\n");
        CHECK_STR(field("DP-1", "scene"), "one");
        CHECK_STR(field("DP-1", "error"), "null");
    }
    CHECK(has_file("fault-compiler-never-ends"));
    CHECK(seconds_for("reload") < 2);
    wait_for_frames(s, 5);
}

static void check_missing_memory(const char *fault) {
    write_scene_with_a_buffer("buffered");
    struct screen *s = start("scene = \"buffered\"\nfps = 240\n");
    set_windows(s, 1);
    WAIT(s->images == 0);
    begin_fault(fault);
    int frames = s->frames;
    set_windows(s, 0);
    wait_for_error("DP-1", "memory");
    CHECK_STR(field("DP-1", "scene"), "buffered");
    CHECK(s->frames == frames && s->images == 0);
    set_windows(s, 1);
    end_fault(fault);
    set_windows(s, 0);
    wait_for_frames(s, 5);
    CHECK_STR(field("DP-1", "error"), "null");
    set_windows(s, 1);
    WAIT(s->images == 0);
    begin_fault(fault);
    set_windows(s, 0);
    wait_for_error("DP-1", "memory");
    end_fault(fault);
    wait_for_frames(s, 5);
}

static void missing_memory_for_the_swapchain_keeps_the_picture(void) { check_missing_memory("no-memory-for-swapchain"); }
static void missing_memory_for_the_buffers_keeps_the_picture(void) { check_missing_memory("no-memory-for-buffers"); }

static void check_that_the_scene_is_blamed(struct screen *s, int end) {
    CHECK(end_of_daemon() == end);
    start_with_faults();
    wait_for_frames(s, 1);
    wait_for_error("DP-1", "crashed with this scene");
    CHECK_STR(field("DP-1", "scene"), "terrain");
}

static void error_of_the_driver_blames_the_scene(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    desktop.end_expected = true;
    begin_fault("submit-fails");
    check_that_the_scene_is_blamed(s, 1);
}

static void stack_overflow_in_the_compiler_blames_the_scene(void) {
    struct screen *s = start("scene = \"terrain\"\nfps = 240\n");
    desktop.end_expected = true;
    begin_fault("compiler-overflows-the-stack");
    write_config("scene = \"two\"\nfps = 240\n");
    check_that_the_scene_is_blamed(s, -SIGSEGV);
}

static void lost_compositor_blames_no_scene(void) {
    enum { TIMES = 6 };
    for (int i = 0; i < TIMES; i++) {
        struct screen *s = i ? wl_container_of(desktop.screens.next, s, link) : start("scene = \"one\"\nfps = 240\npause = \"never\"\n");
        if (i) start_with_faults();
        wait_for_frames(s, 3 + i);
        wl_display_destroy_clients(desktop.display);
        CHECK(end_of_daemon() == 1);
        CHECK(!has_file("boardmarked.crash"));
    }
}

static void scene_of_a_disabled_monitor_is_not_blamed(void) {
    prepare("scene = \"one\"\nfps = 240\n[outputs.DP-2]\nscene = \"two\"\n");
    struct screen *s = plug("DP-1", W, H), *other = plug("DP-2", W, H);
    start_with_faults();
    WAIT(s->frames > 0 && other->frames > 0);
    write_config("scene = \"one\"\nfps = 240\n[outputs.DP-2]\nenabled = false\n");
    WAIT(!other->surface);
    CHECK_STR(field("DP-2", "state"), "disabled");
    kill(desktop.daemon, SIGSEGV);
    CHECK(end_of_daemon() == -SIGSEGV);
    write_config("scene = \"two\"\nfps = 240\n");
    int frames = s->frames;
    start_with_faults();
    WAIT(s->frames > frames && other->frames > 0);
    CHECK(shown(s, ID) == 2);
}

static void suboptimal_swapchain_is_replaced_after_the_callback(void) {
    struct screen *s = start("scene = \"one\"\nfps = 240\n");
    s->holds_callbacks = true;
    begin_fault("suboptimal");
    if (!wl_list_empty(&s->held_callbacks)) wl_list_init(&s->held_callbacks);
    int frames = s->frames;
    WAIT(!has_file("fault-suboptimal"));
    WAIT(s->frames > frames);
    int images = s->images;
    double end = seconds_now() + 0.3;
    while (seconds_now() < end) round_trip();
    CHECK(s->images == images);
    release_callbacks(s);
    wait_for_frames(s, 5);
}

static void next_does_not_wait_while_the_monitor_is_off(void) {
    start_and_switch_the_monitor_off("scene = [\"one\", \"two\"]\nevery = \"0\"\nfps = 240\n");
    CHECK(strcmp(field("DP-1", "gpu_ms"), "null") != 0);
    CHECK(seconds_for("next") < 2);
    CHECK_STR(field("DP-1", "scene"), "two");
    CHECK_STR(field("DP-1", "gpu_ms"), "null");
}

static void slow_rate_shows_a_new_setting_soon(void) {
    struct screen *s = start("scene = \"one\"\nfps = 0.05\npause = \"never\"\n");
    wait_for_no_error("DP-1");
    double began = seconds_now();
    int time = shown(s, MILLISECONDS);
    write_config("scene = \"one\"\nfps = 0.05\npause = \"never\"\n[scenes.one.params]\ntone = 5\n");
    WAIT(shown(s, TONE) == 5);
    CHECK(seconds_now() - began < 1);
    CHECK(shown(s, MILLISECONDS) == time);
}

static void slow_rate_changes_the_scene_in_time(void) {
    double began = seconds_now();
    struct screen *s = start("scene = [\"one\", \"two\"]\nevery = \"1s\"\nfps = 0.05\npause = \"never\"\n");
    WAIT(shown(s, ID) == 2);
    CHECK(seconds_now() - began < 5);
}

static void status_is_text_in_utf_8(void) {
    start("scene = \"one\"\n");
    write_config("\"\xff\xc3\xa4\xe2\x82\" = 1\n");
    wait_for_error(NULL, "unknown key");
    CHECK_STR(field(NULL, "error"), "line 1: unknown key \"\xef\xbf\xbd\xc3\xa4\xef\xbf\xbd\xef\xbf\xbd\"");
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
    fprintf(stderr, "usage: test-faults CASE, one of:\n");
    for (size_t i = 0; i < sizeof tests / sizeof *tests; i++) fprintf(stderr, "    %s\n", tests[i].name);
    return 2;
}
