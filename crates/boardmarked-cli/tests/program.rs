use std::io::{BufRead, BufReader, Write};
use std::os::unix::fs::PermissionsExt;
use std::os::unix::net::UnixListener;
use std::path::{Path, PathBuf};
use std::process::{Command, Output, Stdio};
use std::sync::mpsc::{self, Receiver};
use std::{env, fs, thread};

use serde_json::{Value, json};

struct Home(PathBuf);

impl Home {
    fn new(test: &str) -> Self {
        let root = Path::new(env!("CARGO_TARGET_TMPDIR")).join(test);
        let _ = fs::remove_dir_all(&root);
        let home = Home(root);
        home.write("system/scenes/terrain/scene.toml", "name = \"Terrain\"\nfrag = \"image.frag\"\n");
        fs::create_dir_all(home.0.join("run")).unwrap();
        fs::create_dir_all(home.0.join("bin")).unwrap();
        home
    }

    fn write(&self, path: &str, content: &str) {
        let path = self.0.join(path);
        fs::create_dir_all(path.parent().unwrap()).unwrap();
        fs::write(path, content).unwrap();
    }

    fn config(&self) -> String {
        fs::read_to_string(self.0.join("config/boardmarked/config.toml")).unwrap_or_default()
    }

    fn with_daemon_that_draws_one_red_pixel(self) -> Self {
        let script = r#"#!/bin/sh
case $1 in
check) echo '{"ok": true, "width": 3440, "height": 1440, "device": "GPU '"$*"'", "gpu_ms": 9.5, "vram_mb": 2.0, "compile_ms": 80,
    "scale": 0.5, "mean": 11.2, "peak": 64, "darkest": 3, "dark": 0.98, "dim": 0.99, "bright": 0.01, "errors": [], "warnings": []}' ;;
render) for time; do :; done; printf 'P6\n1 1\n255\n\377\000\000' > "$3-$time.ppm" ;;
esac
"#;
        self.write("bin/boardmarkedd", script);
        fs::set_permissions(self.0.join("bin/boardmarkedd"), PermissionsExt::from_mode(0o755)).unwrap();
        self
    }

    fn command(&self, args: &[&str]) -> Command {
        let mut command = Command::new(env!("CARGO_BIN_EXE_boardmarked"));
        let path = format!("{}:{}", self.0.join("bin").display(), env::var("PATH").unwrap());
        command
            .args(args)
            .current_dir(&self.0)
            .env("PATH", path)
            .env("XDG_CONFIG_HOME", self.0.join("config"))
            .env("XDG_DATA_HOME", self.0.join("data"))
            .env("XDG_RUNTIME_DIR", self.0.join("run"))
            .env("BOARDMARKED_DATA", self.0.join("system"));
        command
    }

    fn run(&self, args: &[&str]) -> (Output, String) {
        let output = self.command(args).output().unwrap();
        let text = format!("{}{}", String::from_utf8_lossy(&output.stdout), String::from_utf8_lossy(&output.stderr));
        (output, text)
    }
}

impl Drop for Home {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.0);
    }
}

#[test]
fn a_change_is_saved_without_a_daemon() {
    let home = Home::new("cli_no_daemon");
    let (output, text) = home.run(&["set", "outputs.DP-1.fps", "60"]);
    assert!(output.status.success() && text.contains("not running"), "{text}");
    assert_eq!(home.config(), "[outputs.DP-1]\nfps = 60\n");
    let (output, text) = home.run(&["set", "fps", "fast"]);
    assert_eq!((output.status.code(), text.as_str()), (Some(1), "error: fps: use a number from 0 to 240\n"));
    let (output, _) = home.run(&["status"]);
    assert_eq!(output.status.code(), Some(1));
}

#[test]
fn a_relative_xdg_directory_is_ignored() {
    let home = Home::new("cli_relative_xdg");
    let mut command = home.command(&["set", "fps", "20"]);
    let output = command.env("XDG_CONFIG_HOME", "relative").env("HOME", &home.0).output().unwrap();
    assert!(output.status.success());
    assert_eq!(fs::read_to_string(home.0.join(".config/boardmarked/config.toml")).unwrap(), "fps = 20\n");
}

