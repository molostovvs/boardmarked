#include "check.h"
#include "config.h"
#include <math.h>
#include <sys/stat.h>

static char error[1024];

static struct config parse(const char *text) {
    struct config c = {0};
    *error = 0;
    if (!config_parse(&c, text, error, sizeof error)) fprintf(stderr, "unexpected: %s\n", error);
    CHECK_STR(error, "");
    return c;
}

static void fails(const char *text, const char *want) {
    struct config c = {0};
    snprintf(error, sizeof error, "no error for: %s", text);
    CHECK(!config_parse(&c, text, error, sizeof error));
    CHECK_STR(error, want);
}

static const char *list(struct monitor_settings s) {
    static char text[256];
    *text = 0;
    for (char **id = s.scenes; *id; id++) {
        strcat(strcat(text, *id), " ");
        free(*id);
    }
    free(s.scenes);
    return text;
}

static void defaults(void) {
    struct config c = parse("");
    struct monitor_settings s = config_monitor(&c, "DP-1");
    struct scene_info author = {.id = "orbits", .fps = 24};
    CHECK(s.enabled && !s.shuffle && s.every == 1800 && s.pause == PAUSE_COVERED);
    CHECK_STR(list(s), "terrain ");
    CHECK(config_fps(&c, "DP-1", &author) == 24);
    CHECK(config_speed(&c, "orbits") == 1);
    config_free(&c);
}

static void precedence(void) {
    struct config c = parse("scene = [\"a\", \"b-2\"]\nevery = \"90s\"\nshuffle = true\nfps = 50\npause = \"never\"\n"
                            "[scenes.a]\nfps = 60\nspeed = 16\n"
                            "[outputs.DP-1]\nfps = 10.5\nscene = \"c\"\nevery = \"2h\"\nshuffle = false\npause = \"fullscreen\"\n"
                            "[outputs.HDMI-A-1]\nenabled = false\n");
    struct monitor_settings own = config_monitor(&c, "DP-1"), off = config_monitor(&c, "HDMI-A-1");
    CHECK(own.enabled && own.every == 7200 && !own.shuffle && own.pause == PAUSE_FULLSCREEN);
    CHECK_STR(list(own), "c ");
    CHECK(!off.enabled && off.every == 90 && off.shuffle && off.pause == PAUSE_NEVER);
    CHECK_STR(list(off), "a b-2 ");
    struct scene_info a = {.id = "a", .fps = 24}, b = {.id = "b-2", .fps = 24};
    CHECK(config_fps(&c, "DP-1", &a) == 10.5);
    CHECK(config_fps(&c, "HDMI-A-1", &a) == 60);
    CHECK(config_fps(&c, "HDMI-A-1", &b) == 50);
    CHECK(config_speed(&c, "a") == 16 && config_speed(&c, "b-2") == 1);
    config_free(&c);
}

static void write_scene(const char *id, const char *text) {
    char path[512];
    snprintf(path, sizeof path, "%s/boardmarked/scenes/%s", getenv("XDG_DATA_HOME"), id);
    char command[1100];
    snprintf(command, sizeof command, "mkdir -p '%s' && touch '%s/image.frag'", path, path);
    CHECK(!system(command));
    strcat(path, "/scene.toml");
    FILE *f = fopen(path, "w");
    fputs(text, f);
    fclose(f);
}

static void falls_back_to_the_default(const char *text, const char *want) {
    struct config c = parse(text);
    struct scene_info info, declared;
    CHECK(scene_find("orbits", &info, error, sizeof error));
    declared = info;
    CHECK(!config_scene(&c, &info, error, sizeof error));
    CHECK_STR(error, want);
    CHECK(!memcmp(&info, &declared, sizeof info));
    config_free(&c);
}

