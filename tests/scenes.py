#!/usr/bin/env python3
import concurrent.futures, functools, json, os, re, shutil, struct, subprocess, sys, tempfile, time, unittest, zlib

DAEMON = os.path.abspath(sys.argv.pop(1))
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GLSLC = shutil.which("glslc")
SOFTWARE = "lvp" in os.environ.get("VK_DRIVER_FILES", "")
IMAGE = 'frag = "image.frag"\n'
GRAY = "void mainImage(out vec4 o, in vec2 f) { o = vec4(f.x / iResolution.x); }\n"


def png(rows_from_top):
    chunk = lambda kind, data: struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    raw = b"".join(b"\0" + bytes(v for pixel in row for v in pixel) for row in rows_from_top)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", len(rows_from_top[0]), len(rows_from_top), 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


@functools.cache
def has_gpu():
    out = subprocess.run([DAEMON, "check", f"{ROOT}/scenes/contours", "--size", "16x16"], capture_output=True, text=True).stdout
    return "no Vulkan driver" not in out and "no device with" not in out


class Scenes(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.mkdtemp(prefix="boardmarked-test-")
        self.addCleanup(shutil.rmtree, self.dir)
        self.env = {"PATH": os.environ["PATH"], "HOME": self.dir, "XDG_DATA_HOME": f"{self.dir}/data", "XDG_CACHE_HOME": f"{self.dir}/cache",
                    "BOARDMARKED_DATA": f"{self.dir}/shipped"}
        for name in ("VK_INSTANCE_LAYERS", "VK_LAYER_PATH", "VK_DRIVER_FILES", "VK_ICD_FILENAMES", "XDG_RUNTIME_DIR", "LP_NUM_THREADS", "ASAN_OPTIONS", "UBSAN_OPTIONS"):
            if name in os.environ:
                self.env[name] = os.environ[name]

    def scene(self, toml, **files):
        path = f"{self.dir}/data/boardmarked/scenes/test"
        os.makedirs(path, exist_ok=True)
        for name, text in {"scene_toml": toml, **files}.items():
            with open(f"{path}/{'.'.join(name.rsplit('_', 1))}", "wb") as f:
                f.write(text if isinstance(text, bytes) else text.encode())
        return path

    def run_daemon(self, *args):
        return subprocess.run([DAEMON, *args], env=self.env, capture_output=True, text=True, timeout=100)

    def check(self, *args):
        return json.loads(self.run_daemon("check", "test", *args).stdout)

    def errors(self, toml, **files):
        self.scene(toml, **files)
        return [f"{e['file']}:{e['line']}: {e['message']}" for e in self.check()["errors"]]

    def need_gpu(self):
        if not has_gpu():
            self.skipTest("no Vulkan 1.3 device")

    def pixels(self, *args, times=("0",), size=(16, 8)):
        self.need_gpu()
        out = self.run_daemon("render", "test", f"{self.dir}/out", "--size", "%dx%d" % size, *args, *times)
        self.assertEqual((out.returncode, out.stderr), (0, ""), out.stdout)
        frames = []
        for t in times:
            with open(f"{self.dir}/out-{t}.ppm", "rb") as f:
                w, h = map(int, f.readline().split()[1:3])
                frames.append(lambda x, y_from_top, d=f.read(), w=w: tuple(d[(y_from_top * w + x) * 3:][:3]))
        return frames if len(times) > 1 else frames[0]

    def draw(self, body, toml=IMAGE, args=(), **more):
        files = {k: more.pop(k) for k in list(more) if "_" in k}
        self.scene(toml, image_frag="void mainImage(out vec4 o, in vec2 f) { %s }" % body, **files)
        return self.pixels(*args, **more)

    def test_example_of_the_document_is_valid(self):
        with open(f"{ROOT}/docs/scenes.md") as f:
            text = f.read()
        blocks = re.findall(r"```toml\n(.*?)```", text, re.S)
        example = next(b for b in blocks if 'name = "Orbits"' in b) + next(b for b in blocks if "vert =" in b).replace("instances = 2000", 'instances = "count"')
        empty = "void main() {}"
        self.scene(example, **{"common_glsl": "", "buffer-a_frag": GRAY, "image_frag": GRAY, "noise_png": "", "lines_vert": empty, "lines_frag": empty})
        out = self.run_daemon("compile", "test", f"{self.dir}/x")
        self.assertEqual((out.returncode, out.stderr), (0, ""))

    def test_mistakes_in_scene_toml(self):
        one = "[[pass]]\n" + IMAGE
        shapes = one + 'vert = "image.frag"\n'
        for toml, message in [
            ("sceen = 1\n" + IMAGE, '1: unknown key "sceen"'),
            ("\n\nname = 3\n" + IMAGE, "3: name must be a string"),
            ("name = [\n", None),
            (IMAGE + IMAGE, "2: duplicate key"),
            ("fps = 1000\n" + IMAGE, "1: fps must be a number from 0 to 240"),
            ("scale = 0\n" + IMAGE, "1: scale must be a number from 0.1 to 1"),
            ('name = "x"\n', "1: the scene has no frag and no [[pass]]"),
            ('frag = "gone.frag"\n', '1: there is no file "gone.frag"'),
            ('frag = "../test/image.frag"\n', '1: "../test/image.frag" must be a file inside of the scene directory'),
            ('frag = "/etc/passwd"\n', '1: "/etc/passwd" must be a file inside of the scene directory'),
            (IMAGE + '[params.n]\ntype = "int"\ndefault = 5\nmax = 4\n', "4: default must be a number from -16777216 to 4"),
            (IMAGE + '[params.n]\ntype = "int"\ndefault = 0.5\n', "4: an int needs whole numbers"),
            (IMAGE + '[params.n]\ntype = "color"\ndefault = "red"\n', '4: default must be a color as "#7aa2f7"'),
            (IMAGE + '[params.n]\ntype = "bool"\ndefault = true\nmin = 1\n', "5: a bool has no min and max"),
            (IMAGE + '[params.n]\ntype = "bool"\ndefault = true\nlight = 1\n', "5: light must be true or false"),
            (IMAGE + '[params.n]\ntype = "color"\ndefault = "#000000"\nlight = "red"\n', '5: light must be a color as "#7aa2f7"'),
            (IMAGE + '[params.n]\ntype = "int"\ndefault = 4\nlight = 5\nmax = 4\n', "5: light must be a number from -16777216 to 4"),
            (IMAGE + '[params.n]\ntype = "int"\ndefault = 4\nlight = 0.5\n', "5: an int needs whole numbers"),
            (IMAGE + '[params.n]\ndefault = 1\n', "2: params.n has no type"),
            (IMAGE + '[params.N]\ntype = "bool"\n', '2: the parameter name "N" must have at most 31 lowercase letters, digits and single "_"'),
            (one + 'target = "e"\n', '3: target must be one of "a", "b", "c", "d"'),
            (one + 'target = "a"\n', "1: no pass draws to the screen: leave out the target of the last one"),
            (one + "scale = 0.5\n", "3: format, scale and still are for passes that draw to a buffer; the scale of the whole scene is a key at the top"),
            (one + 'channels = ["b"]\n', '3: no pass draws to buffer "b"'),
            (one + 'channels = ["", "", "", "", ""]\n', "3: channels must be a list of at most 4"),
            (one + 'channels = [{ source = "", filter = "soft" }]\n', '3: filter must be one of "linear", "nearest", "mipmap"'),
            (one + "vertices = 3\n", "3: vertices needs a pass with vert"),
            (one + 'cull = "back"\n', "3: cull needs a pass with vert"),
            (shapes + 'vertices = 4\ncull = "all"\n', '5: cull must be one of "none", "back", "front"'),
            (one + 'target = "a"\n' + one + one + 'target = "a"\n', "6: passes with the same target must follow each other"),
            (one + 'target = "a"\n' + one + 'target = "a"\nscale = 0.5\n' + one, "4: passes with the same target must have the same format, scale and still"),
            (one + 'still = true\n', "3: format, scale and still are for passes that draw to a buffer; the scale of the whole scene is a key at the top"),
            (one + 'target = "a"\nstill = 1\n' + one, "4: still must be true or false"),
            (one + 'target = "a"\n' + one + 'target = "b"\nstill = true\nchannels = ["a"]\n' + one, '8: buffer "a" changes in every frame, and a still pass cannot read it'),
            (one + 'target = "a"\nstill = true\nchannels = ["a"]\n' + one, '5: only later passes can read the still buffer "a"'),
            (shapes, "1: a pass with vert needs vertices"),
            (shapes + "vertices = 0\n", "4: vertices must be a whole number from 1 to 1048576"),
            (shapes + "vertices = 1000000\ninstances = 1000\n", "1: more than 1048576 vertices"),
            (shapes + 'vertices = 4\ninstances = "n"\n', '5: there is no int parameter "n"'),
            (shapes + 'vertices = 4\ninstances = "n"\n[params.n]\ntype = "int"\ndefault = 4\nmin = 0\n',
             '5: the parameter "n" needs a min of at least 0, and its max times the vertices may not exceed 1048576'),
        ]:
            with self.subTest(toml):
                errors = self.errors(toml, image_frag=GRAY)
                self.assertEqual(len(errors), 1)
                if message:
                    self.assertEqual(errors[0], "test/scene.toml:" + message)

    def test_scene_names(self):
        path = self.scene(IMAGE, image_frag=GRAY)
        os.makedirs(f"{self.dir}/shipped/scenes")
        shutil.copytree(path, f"{self.dir}/shipped/scenes/other")
        shutil.copytree(path, f"{self.dir}/shipped/scenes/Test")
        for name, ok in (("test", True), ("other", True), (path, True), (path + "/", True), ("gone", False), ("Test", False), ("../test", False), ("", False)):
            with self.subTest(name):
                self.assertEqual(self.run_daemon("compile", name, f"{self.dir}/x").returncode == 0, ok)

    def test_own_scene_wins_over_the_shipped_one(self):
        shutil.copytree(self.scene(IMAGE, image_frag="broken"), f"{self.dir}/shipped/scenes/test")
        self.scene(IMAGE, image_frag=GRAY)
        self.assertEqual(self.run_daemon("compile", "test", f"{self.dir}/x").returncode, 0)

    def test_error_lines_are_those_of_the_author(self):
        toml = IMAGE + 'common = "common.glsl"\n'
        good = {"common_glsl": '#version 460\n#include "noise.glsl"\nfloat two() { return 2.0; }\n', "noise_glsl": "float one() { return 1.0; }\n"}
        for changed, expected in [
            ({"image_frag": "\n\nvoid mainImage(out vec4 o, in vec2 f) {\n o = vec4(foo);\n o.x = bar();\n}\n"},
             ["test/image.frag:4: 'foo' : undeclared identifier", "test/image.frag:5: 'bar' : no matching overloaded function found"]),
            ({"common_glsl": good["common_glsl"] + "\nfloat x = y;\n"}, ["test/common.glsl:5: 'y' : undeclared identifier"]),
            ({"noise_glsl": "\nfloat x = y;\n"}, ["test/noise.glsl:2: 'y' : undeclared identifier"]),
            ({"common_glsl": '\n#include "gone.glsl"\n'}, ['test/common.glsl:2: there is no file "gone.glsl"']),
            ({"common_glsl": '#include "../test/noise.glsl"\n'}, ["test/common.glsl:1: an include must be a file inside of the scene directory"]),
            ({"noise_glsl": '#include "noise.glsl"\n'}, ["test/noise.glsl:1: too many files include each other"]),
            ({"common_glsl": "\n#include <noise.glsl>\n"}, ['test/common.glsl:2: write an include as #include "file.glsl"']),
            ({"noise_glsl": "\n" * (3 << 20), "common_glsl": '#include "noise.glsl"\n' * 2},
             ["test/noise.glsl:None: the shader is larger than 4 MiB with all files that it includes"]),
        ]:
            with self.subTest(expected):
                self.need_gpu()
                errors = self.errors(toml, **{**good, "image_frag": GRAY, **changed})
                self.assertEqual(errors[:len(expected)], expected)

    def test_character_that_is_not_ascii(self):
        self.need_gpu()
        self.assertRegex(self.errors(IMAGE, image_frag="\nvoid mainImage(out vec4 o, in vec2 f) { o = vec4(1.0 \u2212 0.5); }\n")[0], "^test/image.frag:2: .*\ufffd")

    def test_files_that_never_end_are_not_read(self):
        self.need_gpu()
        path = self.scene(IMAGE, image_frag='#include "part.glsl"\n' + GRAY)
        os.mkfifo(f"{path}/part.glsl")
        self.assertEqual(self.check()["errors"][0]["message"], "cannot read the file, or it is larger than 4 MiB")
        os.remove(f"{path}/scene.toml")
        os.mkfifo(f"{path}/scene.toml")
        self.assertRegex(self.check()["errors"][0]["message"], "cannot read .*/scene.toml, or it is larger than 1 MiB$")

    def test_no_way_to_include_a_file_outside_of_the_scene(self):
        self.need_gpu()
        outside = f"{self.dir}/outside.glsl"
        with open(outside, "w") as f:
            f.write("const float secret = 1.0;\n")
        for include in ("#include/**/", "/**/#include ", "#/* */include ", "#/*\n*/include ", "#inc\\\nlude ", "#inc\\\r\nlude ", "#/\\\n*x*\\\n/include ",
                        "#/*" + "x" * 5000 + "*/include ", "#pragma \"/*\"\n #\tinclude/**/", "\\\n#include "):
            with self.subTest(include[:40]):
                errors = self.errors(IMAGE, image_frag=f'{include}"{outside}"\nvoid mainImage(out vec4 o, in vec2 f) {{ o = vec4(secret); }}\n')
                self.assertTrue(errors)
                self.assertTrue(errors[0].startswith("test/image.frag:"), errors[0])

    def test_include_in_a_comment_does_nothing(self):
        at = self.draw("o = vec4(1, 0, 0, 1); // use #include \"gone.glsl\" /* or #include */\n // #include \"gone.glsl\"\n")
        self.assertEqual(at(5, 5), (255, 0, 0))

    def test_shader_that_glslc_cannot_finish(self):
        self.need_gpu()
        macros = "#define A0 1.0 + 1.0\n" + "".join(f"#define A{i} A{i - 1} + A{i - 1}\n" for i in range(1, 41))
        self.assertRegex(self.errors(IMAGE, image_frag=macros + "void mainImage(out vec4 o, in vec2 f) { o = vec4(A40); }")[0],
                         "^test/image.frag:None: .* needs more than 512 MiB to compile: look for macros that contain each other$")
        self.scene(IMAGE, image_frag=GRAY)
        for what_glslc_does, message in (("kill -XCPU $$", "glslc was stopped, because this shader takes more than 10 s to compile"),
                                         ("exec sleep 1000", "glslc was stopped, because this shader takes more than 10 s to compile"),
                                         ("kill -SEGV $$", "glslc crashed on this shader: Segmentation fault")):
            with self.subTest(what_glslc_does):
                self.fake_glslc(what_glslc_does)
                self.assertEqual(self.check()["errors"], [{"file": "test/image.frag", "line": None, "message": message}])

    def fake_glslc(self, text='exec "%s" "$@"' % GLSLC):
        os.makedirs(f"{self.dir}/bin", exist_ok=True)
        with open(f"{self.dir}/bin/glslc", "w") as f:
            f.write(f'#!/bin/sh\necho start >> "{self.dir}/starts"\n{text}\n')
        os.chmod(f"{self.dir}/bin/glslc", 0o755)
        self.env["PATH"] = f"{self.dir}/bin:/usr/bin:/bin"

    def glslc_starts_since_last_call(self):
        try:
            with open(f"{self.dir}/starts") as f:
                n = len(f.readlines())
            os.remove(f"{self.dir}/starts")
            return n
        except FileNotFoundError:
            return 0

    def test_cache(self):
        self.need_gpu()
        two = '[[pass]]\ntarget = "a"\nfrag = "a.frag"\n[[pass]]\n' + IMAGE
        files = {"a_frag": '#include "noise.glsl"\n' + GRAY, "image_frag": GRAY, "noise_glsl": "// 1\n"}
        self.fake_glslc()
        for why, change, expected in [
            ("nothing is cached", lambda: self.scene(two, **files), 2),
            ("everything is cached", lambda: None, 0),
            ("an include changed", lambda: self.scene(two, **{**files, "noise_glsl": "// 2\n"}), 1),
            ("a parameter came", lambda: self.scene(two + '[params.x]\ntype = "bool"\ndefault = true\n', **files), 2),
            ("the first text came back", lambda: self.scene(two, **files), 0),
            ("another compiler", lambda: os.utime(f"{self.dir}/bin/glslc", (1, 1)), 2),
        ]:
            with self.subTest(why):
                change()
                self.pixels()
                self.assertEqual(self.glslc_starts_since_last_call(), expected)

    def test_at_most_four_compilers_run_at_once(self):
        self.need_gpu()
        shaders = 9
        files = {f"p{i}_frag": GRAY + f"// {i}\n" for i in range(shaders)}
        self.scene("".join(f'[[pass]]\nfrag = "p{i}.frag"\nblend = "add"\n' for i in range(shaders)), **files)
        self.fake_glslc('sleep 0.1; "%s" "$@"; result=$?; echo end >> "%s/starts"; exit $result' % (GLSLC, self.dir))
        self.pixels()
        running, most = 0, 0
        with open(f"{self.dir}/starts") as f:
            for line in f:
                running += 1 if line == "start\n" else -1
                most = max(most, running)
        self.assertEqual((running, most), (0, 4))

    def test_cache_ignores_a_damaged_file(self):
        self.need_gpu()
        self.scene(IMAGE, image_frag=GRAY)
        self.fake_glslc()
        self.pixels()
        for damage in (b"", b"\0" * 400):
            for f in os.listdir(f"{self.dir}/cache/boardmarked"):
                with open(f"{self.dir}/cache/boardmarked/{f}", "wb") as out:
                    out.write(damage)
            self.glslc_starts_since_last_call()
            self.assertEqual(self.pixels()(8, 0)[0], 135)
            self.assertEqual(self.glslc_starts_since_last_call(), 1)

    def test_cache_has_a_bound(self):
        self.need_gpu()
        cache = f"{self.dir}/cache/boardmarked"
        os.makedirs(cache)
        for i in range(40):
            with open(f"{cache}/{i}.spv", "wb") as f:
                f.truncate(1 << 20)
            os.utime(f"{cache}/{i}.spv", (i + 1, i + 1))
        self.scene(IMAGE, image_frag=GRAY)
        self.pixels()
        left = sorted(os.listdir(cache))
        self.assertLessEqual(sum(os.path.getsize(f"{cache}/{f}") for f in left), 32 << 20)
        self.assertIn("39.spv", left)
        self.assertNotIn("0.spv", left)
        self.assertEqual(len(left), 32)

    def test_cache_leaves_files_of_others_alone(self):
        self.need_gpu()
        cache = f"{self.dir}/cache/boardmarked"
        os.makedirs(cache)
        for name in ("picture.png", "boardmarkedd.log", "old.spv", "new-abandoned"):
            with open(f"{cache}/{name}", "wb") as f:
                f.truncate(33 << 20)
            os.utime(f"{cache}/{name}", (1, 1))
        self.scene(IMAGE, image_frag=GRAY)
        self.pixels()
        left = os.listdir(cache)
        self.assertEqual({"picture.png", "boardmarkedd.log"}, {f for f in left if not re.fullmatch("[0-9a-f]{32}\\.spv", f)})
        self.assertEqual(len(left), 3)

    GLSLC_IS_MISSING = [{"file": "test/image.frag", "line": None, "message":
        "the program glslc is missing. Install the package shaderc (Arch, openSUSE) or glslc (Debian, Ubuntu, Fedora)"}]

    def test_shipped_scene_needs_no_glslc(self):
        self.need_gpu()
        path = f"{self.dir}/shipped/scenes/test"
        shutil.move(self.scene(IMAGE, image_frag=GRAY), path)
        self.assertEqual(self.run_daemon("compile", "test", f"{path}/shaders.bin").returncode, 0)
        self.env["PATH"] = "/nowhere"
        for name in ("test", path):
            out = self.run_daemon("render", name, f"{self.dir}/out", "--size", "16x8", "0")
            self.assertEqual((out.returncode, out.stderr), (0, ""))
        with open(f"{path}/image.frag", "a") as f:
            f.write("// changed\n")
        self.assertEqual(self.check()["errors"], self.GLSLC_IS_MISSING)

    def test_compiled_shaders_of_an_unknown_author_are_not_used(self):
        self.need_gpu()
        path = self.scene(IMAGE, image_frag=GRAY)
        self.assertEqual(self.run_daemon("compile", "test", f"{path}/shaders.bin").returncode, 0)
        self.env["PATH"] = "/nowhere"
        self.assertEqual(self.check()["errors"], self.GLSLC_IS_MISSING)
        shutil.copytree(path, f"{self.dir}/shipped/scenes/test")
        self.assertEqual(self.check()["errors"], self.GLSLC_IS_MISSING)

    def test_coordinates_start_at_the_bottom_left(self):
        for body in ("o = vec4(floor(f) / 255.0, 0, 1);", "o = vec4(floor(gl_FragCoord.xy) / 255.0, 0, 1);"):
            at = self.draw(body)
            self.assertEqual([at(0, 7), at(3, 7), at(3, 0)], [(0, 0, 0), (3, 0, 0), (3, 7, 0)])

    def test_derivatives(self):
        self.assertEqual(self.draw("o = vec4(dFdx(f.x), dFdy(f.y), -dFdy(f.y), 1);")(5, 5), (255, 255, 0))

    def test_numbers_that_are_not_colors(self):
        self.assertEqual(self.draw("float z = iTime; o = vec4(z / z, 1.0 / z, -1.0 / z, 0);")(5, 5), (0, 255, 0))

    def test_everything_starts_at_zero(self):
        self.assertEqual(self.draw("o.x += 1.0;")(5, 5), (255, 0, 0))
        self.assertEqual(self.draw("float i, sum; vec3 v; for (; i < 3.0; i++) sum += 0.2; o = vec4(sum, v.x, float(iFrame), 1);")(5, 5), (153, 0, 0))

    def test_loops_run_as_written(self):
        at = self.draw("""
            float a, b, c; int i, n;
            for (int i = 0; i < 5; i++) a += float(i);
            for (float s = 0.0; s <= 1.0; s += 0.25) a += 1.0;
            for (int i = 10; i >= 0; i--) { if (i == 3) continue; a += 1.0; }
            for (i = 0; i < 7; i++) if (i == 4) break;
            a += float(i);
            for (int i = 0; i < 5; i++) { b += 1.0; if (n++ < 3) i--; }
            for (int k = 0; k < 300; k++) for (int m = 0; m < 3; m++) c += 0.1;
            o = vec4(a, b, c + 0.01, 255) / 255.0;""")
        self.assertEqual(at(5, 5), (10 + 5 + 10 + 4, 5 + 3, 90))

    ENDLESS_LOOPS = ("while (true)", "for (int i = 0; i < 9; i -= 1)", "for (int i = 0; i < 5; i++, i--)",
                     "for (int i = 0; i < 5; i++) for (int k = 0; k < 2000000000; k++)",
                     "for (int i = 0; i < 2147483647; i += 1000000000)",
                     " ".join(f"for (int {i} = 0; {i} < 64; {i}++)" for i in "abcde"))

    def test_every_loop_ends(self):
        for loop in self.ENDLESS_LOOPS:
            with self.subTest(loop):
                at = self.draw("float n; %s n += 1.0; o = vec4(n > 60000.0 && n < 66000.0, 0, 0, 1);" % loop)
                self.assertEqual(at(5, 5), (255, 0, 0))
        self.scene(IMAGE, image_frag="float f() { for (;;) {} return 0.0; }\nvoid mainImage(out vec4 o, in vec2 p) { o = vec4(1, f(), 0, 1); for (;;) {} }")
        self.assertEqual(self.pixels()(5, 5), (255, 0, 0))

    def test_no_way_to_change_the_loop_counter(self):
        for reset in ("bm_loops = 0u;", "JOIN(bm_lo, ops) = 0u;", "float bm_loops = 0.0; bm_loops += n;"):
            with self.subTest(reset):
                self.scene(IMAGE, image_frag="#define JOIN(a, b) a##b\nvoid mainImage(out vec4 o, in vec2 f) {"
                                             " float n; while (true) { n += 1.0; %s } o = vec4(n > 60000.0 && n < 66000.0, 0, 0, 1); }" % reset)
                self.assertEqual(self.pixels()(5, 5), (255, 0, 0))

    def test_no_way_to_write_instructions_of_spirv(self):
        self.need_gpu()
        by_name, all_of_them = "GL_EXT_spirv_intrinsics", "#extension all, name the extension that the shader needs"
        for line, refused in (("#extension GL_EXT_spirv_intrinsics : enable", "the extension " + by_name), ("#ext\\\nension GL_EXT_spirv_\\\nintrinsics : require", "the extension " + by_name),
                              ("#extension all : warn", all_of_them), ("# /* a\n */ ext\\\nension/**/a\\\r\nll : enable", all_of_them),
                              ('#define A "/*"\n#extension all : warn\n#define B "*/"', all_of_them), ("#extension" + " " * 2000 + "all : warn", all_of_them)):
            with self.subTest(line):
                errors = self.errors(IMAGE, image_frag=line + "\nspirv_instruction(id = 63) void copy(spirv_by_reference uint to, spirv_by_reference uint from);\n"
                                                       "uint a, b;\nvoid mainImage(out vec4 o, in vec2 f) { copy(a, b); o = vec4(a); }")
                self.assertEqual(errors, ["test/image.frag:None: scenes cannot use " + refused])

    def test_no_optional_features_of_graphics_cards(self):
        self.need_gpu()
        self.assertEqual(self.errors(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(double(f.x)); }"),
                         ["test/image.frag:None: this shader needs an optional feature of graphics cards that scenes cannot use (capability 10 of SPIR-V)"])

    TOO_LARGE = "^test/image.frag:None: the graphics driver may need too much time and memory for this shader: it has more than 65536 instructions"

    def test_shader_that_would_fill_the_memory(self):
        self.need_gpu()
        def each_calls_the_one_before_twice(levels):
            return ("float f0(float x) { return sin(x); }\n" + "".join(f"float f{i}(float x) {{ return f{i - 1}(x + {i}.0) + f{i - 1}(x * 1.5); }}\n" for i in range(1, levels + 1))
                    + f"void mainImage(out vec4 o, in vec2 f) {{ o = vec4(f{levels}(f.x)); }}")
        self.assertRegex(self.errors(IMAGE, image_frag=each_calls_the_one_before_twice(30))[0], self.TOO_LARGE)
        self.scene(IMAGE, image_frag=each_calls_the_one_before_twice(6))
        self.pixels()
        for array in ("float a[100000000]; a[int(f.x)] = f.y; o = vec4(a[int(f.y)]);", "struct S { mat4 m[64]; }; struct T { S s[64]; }; T t; t.s[int(f.x)].m[0][0].x = f.y; o = t.s[int(f.y)].m[0][0];"):
            with self.subTest(array):
                self.assertRegex(self.errors(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { %s }" % array)[0], self.TOO_LARGE)

    def points(self, most, body):
        self.scene('[[pass]]\nvert = "p.vert"\nfrag = "p.frag"\ntopology = "points"\nvertices = 1\ninstances = "count"\n'
                   f'[params.count]\ntype = "int"\ndefault = 1\nmin = 1\nmax = {most}\n',
                   p_vert="layout(location = 0) out vec4 c;\nvoid main() { float n = 0.0; %s c = vec4(n / 65536.0); gl_Position = vec4(-1.0 + 5.0 / 16.0, 1.0 - 5.0 / 8.0, 0, 1); }" % body,
                   p_frag="layout(location = 0) in vec4 c;\nlayout(location = 0) out vec4 o;\nvoid main() { o = c; }")

    def test_loops_of_many_vertices_end_earlier(self):
        self.points(1, "while (true) n += 1.0;")
        self.assertGreaterEqual(self.pixels()(2, 2)[0], 250)
        self.points(1048576, "while (true) n += 1.0;")
        self.assertLess(self.pixels()(2, 2)[0], 12)

    def test_long_shader_for_many_vertices(self):
        self.need_gpu()
        self.points(1048576, "".join(f"n = n * {i}.5 + {i}.0;" for i in range(6000)))
        self.assertRegex(self.check()["errors"][0]["message"], "^this shader is too long for 1048576 vertices: they would need [0-9]+ billion instructions, and at most 17 billion are allowed$")

    def test_names_that_only_vulkan_reserves(self):
        at = self.draw("float sampler = 1.0, buffer = 0.2, sample = 0.4; vec3 input = vec3(sampler, buffer, sample), output = input; o = vec4(output, 1);")
        self.assertEqual(at(5, 5), (255, 51, 102))
        at = self.draw("o = texture2D(iChannel0, f) + vec4(1, 0, 0, 1);")
        self.assertEqual(at(5, 5), (255, 0, 0))

    def test_macros_of_the_author(self):
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(1, 0, 0, 1); }\n#define mix(a) a\n#define isnan 1\n#define c 2\n#define dot(a) a\n")
        self.assertEqual(self.pixels()(5, 5), (255, 0, 0))

    def test_no_cube_maps(self):
        self.need_gpu()
        why = "Channels are sampler2D: cube maps and 3D textures are not supported"
        for line in ("texture(iChannel0, vec3(1))", "textureLod(iChannel1, vec3(1), 0.0)", "texelFetch(iChannel2, ivec3(1), 0)", "sky(iChannel0)"):
            with self.subTest(line):
                sky = "vec4 sky(samplerCube s) { return texture(s, vec3(1)); }" if "sky" in line else ""
                errors = self.errors(IMAGE, image_frag=sky + "\nvoid mainImage(out vec4 o, in vec2 f) {\n    o = %s; }" % line)
                self.assertRegex(errors[0], "^test/image.frag:3: .*" + why)
        errors = self.errors(IMAGE, image_frag="float f(vec2 p) { return p.x; }\nvoid mainImage(out vec4 o, in vec2 p) { o = vec4(f(1.0)); }")
        self.assertNotIn(why, errors[0])

    def test_time(self):
        at = self.draw("o = vec4(iTime, iTimeDelta * 10.0, iFrameRate, 255) / 255.0;", toml="fps = 5\nloop = 10\n" + IMAGE, times=("23",))
        self.assertEqual(at(0, 0), (3, 2, 5))
        self.assertEqual(self.draw("o = iMouse + vec4(0, 1, 0, 1);")(0, 0), (0, 255, 0))

    def test_speed(self):
        show = "o = vec4(iTime * 10.0, iTimeDelta * 10.0, 0, 255) / 255.0;"
        self.assertEqual([self.draw(show, toml="fps = 5\n" + IMAGE, args=("--speed", speed), times=("8",))(0, 0) for speed in ("16", "0")], [(80, 32, 0), (80, 0, 0)])
        self.scene(self.COUNTER % "rgba32f", a_frag=self.ADD, image_frag=self.SHOW)
        self.assertEqual([self.pixels("--speed", speed, times=("4",))(3, 3)[0] for speed in ("1", "2", "16")], [41, 21, 4])
        self.assertEqual(self.run_daemon("render", "test", f"{self.dir}/x", "--speed", "17", "0").stderr, "--speed goes from 0 to 16\n")

    def test_check_finds_what_appears_within_a_frame_at_a_high_speed(self):
        self.need_gpu()
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { %s if (inside) o += 0.3 * smoothstep(7200.0, 7200.4, iTime) * smoothstep(7300.0, 7250.0, iTime); }" % self.SMALL_PART)
        self.assertEqual(self.check("--size", "64x64")["warnings"], [])
        warnings = self.check("--size", "64x64", "--speed", "16")["warnings"]
        self.assertEqual(len(warnings), 1)
        self.assertRegex(warnings[0], "^the picture jumps between two frames, at iTime = 720[01]")

    def test_neighbours_agree_about_the_noise_of_a_shared_cell(self):
        for name, hash in (("sine", "return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);"),
                           ("Hoskins", "vec3 q = fract(vec3(p.xyx) * 0.1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z);"),
                           ("two dots", "p = vec2(dot(p, vec2(127.1, 311.7)), dot(p, vec2(269.5, 183.3))); return fract(sin(p.x + p.y) * 43758.5453);")):
            with self.subTest(name):
                self.scene('[[pass]]\ntarget = "a"\nformat = "rgba32f"\nfrag = "a.frag"\n[[pass]]\nfrag = "image.frag"\nchannels = ["a"]\n',
                           a_frag="float h(vec2 p) { %s }\nvoid mainImage(out vec4 o, in vec2 f) { vec2 i = floor(f - vec2(50, 30) + iTime);"
                                  " o = vec4(h(i), h(i + vec2(1, 0)), h(i + vec2(0, 1)), 1); }" % hash,
                           image_frag="void mainImage(out vec4 o, in vec2 f) { ivec2 p = ivec2(f); vec4 a = texelFetch(iChannel0, p, 0);"
                                      " o = vec4(p.x < 127 && a.y != texelFetch(iChannel0, p + ivec2(1, 0), 0).x,"
                                      " p.y < 63 && a.z != texelFetch(iChannel0, p + ivec2(0, 1), 0).x, 0, 1); }")
                at = self.pixels(times=("1000",), size=(128, 64))
                self.assertEqual(sum(any(at(x, y)) for y in range(64) for x in range(128)), 0)

    COUNTER = ('fps = 10\n[[pass]]\ntarget = "a"\nformat = "%s"\nfrag = "a.frag"\nchannels = ["a"]\n'
               '[[pass]]\nfrag = "image.frag"\nchannels = [{ source = "a", filter = "nearest" }]\n')
    ADD = "void mainImage(out vec4 o, in vec2 f) { o = texelFetch(iChannel0, ivec2(f), 0) + vec4(1, iFrame, 0, 0) / 255.0; }"
    SHOW = "void mainImage(out vec4 o, in vec2 f) { o = texture(iChannel0, f / iResolution.xy); }"

    def test_feedback(self):
        for kind in ("rgba8", "rgba16f", "rgba32f"):
            with self.subTest(kind):
                self.scene(self.COUNTER % kind, a_frag=self.ADD, image_frag=self.SHOW)
                first, later = self.pixels(times=("0", "1"))
                self.assertEqual((first(3, 3), later(3, 3)), ((1, 0, 0), (11, 55, 0)))

    def test_buffer_that_a_later_pass_draws(self):
        self.scene('fps = 10\n[[pass]]\nfrag = "image.frag"\nchannels = ["a"]\n[[pass]]\ntarget = "a"\nfrag = "a.frag"\n',
                   a_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(iFrame + 1) / 255.0; }", image_frag=self.SHOW)
        first, later = self.pixels(times=("0", "1"))
        self.assertEqual((first(3, 3), later(3, 3)), ((0, 0, 0), (10, 10, 10)))

    def test_still_pass_is_drawn_once_for_all_frames(self):
        self.scene('fps = 10\n[[pass]]\ntarget = "a"\nstill = true\nfrag = "a.frag"\n[[pass]]\nfrag = "image.frag"\nchannels = ["a"]\n',
                   a_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(iFrame + 1) / 255.0; }",
                   image_frag="void mainImage(out vec4 o, in vec2 f) { o = texelFetch(iChannel0, ivec2(f), 0); o.g = float(iFrame) / 255.0; }")
        self.assertEqual([at(3, 3) for at in self.pixels(times=("0", "1", "2"))], [(1, 0, 1), (1, 1, 1), (1, 2, 1)])

    def test_buffer_orientation_and_scale(self):
        self.scene('[[pass]]\ntarget = "a"\nfrag = "a.frag"\nscale = 0.5\n[[pass]]\nfrag = "image.frag"\nchannels = [{ source = "a", filter = "nearest" }]\n',
                   a_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(floor(f), iResolution.x, 255) / 255.0; }", image_frag=self.SHOW)
        at = self.pixels()
        self.assertEqual([at(0, 7), at(15, 7), at(15, 0)], [(0, 0, 8), (7, 0, 8), (7, 3, 8)])

    def test_mipmap_of_a_buffer(self):
        self.scene('[[pass]]\ntarget = "a"\nfrag = "a.frag"\n[[pass]]\nfrag = "image.frag"\nchannels = [{ source = "a", filter = "mipmap" }]\n',
                   a_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(step(f.x, 8.0)); }",
                   image_frag="void mainImage(out vec4 o, in vec2 f) { o = textureLod(iChannel0, vec2(0.5), 9.0); }")
        self.assertIn(self.pixels()(3, 3)[0], (127, 128))

    def test_picture(self):
        red, green, blue, white = (255, 0, 0), (0, 255, 0), (0, 0, 255), (255, 255, 255)
        at = self.draw("o = f.x < 8.0 ? texture(iChannel0, f / vec2(8, 8)) : vec4(iChannelResolution[0].xy / 255.0, 0, 1);",
                       toml='[[pass]]\nfrag = "image.frag"\nchannels = [{ source = "p.png", filter = "nearest" }]\n', p_png=png([[red, green], [blue, white]]))
        self.assertEqual([at(0, 0), at(7, 0), at(0, 7), at(7, 7), at(9, 0)], [red, green, blue, white, (2, 2, 0)])
        errors = self.errors('[[pass]]\nfrag = "image.frag"\nchannels = ["p.png"]\n', p_png=png([[red]])[:50], image_frag=self.SHOW)
        self.assertRegex(errors[0], "^test/p.png:None: cannot read this image: ")

    def test_images_that_need_too_much_memory(self):
        self.need_gpu()
        claims = lambda w, h: png([[(255, 0, 0)]]).replace(struct.pack(">II", 1, 1), struct.pack(">II", w, h))
        toml = '[[pass]]\nfrag = "image.frag"\nchannels = ["p.png", "q.png"]\n'
        both = "void mainImage(out vec4 o, in vec2 f) { o = texture(iChannel0, f) + texture(iChannel1, f); }"
        for size, message in (((20000, 2), "cannot read this image: a side has more than 8192 pixels"),
                              ((8192, 8192), "the images of a scene can have at most 256 MiB, with 4 bytes for each pixel, and this one with 8192x8192 pixels is too much")):
            with self.subTest(size):
                self.assertEqual(self.errors(toml, p_png=png([[(255, 0, 0)]]), q_png=claims(*size), image_frag=both), ["test/q.png:None: " + message])
        with open(f"{self.dir}/data/boardmarked/scenes/test/p.png", "wb") as f:
            f.truncate((64 << 20) + 1)
        self.assertEqual(self.check()["errors"][0]["message"], "the image file is larger than 64 MiB")

    BAR_AT_THE_TOP_LEFT = """layout(location = 0) out vec3 tone;
void main() {
    gl_Position = vec4(gl_VertexIndex & 1, gl_VertexIndex >> 1, 0, 1) - vec4(1, 0, 0, 0);
    tone = param_color * float(gl_InstanceIndex + 1);
}"""
    TONE = "layout(location = 0) in vec3 tone;\nlayout(location = 0) out vec4 o;\nvoid main() { o = vec4(tone, 0.5); }"
    PARAMS = '[params.color]\ntype = "color"\ndefault = "#0a0000"\n[params.count]\ntype = "int"\ndefault = 2\nmin = 0\nmax = 5\n'

    def bars(self, blend, target=""):
        return (f'[[pass]]\n{target}vert = "bar.vert"\nfrag = "bar.frag"\nvertices = 4\ninstances = "count"\nblend = "{blend}"\n'
                + ('[[pass]]\nfrag = "image.frag"\nchannels = ["a"]\n' if "target" in target else ""))

    def test_geometry(self):
        for target in ("", 'target = "a"\n'):
            for blend, tone in (("none", 20), ("add", 30), ("alpha", 12), ("over", 25)):
                with self.subTest(target=target, blend=blend):
                    self.scene(self.bars(blend, target) + self.PARAMS, bar_vert=self.BAR_AT_THE_TOP_LEFT, bar_frag=self.TONE, image_frag=self.SHOW)
                    at = self.pixels()
                    self.assertLessEqual(abs(at(2, 1)[0] - tone), 1)
                    self.assertEqual([at(2, 1)[1], at(2, 6), at(12, 1)], [0, (0, 0, 0), (0, 0, 0)])

    def test_cull_back_keeps_the_triangles_that_go_counterclockwise_on_the_screen(self):
        counterclockwise = self.BAR_AT_THE_TOP_LEFT
        clockwise = counterclockwise.replace("gl_VertexIndex & 1, gl_VertexIndex >> 1", "gl_VertexIndex >> 1, gl_VertexIndex & 1")
        for target in ("", 'target = "a"\n'):
            for vert, cull, tone in ((counterclockwise, "back", 20), (counterclockwise, "front", 0), (clockwise, "back", 0), (clockwise, "front", 20),
                                     (clockwise, "none", 20)):
                with self.subTest(target=target, clockwise=vert == clockwise, cull=cull):
                    self.scene(self.bars("none", f'{target}cull = "{cull}"\n') + self.PARAMS, bar_vert=vert, bar_frag=self.TONE, image_frag=self.SHOW)
                    self.assertLessEqual(abs(self.pixels()(2, 1)[0] - tone), 1)

    def test_passes_add_up_on_the_screen(self):
        self.scene('[[pass]]\nfrag = "image.frag"\n' + self.bars("add") + self.PARAMS, bar_vert=self.BAR_AT_THE_TOP_LEFT, bar_frag=self.TONE,
                   image_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(0, 1, 0, 1); }")
        at = self.pixels()
        self.assertEqual((at(2, 1), at(12, 6)), ((30, 255, 0), (0, 255, 0)))

    def test_parameters(self):
        self.scene(self.bars("add") + self.PARAMS, bar_vert=self.BAR_AT_THE_TOP_LEFT, bar_frag=self.TONE)
        self.assertEqual(self.pixels("--param", "color=#000102", "--param", "count=3")(2, 1), (0, 6, 12))
        self.assertEqual(self.pixels("--param", "count=0")(2, 1), (0, 0, 0))
        self.assertEqual(self.pixels("--param", "count=99")(2, 1), (150, 0, 0))
        self.assertEqual(self.draw("o = vec4(param_count / 255.0);", IMAGE + self.PARAMS)(0, 0), (2, 2, 2))

    THEMED = ('[params.color]\ntype = "color"\ndefault = "#0a0000"\nlight = "#000a00"\n'
              '[params.count]\ntype = "int"\ndefault = 2\nlight = 1\nmin = 0\nmax = 5\n')

    def test_parameters_have_a_value_for_each_theme(self):
        self.scene(self.bars("add") + self.THEMED, bar_vert=self.BAR_AT_THE_TOP_LEFT, bar_frag=self.TONE)
        light = ("--theme", "light")
        self.assertEqual(self.pixels()(2, 1), (30, 0, 0))
        self.assertEqual(self.pixels("--theme", "dark")(2, 1), (30, 0, 0))
        self.assertEqual(self.pixels(*light)(2, 1), (0, 10, 0))
        self.assertEqual(self.pixels("--param", "color=#000001", "--param", "count=3", *light)(2, 1), (0, 0, 6))
        self.assertEqual(self.pixels("--param", "count=3")(2, 1), (60, 0, 0))
        self.scene(IMAGE + self.PARAMS, image_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(param_color, iLight); o.y = iLight; }")
        self.assertEqual(self.pixels("--param", "color=#010203", *light)(0, 0), (1, 255, 3))
        self.assertEqual(self.pixels("--param", "color=#010203")(0, 0), (1, 0, 3))
        self.assertEqual(self.run_daemon("render", "test", f"{self.dir}/x", "--theme", "blue", "0").stderr, "--theme is dark or light\n")

    def test_points(self):
        self.scene('[[pass]]\nvert = "p.vert"\nfrag = "p.frag"\ntopology = "points"\nvertices = 1\n',
                   p_vert="void main() { gl_Position = vec4(-1.0 + 5.0 / 16.0, 1.0 - 5.0 / 8.0, 0, 1); }",
                   p_frag="layout(location = 0) out vec4 o;\nvoid main() { o = vec4(1); }")
        at = self.pixels()
        self.assertEqual([(x, y) for y in range(8) for x in range(16) if any(at(x, y))], [(2, 2)])

    def check_warns(self, body, warnings, *args):
        self.need_gpu()
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { %s }" % body)
        result = self.check("--size", "32x18" if SOFTWARE else "640x360", *args)
        self.assertEqual((result["ok"], result["warnings"], result["errors"]), (True, warnings, []))
        self.assertGreater(result["gpu_ms"], 0)
        self.assertNotEqual(result["device"], "")
        self.assertEqual([result["width"], result["height"], result["at"]], [32, 18, 10] if SOFTWARE else [640, 360, 10])
        return result

    TURN = "6.2831853 * iTime / 14400.0"

    def test_check_of_a_good_scene(self):
        result = self.check_warns(f"o = vec4(0.2 + 0.15 * sin(f.x + 2400.0 * {self.TURN}));", [])
        if not SOFTWARE:
            self.assertEqual(result["scale"], 1)

    def test_check_of_a_black_picture(self):
        self.check_warns("o = vec4(0);", ["the picture is black"])

    def test_check_of_one_color(self):
        self.check_warns("o = vec4(0.2);", ["the whole picture has one color"])

    def test_check_of_a_picture_that_does_not_move(self):
        self.check_warns("o = vec4(0.4 * f.x / iResolution.x);", ["the picture does not move"])

    def test_check_measures_brightness(self):
        bars = "float part = f.x / iResolution.x; o = vec4(part < 0.25 ? 200.0 : part < 0.5 ? 100.0 : 0.0) / 255.0;"
        result = self.check_warns(bars, ["the picture does not move"])
        self.assertEqual((result["mean"], result["peak"], result["dark"]), (75, 200, 0.5))
        result = self.check_warns("o = f.x < 0.5 * iResolution.x ? vec4(0, 1, 0, 1) : vec4(0);", ["the picture does not move"])
        self.assertEqual((result["mean"], result["peak"], result["dark"]), (91, 182, 0.5))

    def test_check_of_a_dark_picture(self):
        self.check_warns("o = vec4(f.x < 0.5 * iResolution.x ? 30.0 : 0.0) / 255.0;",
                         ["the picture does not move", "the picture is too dark to see: its brightest parts reach 30 of 255, and at least 40 is needed"])

    def test_check_of_a_bright_picture(self):
        self.check_warns("o = vec4(f.x < 0.75 * iResolution.x ? 0.6 : 0.0);", ["the picture does not move",
            "the picture is too bright behind text and icons: only 25 % of it is below a quarter of full brightness, and most of it should be"])

    def test_check_in_the_light_theme(self):
        def warns(share, inside, outside, *warnings):
            return self.check_warns(f"o = vec4(f.x < {share} * iResolution.x ? {inside}.0 : {outside}.0) / 255.0;", ["the picture does not move", *warnings], "--theme", "light")

        result = warns(0.0625, 30, 240)
        self.assertEqual((result["peak"], result["darkest"], result["dark"], result["dim"], result["bright"]), (240, 30, 0.062, 0.062, 0.938))
        warns(0.5, 201, 240, "the picture is too pale to see: its darkest parts are only 39 of 255 below its brightest ones, and at least 40 is needed")
        warns(0.25, 30, 240, "the picture is too dark behind black text: 25 % of it is below half of full brightness, and at most 10 % should be")
        warns(0.75, 150, 240, "the picture is too dark behind text and icons: only 25 % of it is above three quarters of full brightness, and most of it should be")

    def test_check_finds_a_dark_part_of_the_loop_in_the_light_theme(self):
        self.need_gpu()
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(0.88 + 0.1 * sin(f.x + 2400.0 * %s) - 0.8 * smoothstep(100.0, 0.0, abs(iTime - 4800.0))); }" % self.TURN)
        self.assertEqual(self.check("--size", "64x64", "--theme", "light")["warnings"],
                         ["at iTime = 4800.00 the picture is too dark behind black text: 100 % of it is below half of full brightness, and at most 10 % should be"])

    def test_check_at_a_time_with_a_parameter(self):
        self.need_gpu()
        self.scene(IMAGE + self.PARAMS, image_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(f.x < 1.0 ? 0.0 : iTime + float(param_count)) / 255.0; }")
        result = self.check("--size", "32x18", "--at", "50", "--param", "count=5")
        self.assertEqual((result["at"], result["peak"]), (50, 55))
        self.assertEqual(self.check("--param", "speed=5")["errors"][0]["message"], "--param speed=5: the scene has no such parameter")
        self.assertEqual(self.check("--param", "count=many")["errors"][0]["message"], "--param count=many: this value has the wrong type")
        self.assertEqual(self.run_daemon("check", "test", "--at", "soon").returncode, 1)

    SMALL_PART = "vec2 p = f / iResolution.xy; bool inside = p.x > 0.5 && p.y < 0.5; o = vec4(0.1 + 0.1 * sin(20.0 * p.x + 24.0 * %s));" % TURN

    def test_check_finds_a_jump_at_the_end_of_the_loop(self):
        self.need_gpu()
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { %s if (inside) o += 0.3 * iTime / 14400.0; }" % self.SMALL_PART)
        warnings = self.check("--size", "64x64")["warnings"]
        self.assertEqual(len(warnings), 1)
        self.assertRegex(warnings[0], "^the picture jumps at the end of the loop, when iTime goes from 14400 back to 0, most of all (62|88) % from the left and (62|88) % from the top$")

    def test_check_finds_a_jump_in_the_middle_of_the_loop(self):
        self.need_gpu()
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { %s if (inside && iTime >= 7200.0) o += 0.3 * (2.0 - iTime / 7200.0); }" % self.SMALL_PART)
        warnings = self.check("--size", "64x64")["warnings"]
        self.assertEqual(len(warnings), 1)
        self.assertRegex(warnings[0], "^the picture jumps between two frames, at iTime = 7200.00 most of all (62|88) % from the left and (62|88) % from the top$")

    def test_check_measures_the_costliest_moment_of_the_loop(self):
        self.need_gpu()
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { float x = f.x; if (abs(iTime - 7200.0) < 5.0) for (int i = 0; i < 2000; i++) x = sin(x) + 1.0;"
                                     " o = vec4(0.2 + 0.1 * sin(f.x) + 1e-9 * x); }")
        size = "32x18" if SOFTWARE else "3440x1440"
        costliest, usual = self.check("--size", size), self.check("--size", size, "--at", "10")
        self.assertEqual((costliest["at"], usual["at"]), (7200, 10))
        self.assertGreater(costliest["gpu_ms"], 3 * usual["gpu_ms"])

    def test_check_leaves_out_the_still_passes(self):
        self.need_gpu()
        os.renames(self.scene('[[pass]]\ntarget = "a"\nstill = true\nfrag = "a.frag"\n[[pass]]\nfrag = "image.frag"\nchannels = ["a"]\n', image_frag=self.SHOW,
                              a_frag="void mainImage(out vec4 o, in vec2 f) { float x = f.x; for (int i = 0; i < 60000; i++) x = sin(x) + 1.0; o = vec4(0.2 + 0.1 * sin(f.x) + 1e-9 * x); }"),
                   f"{self.dir}/shipped/scenes/test")
        self.assertLess(self.check("--size", "64x32" if SOFTWARE else "3440x1440", "--at", "0")["gpu_ms"], 20)

    def test_check_finds_a_bright_part_of_the_loop(self):
        self.need_gpu()
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { o = vec4(0.1 + 0.1 * sin(f.x + 2400.0 * %s) + smoothstep(100.0, 0.0, abs(iTime - 4800.0))); }" % self.TURN)
        self.assertEqual(self.check("--size", "64x64")["warnings"],
                         ["at iTime = 4800.00 the picture is too bright behind text and icons: only 0 % of it is below a quarter of full brightness, and most of it should be"])

    def check_fails(self, body, size, message):
        self.need_gpu()
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { %s }" % body)
        result = self.check("--size", size)
        self.assertFalse(result["ok"])
        self.assertRegex(result["errors"][0]["message"], message)

    def test_check_finds_a_loop_that_does_not_end(self):
        body = "float x = f.x; if (f.x < 0.5 * iResolution.x) while (x > 0.0) x += sin(x) + 2.0; o = vec4(x);"
        about_half = "4[6-9]|5[0-4]" if SOFTWARE else "49|50|51"
        self.check_fails(body, "32x16" if SOFTWARE else "3440x1440", f"^a loop does not end in ({about_half})\\.[0-9] % of the pixels$")

    def test_check_finds_a_slow_scene(self):
        self.check_fails("float x; for (int i = 0; i < 60000; i++) for (int k = 0; k < 60; k++) x += texture(iChannel0, f * x).x + sin(x + f.x); o = vec4(x);",
                         "32x16" if SOFTWARE else "3440x1440", "^(too slow|a loop)")

    def test_render_refuses_a_slow_scene(self):
        self.need_gpu()
        self.scene(IMAGE, image_frag="void mainImage(out vec4 o, in vec2 f) { float x; for (int i = 0; i < 60000; i++) x += texture(iChannel0, f * x).x + sin(x + f.x); o = vec4(x); }")
        out = self.run_daemon("render", "test", f"{self.dir}/out", "--size", "16384x16384", "0")
        self.assertEqual(out.returncode, 1)
        self.assertRegex(out.stderr, "^too slow: a frame at 16384x16384 would take about [0-9]+ ms$")
        self.assertEqual([f for f in os.listdir(self.dir) if f.startswith("out")], [])

    @unittest.skipUnless(SOFTWARE, "a real GPU draws this fast enough")
    def test_render_stops_a_slow_scene_that_needs_earlier_frames(self):
        self.need_gpu()
        self.scene('[[pass]]\ntarget = "a"\nfrag = "a.frag"\nchannels = ["a"]\n[[pass]]\nfrag = "image.frag"\nchannels = ["a"]\n', image_frag=self.SHOW,
                   a_frag="void mainImage(out vec4 o, in vec2 f) { float x; for (int i = 0; i < 60000; i++) x += sin(x + f.x); o = vec4(x) + texture(iChannel0, f); }")
        out = self.run_daemon("render", "test", f"{self.dir}/out", "--size", "64x32", "60")
        self.assertEqual(out.returncode, 1)
        self.assertRegex(out.stderr, "^too slow: a frame at 64x32 ")


def run_in_parallel(tests, workers):
    def run(test):
        result, began = unittest.TestResult(), time.monotonic()
        test.run(result)
        return test, result, time.monotonic() - began

    failed = False
    with concurrent.futures.ThreadPoolExecutor(workers) as pool:
        for test, result, seconds in pool.map(run, tests):
            print(f"{seconds:6.2f} s  {'ok' if result.wasSuccessful() else 'FAILED'}  {test.id()}{'  skipped: ' + result.skipped[0][1] if result.skipped else ''}")
            for where, trace in result.failures + result.errors:
                print(f"{where}\n{trace}")
            failed |= not result.wasSuccessful()
    return failed


if __name__ == "__main__":
    names = [f"{__name__}.Scenes.{name}" for name in sys.argv[1:]]
    suite = unittest.defaultTestLoader.loadTestsFromNames(names) if names else unittest.defaultTestLoader.loadTestsFromTestCase(Scenes)
    flat = [t for part in suite for t in (part if isinstance(part, unittest.TestSuite) else [part])]
    sys.exit(run_in_parallel(flat, min(16, 2 * os.cpu_count()) if SOFTWARE else 1))
