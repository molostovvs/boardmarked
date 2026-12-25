// Prototype: animated terrain wallpaper.
//   terrain-waves render OUT_PREFIX T...  render frames offscreen to PPM files
//   terrain-waves bench                   GPU and CPU time per offscreen frame
//   terrain-waves run [FPS] [SECONDS]     layer-shell background
#define _GNU_SOURCE
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GL/gl.h>
#include <GL/glext.h>
#include <glob.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/timerfd.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>
#include <wayland-egl.h>
#define namespace namespace_
#include "layer-shell.h"
#undef namespace

#define TEX 1024
#define SPOT_W 82
#define SPOT_H 35
enum { COLS = 860, ROWS = 560 };

static void die(const char *m) { fprintf(stderr, "%s\n", m); exit(1); }

static char *slurp(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb");
    if (!f) die(path);
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    rewind(f);
    char *b = malloc(n + 1);
    if (fread(b, 1, n, f) != (size_t)n) die("short read");
    b[n] = 0;
    fclose(f);
    if (len) *len = n;
    return b;
}

static GLuint shader(GLenum type, const char *src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[4096]; glGetShaderInfoLog(s, sizeof log, NULL, log); die(log); }
    return s;
}

static GLuint program(const char *vs, const char *fs) {
    GLuint p = glCreateProgram();
    glAttachShader(p, shader(GL_VERTEX_SHADER, vs));
    glAttachShader(p, shader(GL_FRAGMENT_SHADER, fs));
    glLinkProgram(p);
    GLint ok;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) die("link failed");
    return p;
}

static int W = 3440, H = 1440;
static GLuint scene, post, vaoGrid, vaoTri, texLayers, texSpots;
static GLsizei nidx;
static GLuint fbo[6], tex[6], depth;  // 0 scene, 1 quarter, 2-3 quarter blur, 4-5 sixteenth
static const int div_[6] = {1, 4, 4, 4, 16, 16};

static GLuint target(int i) {
    int w = W / div_[i], h = H / div_[i];
    glGenTextures(1, &tex[i]);
    glBindTexture(GL_TEXTURE_2D, tex[i]);
    glTexStorage2D(GL_TEXTURE_2D, 1, i ? GL_R16F : GL_RG16F, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenFramebuffers(1, &fbo[i]);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo[i]);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[i], 0);
    return tex[i];
}

static void gl_init(void) {
    char *v = slurp("scene.vert", NULL), *f = slurp("scene.frag", NULL), *p = slurp("post.frag", NULL);
    scene = program(v, f);
    post = program("#version 430 core\nout vec2 uv;void main(){uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);"
                   "gl_Position=vec4(uv*2.-1.,0,1);}", p);
    free(v); free(f); free(p);

    size_t len;
    char *data = slurp("terrain.bin", &len);
    if (len != TEX * TEX * 8 + SPOT_W * SPOT_H) die("bad terrain.bin");
    glGenTextures(1, &texLayers);
    glBindTexture(GL_TEXTURE_2D, texLayers);
    glTexStorage2D(GL_TEXTURE_2D, 11, GL_RGBA16F, TEX, TEX);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, TEX, TEX, GL_RGBA, GL_HALF_FLOAT, data);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glGenTextures(1, &texSpots);
    glBindTexture(GL_TEXTURE_2D, texSpots);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_R8, SPOT_W, SPOT_H);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SPOT_W, SPOT_H, GL_RED, GL_UNSIGNED_BYTE, data + TEX * TEX * 8);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    free(data);

    // near rows first, so the depth test rejects hidden terrain before shading it
    nidx = (ROWS - 1) * (COLS * 2 + 1);
    GLuint *idx = malloc(nidx * sizeof *idx), *q = idx, ebo;
    for (GLuint r = 0; r + 1 < ROWS; r++) {
        for (GLuint c = 0; c < COLS; c++) { *q++ = r * COLS + c; *q++ = (r + 1) * COLS + c; }
        *q++ = ~0u;
    }
    glGenVertexArrays(1, &vaoTri);
    glGenVertexArrays(1, &vaoGrid);
    glBindVertexArray(vaoGrid);
    glGenBuffers(1, &ebo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, nidx * sizeof *idx, idx, GL_STATIC_DRAW);
    free(idx);
    glEnable(GL_PRIMITIVE_RESTART_FIXED_INDEX);

    for (int i = 0; i < 6; i++) target(i);
    glGenRenderbuffers(1, &depth);
    glBindRenderbuffer(GL_RENDERBUFFER, depth);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, W, H);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo[0]);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) die("fbo");
}

static void bind_tex(int unit, GLuint t) { glActiveTexture(GL_TEXTURE0 + unit); glBindTexture(GL_TEXTURE_2D, t); }

