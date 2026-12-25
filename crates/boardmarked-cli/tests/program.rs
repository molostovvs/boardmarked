use std::io::{BufRead, BufReader, Write};
use std::os::unix::fs::PermissionsExt;
use std::os::unix::net::UnixListener;
use std::path::{Path, PathBuf};
use std::process::{Command, Output, Stdio};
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
check) echo '{"ok": true, "gpu_ms": 9.5, "vram_mb": 2.0, "compile_ms": 80, "scale": 0.5, "errors": [], "warnings": []}' ;;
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
    let daemon = thread::spawn(move || {
        let (mut stream, _) = listener.accept().unwrap();
        let mut request = String::new();
        BufReader::new(&stream).read_line(&mut request).unwrap();
        let output = json!({ "name": "DP-1", "width": 1920, "height": 1080, "refresh": 60.0, "scene": null,
            "state": "running", "fps": null, "scale": null, "gpu_ms": null, "error": "terrain: no such file" });
        let status = json!({ "version": "0", "pid": 1, "config": "", "error": null, "outputs": [output] });
        writeln!(stream, "{status}").unwrap();
        request
    });
    let (output, text) = home.run(&["use", "terrain"]);
    assert_eq!((output.status.code(), text.as_str()), (Some(1), "error: DP-1: terrain: no such file\n"));
    assert_eq!(daemon.join().unwrap(), "reload\n");
    assert_eq!(home.config(), "scene = \"terrain\"\n");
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
