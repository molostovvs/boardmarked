mod actions;
mod cli;
mod mcp;

use std::io::{self, IsTerminal, Read, Write};
use std::path::Path;
use std::process::ExitCode;
use std::{fs, process};

use boardmarked::ipc::{self, Status};
use boardmarked::render::Check;
use boardmarked::scenes::{self, Param, ParamValue};
use boardmarked::{Config, Dirs, Error, Result, Scene, Value, files, shadertoy};
use clap::Parser;
use cli::{Cli, Command};
use serde::Serialize;

fn main() -> ExitCode {
    let command = Cli::parse().command;
    match run(&Dirs::from_env(), command) {
        Ok(code) => code,
        Err(error) => {
            eprintln!("error: {error}");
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
                let own = if scene.user { "  (yours)" } else { "" };
                print(&format!("{:width$}  {about}{own}\n", scene.id));
            }
            for broken in &list.broken {
                eprintln!("error: {}: {}", broken.id, broken.error);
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
            let scenes = scenes.iter().map(|name| absolute(name)).collect::<Result<Vec<_>>>()?;
            let value = match scenes.as_slice() {
                [one] => Value::from(one.clone()),
                many => Value::from_iter(many.iter().cloned()),
            };
            let key = match &output {
                Some(output) => format!("outputs.{}.scene", toml_key(output)),
                None => "scene".into(),
            };
            let status = actions::change(dirs, |config| config.set(&key, value))?;
            let code = after_change(status.as_ref());
            if let (None, Some(status)) = (output, &status) {
                let config = Config::load(dirs)?;
                for output in &status.outputs {
                    let own = format!("outputs.{}.scene", toml_key(&output.name));
                    if config.is_set(&own)? {
                        eprintln!("{} keeps the scene of its own; use --output {0} to change it", output.name);
                    }
                }
            }
            return Ok(code);
        }
        Command::Set { key, value } => {
            let status = actions::change(dirs, |config| config.set(&key, value))?;
            return Ok(after_change(status.as_ref()));
        }
        Command::Unset { key } => {
            let mut was_set = false;
            let status = actions::change(dirs, |config| {
                was_set = config.unset(&key)?;
                Ok(())
            })?;
            if !was_set {
                eprintln!("{key} was not set");
            }
            return Ok(after_change(status.as_ref()));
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
                Some(value) => print(&format!("{}\n", plain(&value))),
                None => return Err(Error::new(format!("{key} is not set: each scene uses its own rate"))),
            }
        }
        Command::Next(output) => return control(dirs, "next", output.output),
        Command::Previous(output) => return control(dirs, "previous", output.output),
        Command::Pause => return control(dirs, "pause", None),
        Command::Resume => return control(dirs, "resume", None),
        Command::New { id } => {
            let scene = scenes::create(dirs, &id)?;
            print(&format!("{}\n", scene.dir.display()));
            eprintln!("Show it with `boardmarked use {id}`; every time you save image.frag, the wallpaper follows.");
        }
        Command::Check { scene, size, json } => {
            let scene = find(dirs, &scene)?;
            let check = actions::check(dirs, &scene, size)?;
            if json.json {
                print_json(&check);
            } else {
                print_check(&check);
                if let Some(scale) = check.scale.filter(|scale| *scale < scene.scale) {
                    print(&format!("make it cheaper: boardmarked set scenes.{}.scale {scale}\n", scene.id));
                }
            }
            return Ok(if check.ok { ExitCode::SUCCESS } else { ExitCode::FAILURE });
        }
        Command::Preview { scene, output, size, at, param } => {
            let scene = find(dirs, &scene)?;
            let params: Vec<_> = param.into_iter().map(|(name, value)| (name, Value::from(value))).collect();
            let picture = actions::preview(dirs, &scene, size, at, &params)?;
            let output = output.unwrap_or_else(|| format!("{}.png", scene.id).into());
            files::write(&output, &picture)?;
            print(&format!("{}\n", output.display()));
        }
        Command::Import(options) => return import(dirs, options),
        Command::Mcp => mcp::serve(dirs.clone())?,
    }
    Ok(ExitCode::SUCCESS)
}

