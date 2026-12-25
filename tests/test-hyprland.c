#include "check.h"
#include "hyprland.h"
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#define ONLY_THE_SPECIAL_WORKSPACE_HAS_WINDOWS "DP-1"
#define WINDOWS_ONLY_ON_A_HIDDEN_WORKSPACE "HDMI-A-1"
#define FULLSCREEN_WINDOW "DP-3"
static const char answer[] =
    "[{\n    \"id\": 0,\n    \"name\": \"DP-1\",\n    \"description\": \"A \\\"quoted\\\" ]} name\",\n"
    "    \"activeWorkspace\": {\n        \"address\": \"7\",\n        \"id\": 7,\n        \"name\": \"7\"\n    },\n"
    "    \"specialWorkspace\": {\n        \"address\": \"special:magic\",\n        \"name\": \"special:magic\"\n    },\n"
    "    \"reserved\": [0, 0, 0, 34],\n    \"scale\": 1.50\n},{\n    \"id\": 1,\n    \"name\": \"HDMI-A-1\",\n"
    "    \"activeWorkspace\": {\n        \"id\": -1337,\n        \"name\": \"web\"\n    },\n"
    "    \"specialWorkspace\": {\n        \"address\": \"\",\n        \"type\": \"\",\n        \"name\": \"\"\n    }\n},{\n"
    "    \"id\": 2,\n    \"name\": \"DP-3\",\n    \"activeWorkspace\": {\n        \"id\": 3,\n        \"name\": \"3\"\n    },\n"
    "    \"specialWorkspace\": {\n        \"id\": 0,\n        \"name\": \"\"\n    }\n}]\n\n\n"
    "[{\n    \"id\": 7,\n    \"name\": \"7\",\n    \"monitor\": \"DP-1\",\n    \"windows\": 0,\n    \"hasfullscreen\": false,\n"
    "    \"lastwindowtitle\": \"\"\n},{\n    \"id\": -99,\n    \"name\": \"special:magic\",\n    \"monitor\": \"DP-1\",\n    \"windows\": 2,\n"
    "    \"hasfullscreen\": false,\n    \"lastwindowtitle\": \"\\\", \\\"windows\\\": 0\"\n},{\n    \"id\": 8,\n    \"name\": \"8\",\n"
    "    \"monitor\": \"HDMI-A-1\",\n    \"windows\": 5,\n    \"hasfullscreen\": true,\n    \"lastwindowtitle\": \"hidden\"\n},{\n"
    "    \"id\": -1337,\n    \"name\": \"web\",\n    \"monitor\": \"HDMI-A-1\",\n    \"windows\": 0,\n    \"hasfullscreen\": false\n},{\n"
    "    \"id\": 3,\n    \"name\": \"3\",\n    \"monitor\": \"DP-3\",\n    \"windows\": 1,\n    \"hasfullscreen\": true\n}]";

static void only_a_connected_settings_window_alone_leaves_the_wallpaper_visible(void) {
    char window[] = "[{\"name\": \"DP-1\", \"activeWorkspace\": {\"name\": \"1\"}, \"specialWorkspace\": {\"name\": \"\"}}]"
                    "[{\"name\": \"1\", \"windows\": 1, \"hasfullscreen\": false, \"lastwindowtitle\": \"boardmarked\"}]";
    CHECK(hypr_cover(window, "DP-1", true) == COVER_NONE);
    CHECK(hypr_cover(window, "DP-1", false) == COVER_WINDOW);
    strstr(window, ": 1,")[2] = '2';
    CHECK(hypr_cover(window, "DP-1", true) == COVER_WINDOW);
}

static void covers(void) {
    CHECK(hypr_cover(answer, ONLY_THE_SPECIAL_WORKSPACE_HAS_WINDOWS, false) == COVER_WINDOW);
    CHECK(hypr_cover(answer, WINDOWS_ONLY_ON_A_HIDDEN_WORKSPACE, false) == COVER_NONE);
    CHECK(hypr_cover(answer, FULLSCREEN_WINDOW, false) == COVER_FULLSCREEN);
    CHECK(hypr_cover(answer, "DP-2", false) == COVER_UNKNOWN);
    CHECK(hypr_cover("unknown request", "DP-1", false) == COVER_UNKNOWN);
    CHECK(hypr_cover("[]\n\n\n[]", "DP-1", false) == COVER_UNKNOWN);
}