#[test]
fn a_change_reports_what_the_daemon_says() {
    let home = Home::new("cli_daemon");
    let listener = UnixListener::bind(home.0.join("run/boardmarked.sock")).unwrap();
    let requests = answer_always(listener, None, Some("terrain: no such file"));
    let (output, text) = home.run(&["use", "terrain"]);
    assert_eq!((output.status.code(), text.as_str()), (Some(1), "error: DP-1: terrain: no such file\n"));
    assert_eq!(home.config(), "scene = \"terrain\"\n");
    assert_eq!(requests.recv().unwrap(), "status\n", "the daemon sees the new file by itself");

    home.run(&["use", "terrain"]);
    assert_eq!(requests.recv().unwrap(), "reload\n", "the same file again means: try again");
}

#[test]
fn a_scene_by_path_is_on_the_screen_as_soon_as_the_daemon_says_so() {
    let home = Home::new("cli_by_path");
    home.write("work/pulse/scene.toml", "frag = \"image.frag\"\n");
    let path = home.0.join("work/pulse").canonicalize().unwrap();
    let listener = UnixListener::bind(home.0.join("run/boardmarked.sock")).unwrap();
    let requests = answer_always(listener, path.to_str(), None);
    let (output, text) = home.run(&["use", "./work/pulse"]);
    assert!(output.status.success(), "{text}");
    assert_eq!(requests.try_iter().collect::<Vec<_>>(), ["status\n"]);
}

fn answer_always(listener: UnixListener, scene: Option<&str>, error: Option<&str>) -> Receiver<String> {
    let output = json!({ "name": "DP-1", "width": 1920, "height": 1080, "refresh": 60.0, "scene": scene,
        "state": "covered", "fps": null, "scale": null, "gpu_ms": null, "error": error });
    let status =
        json!({ "version": "0", "pid": 1, "config": "", "error": null, "theme": "light", "outputs": [output] });
    let (sender, requests) = mpsc::channel();
    thread::spawn(move || {
        for stream in listener.incoming() {
            let mut stream = stream.unwrap();
            let mut request = String::new();
            BufReader::new(&stream).read_line(&mut request).unwrap();
            let _ = sender.send(request);
            writeln!(stream, "{status}").unwrap();
        }
    });
    requests
}

fn mcp(home: &Home, requests: &[(&str, Value)]) -> Vec<Value> {
    let mut server = home.command(&["mcp"]).stdin(Stdio::piped()).stdout(Stdio::piped()).spawn().unwrap();
    let mut input = server.stdin.take().unwrap();
    let mut lines = BufReader::new(server.stdout.take().unwrap()).lines();
    let mut ask = |id: usize, method: &str, params: &Value| {
        writeln!(input, "{}", json!({ "jsonrpc": "2.0", "id": id, "method": method, "params": params })).unwrap();
        let answer: Value = serde_json::from_str(&lines.next().unwrap().unwrap()).unwrap();
        if id == 0 {
            writeln!(input, "{}", json!({ "jsonrpc": "2.0", "method": "notifications/initialized" })).unwrap();
        }
        assert_eq!(answer["id"], id);
        answer.get("result").unwrap_or(&answer["error"]).clone()
    };
    let hello = json!({ "protocolVersion": "2025-06-18", "capabilities": {},
        "clientInfo": { "name": "test", "version": "0" } });
    let mut answers = vec![ask(0, "initialize", &hello)];
    answers.extend(requests.iter().enumerate().map(|(i, (method, params))| ask(i + 1, method, params)));
    drop(input);
    assert!(server.wait().unwrap().success());
    answers
}

#[test]
fn a_preview_can_show_two_scenes_at_several_times() {
    let home = Home::new("cli_grid").with_daemon_that_draws_one_red_pixel();
    home.run(&["new", "glow"]);
    let (output, text) =
        home.run(&["preview", "glow", "--compare", "terrain", "--at", "1", "--at", "2.5", "--at", "3", "-o", "x.png"]);
    assert!(output.status.success(), "{text}");
    let png = fs::read(home.0.join("x.png")).unwrap();
    let side = |at: usize| u32::from_be_bytes(png[at..at + 4].try_into().unwrap());
    let (pixel, line) = (1, 4);
    assert_eq!((side(16), side(20)), (2 * pixel + line, 3 * pixel + 2 * line));
    let (output, text) = home.run(&["preview", "glow", "--compare", "no-such-scene"]);
    assert!(output.status.code() == Some(1) && text.contains("no scene"), "{text}");
}