fn import(dirs: &Dirs, options: cli::Import) -> Result<ExitCode> {
    if options.bookmarklet {
        print(&format!("{}\n", shadertoy::bookmarklet()));
        eprintln!(
            "Save this line as the address of a bookmark; `boardmarked import --bookmarklet | wl-copy` copies it.\n\
             Then open a shader on shadertoy.com, click the bookmark and run `boardmarked import --clipboard --use`."
        );
        return Ok(ExitCode::SUCCESS);
    }
    let name = options.name.as_deref();
    let shaders = match options.source.as_deref() {
        None => shadertoy::load(dirs, &clipboard()?, name)?,
        Some("-") => {
            if io::stdin().is_terminal() {
                eprintln!("Paste the shader and end it with Ctrl+D.");
            }
            let mut text = String::new();
            io::stdin().read_to_string(&mut text).map_err(|error| Error::new(format!("cannot read stdin: {error}")))?;
            shadertoy::load(dirs, &text, name)?
        }
        Some(path) if Path::new(path).is_file() => {
            let text = fs::read_to_string(path).map_err(|error| Error::new(format!("cannot read {path}: {error}")))?;
            let stem = Path::new(path).file_stem().and_then(|stem| stem.to_str());
            shadertoy::parse(&text, name.or(stem))?
        }
        Some(link) if shadertoy::shader_id(link).is_some() => shadertoy::load(dirs, link, name)?,
        Some(other) => return Err(Error::new(format!("{other:?} is neither a file nor a Shadertoy link"))),
    };
    let imports = actions::import(dirs, &shaders)?;
    let works = imports.iter().all(|import| import.check.as_ref().is_none_or(|check| check.ok));
    if options.json.json {
        print_json(&imports);
    } else {
        for import in &imports {
            let scene = &import.scene;
            print(&format!("{}  {}\nlicense: {}\n", scene.id, scene.dir.display(), scene.license));
            for note in &scene.notes {
                print(&format!("note: {note}\n"));
            }
            match (&import.check, &import.check_failed) {
                (Some(check), _) => print_check(check),
                (None, error) => eprintln!("not checked: {}", error.as_deref().unwrap_or_default()),
            }
        }
    }
    if options.show && works {
        let ids: Vec<_> = imports.iter().map(|import| import.scene.id.clone()).collect();
        return run(dirs, Command::Use { scenes: ids, output: None });
    }
    if !works {
        eprintln!("The scene is saved but does not work yet; correct its files and run `boardmarked check` on it.");
        return Ok(ExitCode::FAILURE);
    }
    Ok(ExitCode::SUCCESS)
}

fn clipboard() -> Result<String> {
    let output = process::Command::new("wl-paste")
        .args(["--no-newline", "--type", "text"])
        .output()
        .map_err(|error| Error::new(format!("cannot start wl-paste ({error}); install wl-clipboard")))?;
    match output.status.success() {
        true => Ok(String::from_utf8_lossy(&output.stdout).into_owned()),
        false => Err(Error::new("there is no text in the clipboard; click the bookmark on the shader page first")),
    }
}

fn control(dirs: &Dirs, action: &str, output: Option<String>) -> Result<ExitCode> {
    let request = output.map(|output| format!("{action} {output}")).unwrap_or_else(|| action.into());
    print_status(&ipc::request(dirs, &request)?)
}

/// Says what became of a change that is saved.
fn after_change(status: Option<&Status>) -> ExitCode {
    let Some(status) = status else {
        eprintln!("Saved. boardmarked is not running; start it with `boardmarkedd run`.");
        return ExitCode::SUCCESS;
    };
    let errors = actions::errors(status);
    for error in &errors {
        eprintln!("error: {error}");
    }
    if errors.is_empty() { ExitCode::SUCCESS } else { ExitCode::FAILURE }
}

fn find(dirs: &Dirs, name: &str) -> Result<Scene> {
    scenes::find(dirs, &absolute(name)?)
}

/// The config and the daemon only know absolute paths. A name without a slash is an id.
fn absolute(name: &str) -> Result<String> {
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

/// A string without its quotes, as a shell script wants it.
fn plain(value: &Value) -> String {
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
        print(&format!("{line}\n"));
    }
    let errors = actions::errors(status);
    for error in &errors {
        eprintln!("error: {error}");
    }
    Ok(if errors.is_empty() { ExitCode::SUCCESS } else { ExitCode::FAILURE })
}

fn print_scene(scene: &Scene, settings: &boardmarked::config::SceneSettings) {
    let mut text = format!("{}  {}\n", scene.id, scene.name);
    let source = scene.source.as_ref();
    for (label, value) in [
        ("", scene.description.as_ref()),
        ("author: ", scene.author.as_ref()),
        ("license: ", scene.license.as_ref()),
        ("source: ", source),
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
        let value = Value::from(settings.params[&param.name].clone());
        text += &format!("{prefix}.params.{} = {value}  # {}\n", param.name, about(param));
    }
    print(&text);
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

fn print_check(check: &Check) {
    for error in &check.errors {
        eprintln!("error: {error}");
    }
    for warning in &check.warnings {
        eprintln!("warning: {warning}");
    }
    if check.ok {
        let number = |value: Option<f64>| value.unwrap_or_default();
        print(&format!(
            "works: {:.2} ms of GPU time per frame, {:.0} MB of video memory, compiled in {:.0} ms\n",
            number(check.gpu_ms),
            number(check.vram_mb),
            number(check.compile_ms)
        ));
    }
}

fn print_json(value: &impl Serialize) {
    print(&format!("{}\n", serde_json::to_string_pretty(value).expect("plain data")));
}

/// `println!` panics when the reader of a pipe, for example `head`, ends first.
fn print(text: &str) {
    if io::stdout().write_all(text.as_bytes()).is_err() {
        process::exit(0);
    }
}