static void pass(int dst, GLuint src, int mode, float dx, float dy, float sigma) {
    glBindFramebuffer(GL_FRAMEBUFFER, dst < 0 ? 0 : fbo[dst]);
    glViewport(0, 0, dst < 0 ? W : W / div_[dst], dst < 0 ? H : H / div_[dst]);
    bind_tex(0, src);
    glUniform1i(glGetUniformLocation(post, "mode"), mode);
    glUniform2f(glGetUniformLocation(post, "dir"), dx, dy);
    glUniform1f(glGetUniformLocation(post, "sigma"), sigma);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

static void draw(double t, GLuint out) {
    // world units per second; long swells move faster than short ones, like deep water
    static const double vel[4][2] = {{0.10, -0.42}, {-0.16, -0.30}, {0.14, -0.16}, {-0.05, -0.36}};
    float off[8];
    for (int i = 0; i < 4; i++)
        for (int k = 0; k < 2; k++) {
            double o = vel[i][k] * t / (3072 * 0.06);
            off[i * 2 + k] = (float)(o - floor(o));
        }
    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "terrain");
    glBindFramebuffer(GL_FRAMEBUFFER, fbo[0]);
    glViewport(0, 0, W, H);
    glEnable(GL_DEPTH_TEST);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(scene);
    glUniform2fv(glGetUniformLocation(scene, "off"), 4, off);
    glUniform2i(glGetUniformLocation(scene, "grid"), COLS, ROWS);
    glUniform2f(glGetUniformLocation(scene, "res"), W, H);
    bind_tex(0, texLayers);
    bind_tex(1, texSpots);
    glBindVertexArray(vaoGrid);
    glDrawElements(GL_TRIANGLE_STRIP, nidx, GL_UNSIGNED_INT, 0);
    GLenum att = GL_DEPTH_ATTACHMENT;
    glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, &att);
    glDisable(GL_DEPTH_TEST);

    glPopDebugGroup();
    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "bloom");
    glUseProgram(post);
    glBindVertexArray(vaoTri);
    pass(1, tex[0], 0, 0, 0, 1);
    pass(2, tex[1], 1, 1, 0, 1.5f);
    pass(3, tex[2], 1, 0, 1, 1.5f);
    pass(4, tex[3], 0, 0, 0, 1);
    pass(5, tex[4], 1, 1, 0, 1.75f);
    pass(4, tex[5], 1, 0, 1, 1.75f);
    glPopDebugGroup();
    glPushDebugGroup(GL_DEBUG_SOURCE_APPLICATION, 0, -1, "composite");
    bind_tex(2, tex[1]);
    bind_tex(3, tex[3]);
    bind_tex(4, tex[4]);
    if (out) {
        glBindFramebuffer(GL_FRAMEBUFFER, out);
        glViewport(0, 0, W, H);
        bind_tex(0, tex[0]);
        glUniform1i(glGetUniformLocation(post, "mode"), 2);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    } else
        pass(-1, tex[0], 2, 0, 0, 1);
    glPopDebugGroup();
}

static EGLDisplay dpy;
static EGLContext ctx;
static EGLConfig cfg;

static void egl_init(EGLenum platform, void *native, EGLint surface) {
    dpy = eglGetPlatformDisplay(platform, native, NULL);
    if (!eglInitialize(dpy, NULL, NULL)) die("eglInitialize");
    eglBindAPI(EGL_OPENGL_API);
    EGLint n, ca[] = {EGL_SURFACE_TYPE, surface, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8,
                      EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 0, EGL_NONE};
    if (!eglChooseConfig(dpy, ca, &cfg, 1, &n) || !n) die("eglChooseConfig");
    EGLint xa[] = {EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 3, EGL_NONE};
    ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, xa);
    if (!ctx) die("eglCreateContext");
}

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }

static int by_value(const void *a, const void *b) { double d = *(double *)a - *(double *)b; return (d > 0) - (d < 0); }