#[test]
fn the_guide_has_the_skill_and_the_format() {
    let home = Home::new("cli_guide");
    let (_, text) = home.run(&["guide"]);
    assert!(text.starts_with("# ") && text.contains("## The loop") && text.contains("## scene.toml"), "{text}");
    let answers = mcp(&home, &[call("guide", json!({}))]);
    assert_eq!(answers[1]["content"][0]["text"], text);
    assert!(answers[0]["instructions"].as_str().unwrap().contains("call guide"));
}

#[test]
fn a_scene_without_a_license_says_so() {
    let home = Home::new("cli_license");
    home.run(&["new", "glow"]);
    let (_, text) = home.run(&["list"]);
    assert!(text.contains("glow     Glow  (yours, license: unknown)"), "{text}");
    let (_, text) = home.run(&["show", "glow"]);
    assert!(text.contains("license: unknown"), "{text}");
}

#[test]
fn the_text_of_a_scene_cannot_control_the_terminal() {
    let home = Home::new("cli_control");
    home.write(
        "data/boardmarked/scenes/loud/scene.toml",
        "frag = \"image.frag\"\ndescription = \"\\u001b]0;title\\u0007 calm\"\n",
    );
    let (_, text) = home.run(&["list"]);
    assert!(text.contains("\u{fffd}]0;title\u{fffd} calm"), "{text:?}");
}

fn call(tool: &str, arguments: Value) -> (&'static str, Value) {
    ("tools/call", json!({ "name": tool, "arguments": arguments }))
}

#[test]
fn an_agent_can_make_a_scene_look_at_it_and_show_it() {
    let home = Home::new("mcp_scene").with_daemon_that_draws_one_red_pixel();
    let files = json!({ "scene.toml": "name = \"Glow\"\nfrag = \"image.frag\"\n[params.size]\ntype = \"float\"\ndefault = 0.5\nmin = 0.0\nmax = 1.0\n",
        "image.frag": "void mainImage(out vec4 c, in vec2 p) { c = vec4(param_size); }\n" });
    let answers = mcp(
        &home,
        &[
            ("tools/list", json!({})),
            call("write_scene", json!({ "scene": "glow", "files": files })),
            call("preview", json!({ "scene": "glow", "params": { "size": 1 } })),
            call("change_settings", json!({ "set": { "scene": "glow", "scenes.glow.params.size": 0.25 } })),
            call("show_scene", json!({ "scene": "glow", "files": true })),
        ],
    );
    assert!(answers[0]["instructions"].as_str().unwrap().contains("wallpaper"));
    let tools: Vec<_> = answers[1]["tools"].as_array().unwrap().iter().map(|t| t["name"].as_str().unwrap()).collect();
    let expected = "change_settings check_scene control guide list_scenes preview show_scene status write_scene";
    assert_eq!(tools.join(" "), expected);
    let text = |i: usize| answers[i]["content"][0]["text"].as_str().unwrap();
    assert!(text(2).contains("\"gpu_ms\":9.5"), "{}", text(2));
    let picture = &answers[3]["content"][0];
    assert_eq!((picture["type"].as_str(), picture["mimeType"].as_str()), (Some("image"), Some("image/png")));
    assert!(picture["data"].as_str().unwrap().starts_with("iVBORw0KGgo"));
    assert_eq!(answers[3]["content"][1]["text"], "in the dark theme");
    assert!(text(4).contains("\"saved\":true"), "{}", text(4));
    assert_eq!(home.config(), "scene = \"glow\"\n\n[scenes.glow.params]\nsize = 0.25\n");
    let shown: Value = serde_json::from_str(text(5)).unwrap();
    assert_eq!(shown["settings"]["params"]["size"], 0.25);
    assert_eq!(shown["files"]["image.frag"], files["image.frag"]);
}

