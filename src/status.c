#include "status.h"
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "monitor.h"

static int length_of_utf8_character(const char *text) {
    const unsigned char *s = (const unsigned char *)text;
    int length = *s < 0x80 ? 1 : *s < 0xc2 ? 0 : *s < 0xe0 ? 2 : *s < 0xf0 ? 3 : *s < 0xf5 ? 4 : 0;
    for (int i = 1; i < length; i++)
        if ((s[i] & 0xc0) != 0x80) return 0;
    bool too_long = (*s == 0xe0 && s[1] < 0xa0) || (*s == 0xf0 && s[1] < 0x90);
    bool surrogate = *s == 0xed && s[1] >= 0xa0, beyond_unicode = *s == 0xf4 && s[1] >= 0x90;
    return too_long || surrogate || beyond_unicode ? 0 : length;
}

void print_json_string(FILE *f, const char *s) {
    static const char replacement_character[] = "\xef\xbf\xbd";
    fputc('"', f);
    for (int length; *s; s += length ? length : 1) {
        length = length_of_utf8_character(s);
        if (*s == '"' || *s == '\\') fprintf(f, "\\%c", *s);
        else if (length == 1 && *s < ' ') fprintf(f, "\\u%04x", *s);
        else if (length) fwrite(s, 1, length, f);
        else fputs(replacement_character, f);
    }
    fputc('"', f);
}

static void print_string(FILE *f, const char *text) {
    if (text && *text) print_json_string(f, text);
    else fputs("null", f);
}

static void print_number(FILE *f, const char *key, bool known, double value) {
    if (known) fprintf(f, ", \"%s\": %.6g", key, value);
    else fprintf(f, ", \"%s\": null", key);
}

char *status_of_monitors(const char *config_path, const char *config_error, bool with_gpu_ms) {
    char *text;
    size_t size;
    FILE *f = open_memstream(&text, &size);
    fprintf(f, "{\"version\": \"%s\", \"pid\": %d, \"config\": ", VERSION, getpid());
    print_string(f, config_path);
    fputs(", \"error\": ", f);
    print_string(f, config_error);
    fprintf(f, ", \"theme\": \"%s\", \"outputs\": [", desktop.light_theme ? "light" : "dark");
    for (struct monitor *m = monitors; m; m = m->next_monitor) {
        double gpu_ms = monitor_gpu_ms(m);
        fputs(m == monitors ? "{\"name\": " : ", {\"name\": ", f);
        print_string(f, m->name);
        fprintf(f, ", \"width\": %d, \"height\": %d, \"refresh\": %.6g, \"scene\": ", m->seen_w, m->seen_h, m->refresh);
        print_string(f, m->name_on_screen);
        fprintf(f, ", \"state\": \"%s\"", monitor_state(m));
        print_number(f, "fps", m->scene, monitor_rate(m));
        print_number(f, "scale", m->scene, m->configured.scale);
        print_number(f, "gpu_ms", with_gpu_ms && m->scene && gpu_ms != GPU_TIME_UNKNOWN, gpu_ms);
        struct gpu_ms_spread spread = {0};
        bool has_spread = with_gpu_ms && m->scene && monitor_gpu_ms_spread(m, &spread);
        print_number(f, "gpu_ms_p50", has_spread, spread.p50);
        print_number(f, "gpu_ms_p95", has_spread, spread.p95);
        print_number(f, "gpu_ms_max", has_spread, spread.max);
        fputs(", \"error\": ", f);
        print_string(f, monitor_error(m));
        fputc('}', f);
    }
    fputs("]}\n", f);
    fclose(f);
    return text;
}

char *status_refusal(const char *problem, const char *what) {
    char *text, message[1024];
    size_t size;
    FILE *f = open_memstream(&text, &size);
    snprintf(message, sizeof message, "%s: %s", problem, what);
    fputs("{\"error\": ", f);
    print_string(f, message);
    fputs("}\n", f);
    fclose(f);
    return text;
}