static int offscreen(int argc, char **argv) {
    EGLDeviceEXT dev[8];
    EGLint nd;
    ((PFNEGLQUERYDEVICESEXTPROC)eglGetProcAddress("eglQueryDevicesEXT"))(8, dev, &nd);
    egl_init(EGL_PLATFORM_DEVICE_EXT, dev[0], EGL_PBUFFER_BIT);
    eglMakeCurrent(dpy, EGL_NO_SURFACE, EGL_NO_SURFACE, ctx);
    gl_init();
    GLuint t, f, q;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA8, W, H);
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t, 0);
    if (!strcmp(argv[1], "render")) {
        unsigned char *px = malloc(W * H * 3);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        for (int i = 3; i < argc; i++) {
            char name[512];
            draw(atof(argv[i]), f);
            glBindFramebuffer(GL_FRAMEBUFFER, f);
            glReadPixels(0, 0, W, H, GL_RGB, GL_UNSIGNED_BYTE, px);
            snprintf(name, sizeof name, "%s-%s.ppm", argv[2], argv[i]);
            FILE *o = fopen(name, "wb");
            if (!o) die(name);
            fprintf(o, "P6 %d %d 255\n", W, H);
            for (int y = H - 1; y >= 0; y--) fwrite(px + y * W * 3, 3, W, o);
            fclose(o);
        }
        free(px);
        return 0;
    }
    enum { WARM = 600, N = 1200 };
    static double gpu[N], cpu[N];
    glGenQueries(1, &q);
    for (int i = -WARM; i < N; i++) {
        GLuint64 ns;
        glBeginQuery(GL_TIME_ELAPSED, q);
        double a = now();
        draw((i + WARM) / 30.0, f);
        double b = now();
        glEndQuery(GL_TIME_ELAPSED);
        glGetQueryObjectui64v(q, GL_QUERY_RESULT, &ns);
        if (i >= 0) { gpu[i] = ns * 1e-6; cpu[i] = (b - a) * 1e3; }
    }
    qsort(gpu, N, sizeof *gpu, by_value);
    qsort(cpu, N, sizeof *cpu, by_value);
    printf("GPU ms/frame: median %.3f  p95 %.3f   CPU ms in draw(): median %.3f\n", gpu[N / 2], gpu[N * 95 / 100], cpu[N / 2]);
    return 0;
}

static struct wl_compositor *comp;
static struct zwlr_layer_shell_v1 *shell;
static int configured, waiting;

static void reg_add(void *d, struct wl_registry *r, uint32_t id, const char *i, uint32_t v) {
    if (!strcmp(i, "wl_compositor")) comp = wl_registry_bind(r, id, &wl_compositor_interface, 4);
    if (!strcmp(i, "zwlr_layer_shell_v1")) shell = wl_registry_bind(r, id, &zwlr_layer_shell_v1_interface, 1);
}
static void reg_del(void *d, struct wl_registry *r, uint32_t id) {}
static const struct wl_registry_listener reg_l = {reg_add, reg_del};

static void on_configure(void *d, struct zwlr_layer_surface_v1 *s, uint32_t serial, uint32_t w, uint32_t h) {
    zwlr_layer_surface_v1_ack_configure(s, serial);
    W = w; H = h; configured = 1;
}
static void on_closed(void *d, struct zwlr_layer_surface_v1 *s) { exit(0); }
static const struct zwlr_layer_surface_v1_listener ls_l = {on_configure, on_closed};

static void on_frame(void *d, struct wl_callback *cb, uint32_t t) { wl_callback_destroy(cb); waiting = 0; }
static const struct wl_callback_listener cb_l = {on_frame};

static char hypr_dir[108];

// Finds the Hyprland that owns our Wayland connection. HYPRLAND_INSTANCE_SIGNATURE is not enough:
// tmux keeps the value of a dead session.
static void find_hyprland(struct wl_display *wl) {
    struct ucred peer;
    socklen_t len = sizeof peer;
    const char *rt = getenv("XDG_RUNTIME_DIR");
    if (!rt || getsockopt(wl_display_get_fd(wl), SOL_SOCKET, SO_PEERCRED, &peer, &len)) return;
    char pat[256];
    glob_t g;
    snprintf(pat, sizeof pat, "%s/hypr/*/hyprland.lock", rt);
    if (!glob(pat, 0, NULL, &g))
        for (size_t i = 0; i < g.gl_pathc; i++) {
            FILE *f = fopen(g.gl_pathv[i], "r");
            int pid = 0;
            if (f && fscanf(f, "%d", &pid) == 1 && pid == peer.pid) {
                *strrchr(g.gl_pathv[i], '/') = 0;
                snprintf(hypr_dir, sizeof hypr_dir, "%s", g.gl_pathv[i]);
            }
            if (f) fclose(f);
        }
    globfree(&g);
}

static int hypr_socket(const char *name) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    if (!*hypr_dir || snprintf(a.sun_path, sizeof a.sun_path, "%s/%s", hypr_dir, name) >= (int)sizeof a.sun_path) return -1;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (connect(fd, (struct sockaddr *)&a, sizeof a)) { close(fd); return -1; }
    return fd;
}

// Hyprland sends frame callbacks to a fully covered layer too, so ask it. Any window counts as cover.
static int covered(void) {
    int fd = hypr_socket(".socket.sock"), n = 0;
    if (fd < 0) return 0;
    char b[2048], *p;
    size_t len = 0;
    ssize_t r;
    if (write(fd, "activeworkspace", 15) == 15)
        while (len < sizeof b - 1 && (r = read(fd, b + len, sizeof b - 1 - len)) > 0) len += r;
    close(fd);
    b[len] = 0;
    if ((p = strstr(b, "windows: "))) n = atoi(p + 9);
    return n > 0;
}

