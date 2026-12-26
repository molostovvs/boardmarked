mod actions;
mod cli;
mod mcp;

use std::io::{self, Write};
use std::process::ExitCode;
use std::{fs, process};

use actions::Look;
use boardmarked::ipc::{self, Status};
use boardmarked::render::Check;
use boardmarked::scenes::{self, Param, ParamValue};
use boardmarked::{Config, Dirs, Error, Result, Scene, Theme, Value, files};
use clap::Parser;
use cli::{Cli, Command};
use serde::Serialize;

fn main() -> ExitCode {
    let command = Cli::parse().command;
    match run(&Dirs::from_env(), command) {
        Ok(code) => code,
        Err(error) => {
            print_error(&format!("error: {error}"));
            ExitCode::FAILURE
        }
    }
}

fn run(dirs: &Dirs, command: Command) -> Result<ExitCode> {
    match command {
        Command::Status(json) => {
            let status = ipc::request(dirs, "status")?;
            if json.json {
                print_json(&status);
                return Ok(ExitCode::SUCCESS);
            }
            return print_status(&status);
        }
        Command::List(json) => {
            let list = scenes::list(dirs);
            if json.json {
                print_json(&list);
                return Ok(ExitCode::SUCCESS);
            }
            let width = list.scenes.iter().map(|scene| scene.id.len()).max().unwrap_or(0);
            for scene in &list.scenes {
                let about = scene.description.as_ref().unwrap_or(&scene.name);
                let own = if scene.user { "yours, " } else { "" };
                let license = license(scene.license.as_deref());
                print(&format!("{:width$}  {about}  ({own}license: {license})\n", scene.id));
            }
            for broken in &list.broken {
                print_error(&format!("error: {}: {}", broken.id, broken.error));
            }
        }
        Command::Show { scene, json } => {
            let scene = find(dirs, &scene)?;
            let settings = Config::load(dirs)?.scene_settings(None, &scene);
            if json.json {
                print_json(&serde_json::json!({ "scene": scene, "settings": settings }));
                return Ok(ExitCode::SUCCESS);
            }
            print_scene(&scene, &settings);
        }
        Command::Use { scenes, output } => {
            let scenes = scenes.iter().map(|name| absolute_unless_id(name)).collect::<Result<Vec<_>>>()?;
            let value = match scenes.as_slice() {
                [one] => Value::from(one.clone()),
                many => Value::from_iter(many.iter().cloned()),
            };
            let key = match &output {
                Some(output) => format!("outputs.{}.scene", toml_key(output)),
                None => "scene".into(),
            };
            let status = actions::change(dirs, |config| config.set(&key, value))?;
            let code = report_change(status.as_ref());
            if let (None, Some(status)) = (output, &status) {
                let config = Config::load(dirs)?;
                for output in &status.outputs {
                    let own = format!("outputs.{}.scene", toml_key(&output.name));
                    if config.is_set(&own)? {
                        print_error(&format!(
                            "{} keeps the scene of its own; use --output {0} to change it",
                            output.name
                        ));
                    }
                }
            }
            return Ok(code);
        }
        Command::Set { key, value } => {
            let status = actions::change(dirs, |config| config.set(&key, value))?;
            return Ok(report_change(status.as_ref()));
        }
        Command::Unset { key } => {
            let mut was_set = false;
            let status = actions::change(dirs, |config| {
                was_set = config.unset(&key)?;
                Ok(())
            })?;
            if !was_set {
                print_error(&format!("{key} was not set"));
            }
            return Ok(report_change(status.as_ref()));
        }
        Command::Get { key: None, json } => {
            let config = Config::load(dirs)?;
            if json.json {
                print_json(&config.to_json());
                return Ok(ExitCode::SUCCESS);
            }
            print(&config.text());
        }
        Command::Get { key: Some(key), json } => {
            let config = Config::load(dirs)?;
            let value = config.get(&key)?;
            if json.json {
                let value = value.as_ref().map(boardmarked::config::to_json);
                print_json(&serde_json::json!({ "value": value, "set": config.is_set(&key)? }));
                return Ok(ExitCode::SUCCESS);
            }
            match value {
                Some(value) => print(&format!("{}\n", without_quotes(&value))),
                None => return Err(Error::new(format!("{key} is not set: each scene uses its own rate"))),
            }
        }
        Command::Next(output) => return control(dirs, "next", output.output),
        Command::Previous(output) => return control(dirs, "previous", output.output),
        Command::Pause => return control(dirs, "pause", None),
        Command::Resume => return control(dirs, "resume", None),
        Command::New { id, from } => {
            let from = from.map(|name| find(dirs, &name)).transpose()?;
            let scene = scenes::create(dirs, &id, from.as_ref())?;
            print(&format!("{}\n", scene.dir.display()));
            if let Some(from) = from {
                print_error(&format!(
                    "scene.toml still has the description, tags, author and license of {}. Change what is no longer true.",
                    from.id
                ));
            }
            print_error(&format!(
                "Edit its files, then run `boardmarked check {id}` and `boardmarked preview {id}`.\n\
                 `boardmarked use {id}` shows it; from then on the wallpaper follows every file you save."
            ));
        }
        Command::Check { scene, size, at, speed, param, theme, json } => {
            let scene = find(dirs, &scene)?;
            let look = Look { theme: theme.theme.map(Theme::from), speed, params: &values(param) };
            let check = actions::check(dirs, &scene, size, at, &look)?;
            if json.json {
                print_json(&check);
            } else {
                print_check(&scene, check.theme, &check.result);
                let current = Config::load(dirs)?.scene_settings(None, &scene).scale;
                let files_stay_as_they_are = scene.dir.starts_with(&dirs.system_scenes);
                if let Some(scale) = check.result.scale.filter(|scale| files_stay_as_they_are && *scale < current) {
                    print(&format!("make it cheaper: boardmarked set scenes.{}.scale {scale}\n", scene.id));
                }
            }
            return Ok(if check.result.ok { ExitCode::SUCCESS } else { ExitCode::FAILURE });
        }
        Command::Preview { scene, output, size, crop, at, speed, compare, param, theme } => {
            let scene = find(dirs, &scene)?;
            let other = compare.map(|name| find(dirs, &name)).transpose()?;
            let scenes: Vec<_> = std::iter::once(&scene).chain(&other).collect();
            let size = size.unwrap_or_else(|| {
                actions::size_of_each(actions::screen(dirs), scenes.len() * at.len(), crop.is_some())
            });
            let look = Look { theme: theme.theme.map(Theme::from), speed, params: &values(param) };
            let (theme, picture) = actions::preview(dirs, &scenes, size, crop, &at, &look)?;
            let output = output.unwrap_or_else(|| format!("{}.png", scene.id).into());
            files::write(&output, &picture)?;
            print(&format!("{}\n", output.display()));
            let (width, height) = crop.map_or(size, |part| (part.width, part.height));
            let pictures = scenes.len() * at.len();
            print_error(&format!(
                "{pictures} {} of {width}x{height} in the {theme} theme",
                if pictures == 1 { "picture" } else { "pictures" }
            ));
        }
        Command::Guide => print(&actions::guide()),
        Command::Mcp => mcp::serve(dirs.clone())?,
    }
    Ok(ExitCode::SUCCESS)
}

