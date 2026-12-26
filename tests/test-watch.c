#include "check.h"
#include "watch.h"
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>

static struct watcher w;
static bool changed;
static char dir[] = "/tmp/boardmarked-XXXXXX";

void die(const char *message) {
    fprintf(stderr, "%s\n", message);
    exit(1);
}

static void sh(const char *format, ...) {
    char command[512];
    va_list args;
    va_start(args, format);
    vsnprintf(command, sizeof command, format, args);
    va_end(args);
    CHECK(!system(command));
}

static void watch_only(const char *file, const char *directory) {
    char path[128];
    snprintf(path, sizeof path, "%s/%s", dir, file ? file : directory);
    watch_begin(&w);
    if (file) watch_file(&w, path, &changed);
    if (directory) watch_directory(&w, path, &changed);
    watch_end(&w);
    watch_read(&w);
    changed = false;
}

static bool noticed(void) {
    watch_read(&w);
    bool was = changed;
    changed = false;
    return was;
}

#define DOES(...) do { watch_only("config/app/config.toml", NULL); sh(__VA_ARGS__); CHECK(noticed()); } while (0)
#define DOES_NOT(...) do { watch_only("config/app/config.toml", NULL); sh(__VA_ARGS__); CHECK(!noticed()); } while (0)

static void file_whose_directories_do_not_exist_yet(void) {
    DOES("mkdir config");
    DOES_NOT("touch config/other");
    DOES("mkdir config/app");
    DOES("echo 1 > config/app/config.toml");
    DOES("echo 2 > config/app/config.toml");
    DOES_NOT("cat config/app/config.toml > /dev/null; echo 2 > config/app/config.toml.new");
    DOES("mv config/app/config.toml.new config/app/config.toml");
    DOES("rm config/app/config.toml");
}

static void file_that_an_editor_moves_away_and_writes_again(void) {
    DOES("echo 3 > config/app/config.toml");
    DOES("mv config/app/config.toml config/app/config.toml~; echo 4 > config/app/config.toml");
}

static void file_behind_links_as_gnu_stow_makes_them(void) {
    sh("mkdir -p dotfiles/app; echo 1 > dotfiles/app/config.toml; rm config/app/config.toml");
    DOES("ln -s ../../dotfiles/app/config.toml config/app/config.toml");
    DOES("echo 2 > dotfiles/app/config.toml");
    DOES("echo 3 > dotfiles/app/new; mv dotfiles/app/new dotfiles/app/config.toml");
    DOES("rm config/app/config.toml");
    DOES("rm -r config/app");
    DOES("ln -s \"$PWD/dotfiles/app\" config/app");
    DOES("echo 4 > dotfiles/app/config.toml");
    DOES("echo 5 > dotfiles/app/new; mv dotfiles/app/new dotfiles/app/config.toml");
    DOES("rm config/app");
    DOES("ln -s ../dotfiles/app config/app");
    DOES("rm -r dotfiles/app");
    DOES("mkdir dotfiles/app");
    DOES("echo 1 > dotfiles/app/config.toml");
}

static void link_to_itself(void) {
    sh("rm config/app; mkdir config/app; ln -s config.toml config/app/config.toml");
    DOES("rm config/app/config.toml");
}

static void directory_with_a_linked_file(void) {
    sh("mkdir scene shared; echo 1 > scene/image.frag; echo 1 > shared/common.glsl; ln -s ../shared/common.glsl scene/common.glsl");
    watch_only(NULL, "scene");
    sh("echo 2 > scene/image.frag");
    CHECK(noticed());
    sh("echo 3 > scene/.image.frag.swp; echo 3 > scene/image.frag~; cat scene/* > /dev/null");
    CHECK(!noticed());
    sh("mv scene/image.frag~ scene/image.frag");
    CHECK(noticed());
    sh("echo 2 > shared/common.glsl");
    CHECK(noticed());
}

static void directory_that_is_no_longer_watched(void) {
    watch_only("scene/image.frag", NULL);
    sh("echo 3 > shared/common.glsl");
    CHECK(!noticed());
}

static int watches(void) {
    char path[64], line[256];
    int n = 0;
    snprintf(path, sizeof path, "/proc/self/fdinfo/%d", w.fd);
    FILE *f = fopen(path, "r");
    while (fgets(line, sizeof line, f)) n += !strncmp(line, "inotify", 7);
    fclose(f);
    return n;
}

static void a_home_directory_named_as_a_scene_costs_few_watches(void) {
    sh("mkdir home; cd home; for i in $(seq 40); do mkdir -p $i/a $i/b $i/c; ln -s ../../scene/image.frag $i/link; done");
    watch_only(NULL, "home");
    CHECK(watches() <= 110);
}

int main(void) {
    CHECK(mkdtemp(dir) != NULL && !chdir(dir));
    watch_open(&w);
    file_whose_directories_do_not_exist_yet();
    file_that_an_editor_moves_away_and_writes_again();
    file_behind_links_as_gnu_stow_makes_them();
    link_to_itself();
    directory_with_a_linked_file();
    directory_that_is_no_longer_watched();
    watch_only(NULL, "scene");
    int before = watches();
    for (int i = 0; i < 100; i++) watch_only(NULL, "scene");
    CHECK(watches() == before && before == 2);
    a_home_directory_named_as_a_scene_costs_few_watches();
    CHECK(!chdir("/"));
    sh("rm -r '%s'", dir);
    return failures != 0;
}
