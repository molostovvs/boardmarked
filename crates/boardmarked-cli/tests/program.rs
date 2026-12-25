//! Runs the program itself, with a home directory of its own and stand-ins for the daemon.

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
        home.write("system/scenes/terrain/scene.toml", "name = \"Terrain\"\nengine = \"terrain\"\n");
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

    /// A `boardmarkedd` that finds every scene good and draws one red pixel.
    fn with_renderer(self) -> Self {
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
            .env("BOARDMARKED_DATA", self.0.join("system"))
            .env_remove("SHADERTOY_KEY");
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

#[test]
fn an_import_measures_the_scene_and_shows_it() {
    let home = Home::new("cli_import").with_renderer();
    home.write("Slow Glow.frag", "void mainImage(out vec4 c, in vec2 p) { c = vec4(1.0); }\n");
    let (output, text) = home.run(&["import", "Slow Glow.frag", "--use"]);
    assert!(output.status.success() && text.contains("9.50 ms"), "{text}");
    let scene = fs::read_to_string(home.0.join("data/boardmarked/scenes/slow-glow/scene.toml")).unwrap();
    assert!(scene.contains("scale = 0.5\n") && !scene.contains("license"), "{scene}");
    let (_, text) = home.run(&["list"]);
    assert!(text.contains("slow-glow  Slow Glow  (yours, license: unknown)"), "{text}");
    assert_eq!(home.config(), "scene = \"slow-glow\"\n");
    let (_, text) = home.run(&["check", "slow-glow"]);
    assert!(!text.contains("set scenes.slow-glow.scale"), "{text}");
    home.write("data/boardmarked/scenes/slow-glow/scene.toml", &scene.replace("scale = 0.5\n", ""));
    let (_, text) = home.run(&["check", "slow-glow"]);
    assert!(text.contains("set scenes.slow-glow.scale 0.5"), "{text}");
}

#[test]
fn an_import_of_a_known_shader_only_shows_it() {
    let home = Home::new("cli_import_again").with_renderer();
    let shader = json!({ "info": { "id": "XsXXDn", "name": "Glow" }, "renderpass": [{ "type": "image", "inputs": [],
        "code": "void mainImage(out vec4 c, in vec2 p) { c = vec4(1.0); }" }] });
    home.write("glow.json", &shader.to_string());
    let (_, text) = home.run(&["import", "glow.json"]);
    assert!(text.contains("license: CC BY-NC-SA 3.0"), "{text}");
    home.write("data/boardmarked/scenes/glow/image.frag", "// mine");
    let link = "https://www.shadertoy.com/view/XsXXDn";
    let (output, text) = home.run(&["import", link, "--use"]);
    assert!(output.status.success() && text.contains("already imported"), "{text}");
    assert_eq!(home.config(), "scene = \"glow\"\n");
    let answers = mcp(&home, &[call("import_shader", json!({ "source": "glow.json" }))]);
    assert!(answers[1]["content"][0]["text"].as_str().unwrap().contains("\"existing\":true"), "{}", answers[1]);
    let code = || fs::read_to_string(home.0.join("data/boardmarked/scenes/glow/image.frag")).unwrap();
    assert_eq!(code(), "// mine");
    let (output, _) = home.run(&["import", "glow.json", "--replace"]);
    assert!(output.status.success() && code().contains("mainImage"));
}

#[test]
fn a_link_without_a_key_leads_to_the_bookmark() {
    let home = Home::new("cli_link");
    let (output, text) = home.run(&["import", "https://www.shadertoy.com/view/XsXXDn"]);
    assert!(output.status.code() == Some(1) && text.contains("import --bookmarklet"), "{text}");
    let (output, _) = home.run(&["import", "--bookmarklet"]);
    let address = String::from_utf8(output.stdout).unwrap();
    assert!(address.starts_with("javascript:(async%20()") && address.trim_end().lines().count() == 1, "{address}");
}

/// Sends the requests one after another and returns the results, or the errors, in the same order.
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

fn call(tool: &str, arguments: Value) -> (&'static str, Value) {
    ("tools/call", json!({ "name": tool, "arguments": arguments }))
}

#[test]
fn an_agent_can_make_a_scene_look_at_it_and_show_it() {
    let home = Home::new("mcp_scene").with_renderer();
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
    let expected =
        "change_settings check_scene control import_shader list_scenes preview show_scene status write_scene";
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
    let home = Home::new("mcp_refused").with_renderer();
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