fn values(params: Vec<(String, String)>) -> Vec<(String, Value)> {
    params.into_iter().map(|(name, value)| (name, Value::from(value))).collect()
}

fn control(dirs: &Dirs, action: &str, output: Option<String>) -> Result<ExitCode> {
    let request = output.map(|output| format!("{action} {output}")).unwrap_or_else(|| action.into());
    print_status(&ipc::request(dirs, &request)?)
}

fn report_change(status: Option<&Status>) -> ExitCode {
    let Some(status) = status else {
        print_error("Saved. boardmarked is not running; start it with `boardmarkedd`.");
        return ExitCode::SUCCESS;
    };
    let errors = actions::errors(status);
    for error in &errors {
        print_error(&format!("error: {error}"));
    }
    if errors.is_empty() { ExitCode::SUCCESS } else { ExitCode::FAILURE }
}

fn find(dirs: &Dirs, name: &str) -> Result<Scene> {
    scenes::find(dirs, &absolute_unless_id(name)?)
}

fn absolute_unless_id(name: &str) -> Result<String> {
    if !name.contains('/') {
        return Ok(name.into());
    }
    let path = fs::canonicalize(name).map_err(|error| Error::new(format!("{name}: {error}")))?;
    Ok(path.to_string_lossy().into_owned())
}

fn toml_key(name: &str) -> String {
    let bare = name.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'_');
    if bare { name.into() } else { Value::from(name).to_string() }
}

fn without_quotes(value: &Value) -> String {
    match value.as_str() {
        Some(text) => text.to_owned(),
        None => value.to_string().trim().to_owned(),
    }
}