#[test]
fn an_agent_changes_all_settings_or_none_and_only_scene_files() {
    let home = Home::new("mcp_refused").with_daemon_that_draws_one_red_pixel();
    let answers = mcp(
        &home,
        &[
            call("change_settings", json!({ "set": { "fps": 20, "pause": "always" } })),
            call("write_scene", json!({ "scene": "../x", "files": { "scene.toml": "" } })),
            call("write_scene", json!({ "scene": "x", "files": { "../../x.frag": "", "scene.toml": "" } })),
            call("preview", json!({ "scene": "../../x" })),
        ],
    );
    for (answer, word) in answers[1..].iter().zip(["fullscreen", "not a scene id", "not a file", "not a scene id"]) {
        assert_eq!(answer["isError"], true);
        let text = answer["content"][0]["text"].as_str().unwrap();
        assert!(text.contains(word), "{text}");
    }
    assert_eq!(home.config(), "");
    assert!(!home.0.join("data").exists());
}

#[test]
fn a_negative_number_is_a_value() {
    let home = Home::new("cli_negative");
    home.write(
        "data/boardmarked/scenes/tilted/scene.toml",
        "frag = \"image.frag\"\n[params.tilt]\ntype = \"float\"\ndefault = 0.0\n",
    );
    let (output, text) = home.run(&["set", "scenes.tilted.params.tilt", "-0.5"]);
    assert!(output.status.success(), "{text}");
    assert_eq!(home.config(), "[scenes.tilted.params]\ntilt = -0.5\n");
}

#[test]
fn a_check_says_what_it_measured() {
    let home = Home::new("cli_check").with_daemon_that_draws_one_red_pixel();
    home.write(
        "data/boardmarked/scenes/many/scene.toml",
        "frag = \"image.frag\"\nfps = 20\n[params.count]\ntype = \"int\"\ndefault = 3\nmax = 9\n",
    );
    let (output, text) = home.run(&["check", "many", "--param", "count=9", "--at", "7"]);
    assert!(output.status.success(), "{text}");
    assert!(text.contains("9.50 ms of GPU time per frame at 3440x1440 on GPU check"), "{text}");
    assert!(text.contains("--at 7 --param count=9") && text.contains("19.0 % of the GPU at 20 fps"), "{text}");
    assert!(text.contains("mean 11, peak 64 of 255, 98 % of the picture is below a quarter"), "{text}");
    assert!(text.contains("works in the dark theme") && text.contains("--theme dark"), "{text}");
    assert!(!text.contains("boardmarked set"), "{text}");
    let (output, text) = home.run(&["check", "many", "--param", "count=10"]);
    assert!(!output.status.success() && text.contains("to 9"), "{text}");
    let (_, text) = home.run(&["check", "terrain"]);
    assert!(text.contains("boardmarked set scenes.terrain.scale 0.5"), "{text}");
}

#[test]
fn an_agent_sees_no_file_from_outside_of_the_scene() {
    let home = Home::new("mcp_links");
    let scene = home.0.join("data/boardmarked/scenes/unpacked");
    home.write("secret", "key");
    home.write("data/boardmarked/scenes/unpacked/scene.toml", "frag = \"parts/image.frag\"\n");
    home.write("data/boardmarked/scenes/unpacked/parts/image.frag", "shader");
    std::os::unix::fs::symlink(home.0.join("secret"), scene.join("notes.glsl")).unwrap();
    std::os::unix::fs::symlink("parts/image.frag", scene.join("same.frag")).unwrap();
    let answers = mcp(&home, &[call("show_scene", json!({ "scene": "unpacked", "files": true }))]);
    let shown: Value = serde_json::from_str(answers[1]["content"][0]["text"].as_str().unwrap()).unwrap();
    assert_eq!(shown["files"]["notes.glsl"], Value::Null);
    assert_eq!(shown["files"]["same.frag"], "shader");
    assert_eq!(shown["files"]["parts/image.frag"], "shader");
}

const SCENE_FOR_BOTH_THEMES: &str = "frag = \"image.frag\"\n[params.ink]\ntype = \"color\"\ndefault = \"#ffffff\"\n\
    light = \"#000000\"\n[params.count]\ntype = \"int\"\ndefault = 3\nmax = 9\n";