static void answer_that_breaks_off_is_unknown(void) {
    char part[sizeof answer];
    for (size_t n = 0; n < sizeof answer - 1; n++) {
        memcpy(part, answer, n);
        part[n] = 0;
        CHECK(hypr_cover(part, "DP-1", false) == COVER_UNKNOWN);
    }
}

static int listen_at(const char *dir, const char *name) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    snprintf(a.sun_path, sizeof a.sun_path, "%s/%s", dir, name);
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    CHECK(!bind(fd, (struct sockaddr *)&a, sizeof a) && !listen(fd, 4));
    return fd;
}

static void lock_file(const char *dir, const char *text) {
    char path[256];
    CHECK(!mkdir(dir, 0700));
    snprintf(path, sizeof path, "%s/hyprland.lock", dir);
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

static void event(int fd, const char *text) { CHECK(write(fd, text, strlen(text)) == (ssize_t)strlen(text)); }

static void answer_in_two_parts_is_one_answer(const struct hypr *h, int questions) {
    if (!fork()) {
        char question[100] = "";
        int c = accept(questions, NULL, NULL);
        read(c, question, sizeof question - 1);
        event(c, strcmp(question, "[[BATCH]]j/monitors;j/workspaces") ? "wrong question" : "first ");
        usleep(20000);
        event(c, "second");
        _exit(0);
    }
    char *text = hypr_ask(h);
    CHECK(text != NULL);
    if (text) CHECK_STR(text, "first second");
    free(text);
}

static void sockets(const char *runtime) {
    char dir[96], dead[96];
    struct hypr h;
    snprintf(dir, sizeof dir, "%s/hypr", runtime);
    CHECK(!mkdir(dir, 0700));
    snprintf(dir, sizeof dir, "%s/hypr/live", runtime);
    snprintf(dead, sizeof dead, "%s/hypr/zdead", runtime);
    lock_file(dir, "4242\nwayland-1\n");
    lock_file(dead, "4243\nwayland-1\n");
    CHECK(!hypr_find(&h, runtime, 1));
    CHECK(hypr_find(&h, runtime, 4242));
    CHECK_STR(h.dir, dir);
    bool before_there_are_sockets = hypr_connect(&h) || hypr_ask(&h);
    CHECK(!before_there_are_sockets);

    int events = listen_at(dir, ".socket2.sock"), questions = listen_at(dir, ".socket.sock");
    CHECK(hypr_connect(&h));
    int peer = accept(events, NULL, NULL);
    bool lost_without_anything_to_read = hypr_read(&h);
    CHECK(!lost_without_anything_to_read && h.events >= 0);
    event(peer, "windowtitle>>5612\nwindowtitlev2>>5612,vim\nactivewindow>>kitty,vim\n");
    CHECK(!hypr_read(&h));
    event(peer, "activewindow>>kitty,vim\nopenwindow>>5612,7,kitty,vim\nwindowtitle>>5612\n");
    CHECK(hypr_read(&h));
    event(peer, "someneweventname>>1\n");
    CHECK(hypr_read(&h));
    close(peer);
    CHECK(hypr_read(&h) && h.events == -1);
    CHECK(hypr_connect(&h));
    answer_in_two_parts_is_one_answer(&h, questions);
}

int main(void) {
    char dir[] = "/tmp/boardmarked-XXXXXX", command[64];
    CHECK(mkdtemp(dir) != NULL);
    covers();
    answer_that_breaks_off_is_unknown();
    only_a_connected_settings_window_alone_leaves_the_wallpaper_visible();
    sockets(dir);
    snprintf(command, sizeof command, "rm -r '%s'", dir);
    CHECK(!system(command));
    return failures != 0;
}