fn print_status(status: &Status) -> Result<ExitCode> {
    for output in &status.outputs {
        let mut line = format!("{}  {}x{} at {:.0} Hz", output.name, output.width, output.height, output.refresh);
        line += &format!("  {}  {}", output.scene.as_deref().unwrap_or("-"), output.state);
        if let Some(fps) = output.fps {
            line += &format!("  {fps} fps");
        }
        if let Some(ms) = output.gpu_ms {
            line += &format!("  {ms:.2} ms of GPU time per frame");
        }
        if let (Some(p50), Some(p95), Some(max)) = (output.gpu_ms_p50, output.gpu_ms_p95, output.gpu_ms_max) {
            line += &format!(" (p50 {p50:.2}, p95 {p95:.2}, max {max:.2})");
        }
        print(&format!("{line}\n"));
    }
    let errors = actions::errors(status);
    for error in &errors {
        print_error(&format!("error: {error}"));
    }
    Ok(if errors.is_empty() { ExitCode::SUCCESS } else { ExitCode::FAILURE })
}

fn print_scene(scene: &Scene, settings: &boardmarked::config::SceneSettings) {
    let mut text = format!("{}  {}\n", scene.id, scene.name);
    for (label, value) in [
        ("", scene.description.as_deref()),
        ("author: ", scene.author.as_deref()),
        ("license: ", Some(license(scene.license.as_deref()))),
        ("source: ", scene.source.as_deref()),
    ] {
        if let Some(value) = value {
            text += &format!("{label}{value}\n");
        }
    }
    if !scene.tags.is_empty() {
        text += &format!("tags: {}\n", scene.tags.join(", "));
    }
    text += &format!("files: {}\n\n", scene.dir.display());
    let prefix = format!("scenes.{}", scene.id);
    text += &format!(
        "{prefix}.fps = {}\n{prefix}.speed = {}\n{prefix}.scale = {}\n",
        settings.fps, settings.speed, settings.scale
    );
    for param in &scene.params {
        let mut line = |table: &str, value: &ParamValue, theme: &str| {
            let value = Value::from(value.clone());
            text += &format!("{prefix}.{table}.{} = {value}  # {}{theme}\n", param.name, about(param));
        };
        let dark_or_both = &settings.params[&param.name];
        match settings.light_params.get(&param.name) {
            Some(light) => {
                line("params", dark_or_both, ", in the dark theme");
                line("light_params", light, ", in the light theme");
            }
            None => line("params", dark_or_both, ""),
        }
    }
    print(&text);
}

fn license(license: Option<&str>) -> &str {
    license.filter(|license| !license.trim().is_empty()).unwrap_or("unknown")
}

fn about(param: &Param) -> String {
    let mut words = Vec::new();
    words.extend(param.label.clone());
    if let (Some(min), Some(max)) = (param.min, param.max) {
        words.push(format!("{min} to {max}"));
    } else {
        let kind = match param.default {
            ParamValue::Bool(_) => "true or false",
            ParamValue::Color(_) => "a color",
            ParamValue::Int(_) => "a whole number",
            ParamValue::Float(_) => "a number",
        };
        words.push(kind.into());
    }
    words.join(", ")
}

fn print_check(scene: &Scene, theme: Theme, check: &Check) {
    for error in &check.errors {
        print_error(&format!("error: {error}"));
    }
    for warning in &check.warnings {
        print_error(&format!("warning: {warning}"));
    }
    if check.ok {
        let number = |value: Option<f64>| value.unwrap_or_default();
        let mut text = format!("works in the {theme} theme: {:.2} ms of GPU time per frame", number(check.gpu_ms));
        if let (Some(width), Some(height)) = (check.width, check.height) {
            text += &format!(" at {width}x{height}");
        }
        if let Some(device) = &check.device {
            text += &format!(" on {device}");
        }
        text += &format!(
            ", {:.1} % of the GPU at {} fps\n{:.0} MB of video memory, compiled in {:.0} ms\n",
            actions::percent_of_gpu_time(scene, check),
            actions::fps(scene),
            number(check.vram_mb),
            number(check.compile_ms)
        );
        let (extreme, value, share, part) = match theme {
            Theme::Dark => ("peak", check.peak, check.dark, "below a quarter"),
            Theme::Light => ("darkest", check.darkest, check.bright, "above three quarters"),
        };
        if let (Some(mean), Some(value), Some(share)) = (check.mean, value, share) {
            text += &format!("brightness: mean {mean:.0}, {extreme} {value:.0} of 255");
            text += &format!(", {:.0} % of the picture is {part}\n", share * 100.0);
        }
        print(&text);
    }
}

fn print_json(value: &impl Serialize) {
    print(&format!("{}\n", serde_json::to_string_pretty(value).expect("plain data")));
}

fn print(text: &str) {
    if io::stdout().write_all(without_control_characters(text).as_bytes()).is_err() {
        process::exit(0);
    }
}

fn print_error(line: &str) {
    eprintln!("{}", without_control_characters(line));
}

fn without_control_characters(text: &str) -> String {
    text.replace(|c: char| c.is_control() && c != '\n' && c != '\t', "\u{fffd}")
}