static void params(void) {
    write_scene("orbits", "frag = \"image.frag\"\nscale = 0.7\n"
                "[params.color]\ntype = \"color\"\ndefault = \"#000000\"\n[params.count]\ntype = \"int\"\ndefault = 12\nmin = 1\nmax = 64\n"
                "[params.size]\ntype = \"float\"\ndefault = 1\nmin = 0.5\nmax = 2\n[params.on]\ntype = \"bool\"\ndefault = false\n"
                "[params.inexact]\ntype = \"float\"\ndefault = 0.3\nmin = 0.1\nmax = 0.7\n");
    write_scene("broken", "frag = ");
    struct config c = parse("[scenes.orbits]\nscale = 0.5\n[scenes.orbits.params]\ncolor = \"#ff0080\"\ncount = 64\nsize = 2\non = true\n"
                            "[scenes.broken.params]\nx = 1\n[scenes.deleted.params]\nx = 1\n");
    struct scene_info info;
    CHECK(scene_find("orbits", &info, error, sizeof error));
    CHECK(config_scene(&c, &info, error, sizeof error));
    CHECK(info.scale == 0.5);
    CHECK(info.params[0].value[0] == 1 && info.params[0].value[1] == 0 && fabsf(info.params[0].value[2] - 128 / 255.0f) < 1e-6);
    CHECK(info.params[1].value[0] == 64 && info.params[2].value[0] == 2 && info.params[3].value[0] == 1);
    config_free(&c);

    for (int i = 0; i < 2; i++) {
        c = parse(i ? "[scenes.orbits.params]\ninexact = 0.7\n" : "[scenes.orbits.params]\ninexact = 0.1\n");
        CHECK(config_scene(&c, &info, error, sizeof error));
        CHECK(info.params[4].value[0] == (i ? 0.7f : 0.1f));
        config_free(&c);
    }
    falls_back_to_the_default("[scenes.orbits.params]\ninexact = 0.0999", "line 2: inexact must be a number from 0.1 to 0.7");

    falls_back_to_the_default("[scenes.orbits.params]\ncount = 65", "line 2: count must be a whole number from 1 to 64");
    falls_back_to_the_default("[scenes.orbits.params]\ncount = 2.5", "line 2: count must be a whole number from 1 to 64");
    falls_back_to_the_default("[scenes.orbits.params]\n\nsize = 0.4", "line 3: size must be a number from 0.5 to 2");
    falls_back_to_the_default("[scenes.orbits.params]\nsize = nan", "line 2: size must be a number from 0.5 to 2");
    falls_back_to_the_default("[scenes.orbits.params]\non = 1", "line 2: on must be true or false");
    falls_back_to_the_default("[scenes.orbits.params]\ncolor = \"red\"", "line 2: color must be a color as \"#7aa2f7\"");
    falls_back_to_the_default("[scenes.orbits.params]\ncolor = \"#12345g\"", "line 2: color must be a color as \"#7aa2f7\"");
    falls_back_to_the_default("[scenes.orbits.params]\nkolor = 1", "line 2: scene \"orbits\" has no parameter \"kolor\"");

    c = parse("[scenes.orbits]\nscale = 0.5\n[scenes.orbits.params]\nkolor = 1\ncount = 65\nsize = 2\n");
    CHECK(scene_find("orbits", &info, error, sizeof error));
    CHECK(!config_scene(&c, &info, error, sizeof error));
    CHECK_STR(error, "line 4: scene \"orbits\" has no parameter \"kolor\"");
    CHECK(info.scale == 0.5 && info.params[1].value[0] == 12 && info.params[2].value[0] == 2);
    config_free(&c);
}

static void mistakes(void) {
    fails("fps = 30\n\nsceen = \"terrain\"", "line 3: unknown key \"sceen\"");
    fails("fps = ", "line 1: missing value");
    fails("fps = 30\nfps = 40", "line 2: duplicate key");
    fails("fps = 241", "line 1: fps must be a number from 0 to 240");
    fails("fps = -1", "line 1: fps must be a number from 0 to 240");
    fails("fps = \"30\"", "line 1: fps must be a number from 0 to 240");
    fails("shuffle = 1", "line 1: shuffle must be true or false");
    fails("pause = \"always\"", "line 1: pause must be \"covered\", \"fullscreen\" or \"never\"");
    const char *every = "line 1: every must be a number with s, m or h, as \"90s\", or \"0\"";
    const char *times[] = {"30", "\"30\"", "\"m\"", "\"-5m\"", "\"1.5h\"", "\"5 m\"", "\"5d\"", "\"5mm\"", "\"\"", "0"};
    for (size_t i = 0; i < sizeof times / sizeof *times; i++) {
        char text[64];
        snprintf(text, sizeof text, "every = %s", times[i]);
        fails(text, every);
    }
    const char *scene = "line 1: scene must be a scene id, a list of ids, \"all\" or an absolute path";
    fails("scene = 1", scene);
    fails("scene = []", scene);
    fails("scene = \"My Scene\"", scene);
    fails("scene = \"a/b\"", scene);
    fails("scene = [\n\"a\",\n\"/tmp/b\"]", "line 3: a list of scenes can only hold scene ids");
    fails("outputs = 1", "line 1: outputs must be a table");
    fails("[outputs]\nDP-1 = 1", "line 2: outputs.DP-1 must be a table");
    fails("[outputs.DP-1]\nenabled = \"no\"", "line 2: enabled must be true or false");
    fails("[outputs.DP-1]\nspeed = 1", "line 2: unknown key \"speed\"");
    fails("[outputs.DP-1]\nfps = 500", "line 2: fps must be a number from 0 to 240");
    fails("enabled = false", "line 1: unknown key \"enabled\"");
    fails("[scenes]\na = 1", "line 2: scenes.a must be a table");
    fails("[scenes.a]\nspeed = 17", "line 2: speed must be a number from 0 to 16");
    fails("[scenes.a]\nscale = 0", "line 2: scale must be a number from 0.1 to 1");
    fails("[scenes.a]\nfps = 241", "line 2: fps must be a number from 0 to 240");
    fails("[scenes.a]\nparams = 1", "line 2: params must be a table");
    fails("[scenes.a]\nlight_params = 1", "line 2: light_params must be a table");
    fails("fps = 1\ntheme = \"black\"", "line 2: theme must be \"auto\", \"dark\" or \"light\"");
    fails("theme = true", "line 1: theme must be \"auto\", \"dark\" or \"light\"");
    fails("[outputs.DP-1]\ntheme = \"dark\"", "line 2: unknown key \"theme\"");
    fails("[scenes.a]\npause = \"never\"", "line 2: unknown key \"pause\"");
}