static int run(double fps, double seconds) {
    struct wl_display *wl = wl_display_connect(NULL);
    if (!wl) die("no wayland");
    struct wl_registry *reg = wl_display_get_registry(wl);
    wl_registry_add_listener(reg, &reg_l, NULL);
    wl_display_roundtrip(wl);
    if (!comp || !shell) die("no layer shell");
    struct wl_surface *surf = wl_compositor_create_surface(comp);
    struct zwlr_layer_surface_v1 *ls =
        zwlr_layer_shell_v1_get_layer_surface(shell, surf, NULL, ZWLR_LAYER_SHELL_V1_LAYER_BACKGROUND, "wallpaper");
    zwlr_layer_surface_v1_set_anchor(ls, 15);
    zwlr_layer_surface_v1_set_exclusive_zone(ls, -1);
    zwlr_layer_surface_v1_add_listener(ls, &ls_l, NULL);
    struct wl_region *none = wl_compositor_create_region(comp), *all = wl_compositor_create_region(comp);
    wl_region_add(all, 0, 0, 1 << 20, 1 << 20);
    wl_surface_set_input_region(surf, none);
    wl_surface_set_opaque_region(surf, all);
    wl_surface_commit(surf);
    while (!configured) wl_display_roundtrip(wl);

    egl_init(EGL_PLATFORM_WAYLAND_KHR, wl, EGL_WINDOW_BIT);
    struct wl_egl_window *win = wl_egl_window_create(surf, W, H);
    EGLSurface es = eglCreatePlatformWindowSurface(dpy, cfg, win, NULL);
    eglMakeCurrent(dpy, es, es, ctx);
    eglSwapInterval(dpy, 0);
    gl_init();

    int tfd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC);
    long ns = 1e9 / fps;
    struct itimerspec its = {{ns / 1000000000, ns % 1000000000}, {ns / 1000000000, ns % 1000000000}};
    static const struct itimerspec stop;
    find_hyprland(wl);
    int ev = getenv("NO_PAUSE") ? -1 : hypr_socket(".socket2.sock"), hidden = ev >= 0 && covered();
    if (ev < 0) fprintf(stderr, "warning: no Hyprland event socket, drawing even when covered\n");
    else fprintf(stderr, hidden ? "covered: stopped\n" : "visible: running\n");
    timerfd_settime(tfd, 0, hidden ? &stop : &its, NULL);
    struct pollfd pfd[3] = {{wl_display_get_fd(wl), POLLIN, 0}, {tfd, POLLIN, 0}, {ev, POLLIN, 0}};
    draw(0, 0);                         // a first frame even when hidden, so the layer is never empty
    eglSwapBuffers(dpy, es);
    double start = now(), report = start, t = 0;
    int frames = 0, skipped = 0;
    while (seconds <= 0 || now() - start < seconds) {
        while (wl_display_prepare_read(wl)) wl_display_dispatch_pending(wl);
        wl_display_flush(wl);
        poll(pfd, 3, seconds > 0 ? 1000 : -1);
        if (pfd[0].revents & POLLIN) wl_display_read_events(wl); else wl_display_cancel_read(wl);
        if (wl_display_dispatch_pending(wl) < 0) die("wayland connection lost");
        if (pfd[2].revents) {
            char junk[4096];
            if (read(ev, junk, sizeof junk) <= 0) pfd[2].fd = -1;
            int h = covered();
            if (h != hidden) {
                hidden = h;
                timerfd_settime(tfd, 0, hidden ? &stop : &its, NULL);
                fprintf(stderr, hidden ? "covered: stopped\n" : "visible: running\n");
            }
        }
        uint64_t ticks;
        if (pfd[1].revents & POLLIN && read(tfd, &ticks, 8) == 8) {
            if (waiting) skipped++;
            else {
                waiting = 1;
                wl_callback_add_listener(wl_surface_frame(surf), &cb_l, NULL);
                draw(t, 0);
                eglSwapBuffers(dpy, es);
                t += 1 / fps;           // a hidden wallpaper resumes where it stopped
                frames++;
            }
        }
        if (now() - report > 5) {
            fprintf(stderr, "%.1f fps drawn, %d ticks skipped\n", frames / (now() - report), skipped);
            report = now(); frames = skipped = 0;
        }
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 3 && !strcmp(argv[1], "render")) return offscreen(argc, argv);
    if (argc > 1 && !strcmp(argv[1], "bench")) return offscreen(argc, argv);
    if (argc > 1 && !strcmp(argv[1], "run")) return run(argc > 2 ? atof(argv[2]) : 30, argc > 3 ? atof(argv[3]) : 0);
    die("usage: terrain-waves render PREFIX T... | bench | run [FPS] [SECONDS]");
}