#[test]
fn a_picture_and_a_check_have_the_theme_of_the_desktop_or_the_one_asked_for() {
    let home = Home::new("cli_theme").with_daemon_that_draws_one_red_pixel();
    home.write("data/boardmarked/scenes/both/scene.toml", SCENE_FOR_BOTH_THEMES);
    let listener = UnixListener::bind(home.0.join("run/boardmarked.sock")).unwrap();
    let _requests = answer_always(listener, None, None);
    let (output, text) = home.run(&["check", "both", "--param", "ink=#123456"]);
    assert!(output.status.success() && text.contains("works in the light theme"), "{text}");
    assert!(
        text.contains("--theme light") && text.contains("darkest 3 of 255, 1 % of the picture is above three"),
        "{text}"
    );
    let (_, text) = home.run(&["check", "both", "--theme", "dark", "--speed", "16", "--json"]);
    let check: Value = serde_json::from_str(&text).unwrap();
    assert!(check["device"].as_str().unwrap().contains("--speed 16"), "{check}");
    assert_eq!((check["theme"].as_str(), check["gpu_ms"].as_f64()), (Some("dark"), Some(9.5)));
    let (_, text) = home.run(&["preview", "both"]);
    assert!(text.contains("1 picture of 1920x1080 in the light theme"), "{text}");
    let (output, text) = home.run(&["preview", "both", "--theme", "blue"]);
    assert!(output.status.code() == Some(2) && text.contains("dark, light"), "{text}");
}

#[test]
fn a_parameter_with_two_values_shows_both_and_each_can_be_set() {
    let home = Home::new("cli_two_values");
    home.write("data/boardmarked/scenes/both/scene.toml", SCENE_FOR_BOTH_THEMES);
    let (output, text) = home.run(&["set", "scenes.both.light_params.ink", "#222222"]);
    assert!(output.status.success(), "{text}");
    let (_, text) = home.run(&["show", "both"]);
    assert!(text.contains("scenes.both.params.ink = \"#ffffff\"  # a color, in the dark theme"), "{text}");
    assert!(text.contains("scenes.both.light_params.ink = \"#222222\"  # a color, in the light theme"), "{text}");
    assert!(text.contains("scenes.both.params.count = 3  # a whole number\n"), "{text}");
    let (output, text) = home.run(&["set", "scenes.both.light_params.count", "4"]);
    assert!(output.status.code() == Some(1) && text.contains("use scenes.both.params.count"), "{text}");
}

#[test]
fn an_agent_sees_and_changes_both_themes() {
    let home = Home::new("mcp_themes").with_daemon_that_draws_one_red_pixel();
    home.write("data/boardmarked/scenes/both/scene.toml", SCENE_FOR_BOTH_THEMES);
    let changes = json!({ "theme": "light", "scenes.both.speed": 16, "scenes.both.light_params.ink": "#333333" });
    let answers = mcp(
        &home,
        &[
            call("change_settings", json!({ "set": changes })),
            call("show_scene", json!({ "scene": "both" })),
            call("check_scene", json!({ "scene": "both", "theme": "light", "speed": 4 })),
            call("preview", json!({ "scene": "both", "theme": "light", "params": { "ink": "#444444" } })),
        ],
    );
    let text = |i: usize, part: usize| answers[i]["content"][part]["text"].as_str().unwrap();
    assert!(text(1, 0).contains("\"saved\":true"), "{}", text(1, 0));
    let shown: Value = serde_json::from_str(text(2, 0)).unwrap();
    assert_eq!(shown["settings"]["light_params"], json!({ "ink": "#333333" }));
    assert_eq!(
        (&shown["scene"]["params"][0]["light"], &shown["scene"]["params"][1]["light"]),
        (&json!("#000000"), &Value::Null)
    );
    let check: Value = serde_json::from_str(text(3, 0)).unwrap();
    assert_eq!(check["theme"], "light");
    assert!(check["device"].as_str().unwrap().contains("--theme light --speed 4"), "{check}");
    assert_eq!(text(4, 1), "in the light theme");
}