static void values_for_the_light_theme(void) {
    write_scene("orbits", "frag = \"image.frag\"\n"
                "[params.color]\ntype = \"color\"\ndefault = \"#000000\"\nlight = \"#ffffff\"\n[params.count]\ntype = \"int\"\ndefault = 12\nlight = 6\nmin = 1\nmax = 64\n"
                "[params.size]\ntype = \"float\"\ndefault = 1\n");
    struct config c = parse("[scenes.orbits.light_params]\ncolor = \"#ff0000\"\n[scenes.orbits.params]\ncount = 20\n");
    struct scene_info info;
    CHECK(scene_find("orbits", &info, error, sizeof error));
    CHECK(config_scene(&c, &info, error, sizeof error));
    CHECK(info.params[0].value[0] == 0 && info.params[0].light_value[0] == 1 && info.params[0].light_value[1] == 0);
    CHECK(info.params[1].value[0] == 20 && info.params[1].light_value[0] == 6);
    config_free(&c);
    falls_back_to_the_default("[scenes.orbits.light_params]\nsize = 1", "line 2: size of scene \"orbits\" has one value for both themes, which stands in params");
    falls_back_to_the_default("[scenes.orbits.light_params]\ncount = 65", "line 2: count must be a whole number from 1 to 64");
    falls_back_to_the_default("[scenes.orbits.light_params]\nkolor = 1", "line 2: scene \"orbits\" has no parameter \"kolor\"");
}

static void themes(void) {
    static const struct { const char *text; enum theme theme; } all[] =
        {{"", THEME_AUTO}, {"theme = \"auto\"", THEME_AUTO}, {"theme = \"dark\"", THEME_DARK}, {"theme = \"light\"", THEME_LIGHT}};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
        struct config c = parse(all[i].text);
        CHECK(config_theme(&c) == all[i].theme);
        config_free(&c);
    }
}

static void values(void) {
    struct config c = parse("every = \"0\"\nscene = \"/home/me/My Scene\"");
    struct monitor_settings s = config_monitor(&c, "X");
    CHECK(s.every == 0);
    CHECK_STR(list(s), "/home/me/My Scene ");
    config_free(&c);
    c = parse("every = \"5m\"\nfps = 0");
    s = config_monitor(&c, "X");
    CHECK(s.every == 300 && config_fps(&c, "X", &(struct scene_info){.id = "a", .fps = 30}) == 0);
    list(s);
    config_free(&c);
}

static void all_names_every_scene_directory(void) {
    write_scene("orbits", "frag = \"image.frag\"\n");
    write_scene("broken", "frag = ");
    struct config c = parse("scene = \"all\"");
    CHECK_STR(list(config_monitor(&c, "X")), "broken orbits ");
    config_free(&c);
}

int main(void) {
    char dir[] = "/tmp/boardmarked-XXXXXX", command[64];
    CHECK(mkdtemp(dir) != NULL);
    setenv("XDG_DATA_HOME", dir, 1);
    setenv("BOARDMARKED_DATA", dir, 1);
    defaults();
    precedence();
    params();
    values_for_the_light_theme();
    themes();
    values();
    all_names_every_scene_directory();
    mistakes();
    snprintf(command, sizeof command, "rm -r '%s'", dir);
    CHECK(!system(command));
    return failures != 0;
}
