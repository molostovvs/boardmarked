use std::io::Read;
use std::path::{Path, PathBuf};
use std::process::{Command, Output, Stdio};
use std::sync::mpsc::{self, Receiver};
use std::time::{Duration, Instant};
use std::{env, fs, process, thread};

use serde::{Deserialize, Serialize};
use toml_edit::Value;

use crate::Theme;
use crate::error::{Error, Result, err};
use crate::image::Image;
use crate::scenes::{ParamValue, Scene};

const RENDER_LIMIT: Duration = Duration::from_secs(30);
const CHECK_LIMIT_OF_THE_DAEMON: Duration = Duration::from_secs(90);
const CHECK_LIMIT: Duration = CHECK_LIMIT_OF_THE_DAEMON.saturating_add(Duration::from_secs(10));

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Check {
    pub ok: bool,
    pub width: Option<u32>,
    pub height: Option<u32>,
    pub device: Option<String>,
    pub at: Option<f64>,
    pub gpu_ms: Option<f64>,
    pub vram_mb: Option<f64>,
    pub compile_ms: Option<f64>,
    pub scale: Option<f64>,
    pub mean: Option<f64>,
    pub peak: Option<f64>,
    pub darkest: Option<f64>,
    pub dark: Option<f64>,
    pub dim: Option<f64>,
    pub bright: Option<f64>,
    pub errors: Vec<Problem>,
    pub warnings: Vec<String>,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Problem {
    pub file: Option<String>,
    pub line: Option<u32>,
    pub message: String,
}

impl std::fmt::Display for Problem {
    fn fmt(&self, f: &mut std::fmt::Formatter) -> std::fmt::Result {
        if let Some(file) = &self.file {
            write!(f, "{file}:")?;
            if let Some(line) = self.line {
                write!(f, "{line}:")?;
            }
            f.write_str(" ")?;
        }
        f.write_str(&self.message)
    }
}

#[derive(Debug)]
pub struct Conditions<'a> {
    pub theme: Theme,
    pub speed: f64,
    pub size: (u32, u32),
    pub seconds: Option<f64>,
    pub params: &'a [(String, ParamValue)],
}

pub fn check(scene: &Scene, conditions: &Conditions) -> Result<Check> {
    let mut command = daemon("check", scene);
    command.arg("--theme").arg(conditions.theme.to_string()).arg("--speed").arg(conditions.speed.to_string());
    command.arg("--size").arg(format!("{}x{}", conditions.size.0, conditions.size.1));
    if let Some(seconds) = conditions.seconds {
        command.arg("--at").arg(seconds.to_string());
    }
    add_params(&mut command, conditions.params);
    let output = run(&mut command, CHECK_LIMIT)?;
    serde_json::from_slice(&output.stdout).map_err(|_| failure("check", &output))
}

pub struct Preview<'a> {
    pub theme: Theme,
    pub speed: f64,
    pub size: (u32, u32),
    pub seconds: f64,
    pub scale: f64,
    pub params: &'a [(String, ParamValue)],
}

pub fn frame(scene: &Scene, options: &Preview) -> Result<Image> {
    let time = options.seconds.to_string();
    let prefix = directory_of_the_user_alone().join(format!("boardmarked-{}", process::id()));
    let mut command = daemon("render", scene);
    command.arg(&prefix).arg("--size").arg(format!("{}x{}", options.size.0, options.size.1));
    command.arg("--scale").arg(options.scale.to_string());
    command.arg("--theme").arg(options.theme.to_string()).arg("--speed").arg(options.speed.to_string());
    add_params(&mut command, options.params);
    let output = run(command.arg(&time), RENDER_LIMIT);
    let file = format!("{}-{time}.ppm", prefix.display());
    let picture = fs::read(&file);
    let _ = fs::remove_file(&file);
    let output = output?;
    match picture {
        Ok(picture) if output.status.success() => read_ppm(&picture),
        _ => Err(failure("render", &output)),
    }
}

fn add_params(command: &mut Command, params: &[(String, ParamValue)]) {
    for (name, value) in params {
        let value = match value {
            ParamValue::Color(color) => color.clone(),
            other => Value::from(other.clone()).to_string(),
        };
        command.arg("--param").arg(format!("{name}={value}"));
    }
}

fn directory_of_the_user_alone() -> PathBuf {
    env::var_os("XDG_RUNTIME_DIR").map(PathBuf::from).unwrap_or_else(env::temp_dir)
}

fn daemon(action: &str, scene: &Scene) -> Command {
    let sibling = env::current_exe().ok().map(|exe| exe.with_file_name("boardmarkedd")).filter(|path| path.exists());
    let mut command = Command::new(sibling.as_deref().unwrap_or(Path::new("boardmarkedd")));
    command.arg(action).arg(&scene.dir);
    command
}

fn run(command: &mut Command, limit: Duration) -> Result<Output> {
    let begun = Instant::now();
    let mut child =
        command.stdin(Stdio::null()).stdout(Stdio::piped()).stderr(Stdio::piped()).spawn().map_err(|error| {
            Error::new(format!("cannot start boardmarkedd: {error}; is boardmarked installed completely?"))
        })?;
    let stdout = read_in_background(child.stdout.take());
    let stderr = read_in_background(child.stderr.take());
    let until_the_limit = |text: &Receiver<Vec<u8>>| text.recv_timeout(limit.saturating_sub(begun.elapsed()));
    let texts = until_the_limit(&stdout).and_then(|stdout| Ok((stdout, until_the_limit(&stderr)?)));
    if texts.is_err() {
        let _ = child.kill();
    }
    let status = child.wait().map_err(|error| Error::new(format!("boardmarkedd: {error}")))?;
    match texts {
        Ok((stdout, stderr)) => Ok(Output { status, stdout, stderr }),
        Err(_) => err!("the scene is too slow: it was stopped after {} seconds", limit.as_secs()),
    }
}

fn read_in_background(pipe: Option<impl Read + Send + 'static>) -> Receiver<Vec<u8>> {
    let (sender, text) = mpsc::channel();
    thread::spawn(move || {
        let mut all = Vec::new();
        if let Some(mut pipe) = pipe {
            let _ = pipe.read_to_end(&mut all);
        }
        let _ = sender.send(all);
    });
    text
}

fn failure(action: &str, output: &Output) -> Error {
    let message = String::from_utf8_lossy(&output.stderr);
    match message.trim() {
        "" => Error::new(format!("boardmarkedd {action} failed: {}", output.status)),
        message => Error::new(message),
    }
}

fn read_ppm(data: &[u8]) -> Result<Image> {
    let mut at = 0;
    let mut word = || {
        let start = at + data[at..].iter().position(|b| !b.is_ascii_whitespace())?;
        let end = start + data[start..].iter().position(|b| b.is_ascii_whitespace())?;
        at = end;
        std::str::from_utf8(&data[start..end]).ok()
    };
    let header = [word(), word(), word(), word()];
    let [Some("P6"), Some(width), Some(height), Some("255")] = header else {
        return err!("boardmarkedd wrote a picture in an unknown format");
    };
    let (width, height) = (width.parse().unwrap_or(0), height.parse().unwrap_or(0));
    let pixels = data[at + 1..].to_vec();
    if pixels.is_empty() || pixels.len() != width as usize * height as usize * 3 {
        return err!("boardmarkedd wrote only a part of the picture");
    }
    Ok(Image { width, height, pixels })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_program_that_does_not_end_is_stopped() {
        let begun = Instant::now();
        let error = run(Command::new("sleep").arg("60"), Duration::from_millis(50)).unwrap_err();
        assert!(error.to_string().contains("too slow"), "{error}");
        assert!(begun.elapsed() < Duration::from_secs(30));
    }

    #[test]
    fn a_program_that_ends_in_time_gives_both_texts() {
        let output = run(Command::new("sh").args(["-c", "echo out; echo err >&2; exit 3"]), RENDER_LIMIT).unwrap();
        assert_eq!((output.stdout.as_slice(), output.stderr.as_slice()), (&b"out\n"[..], &b"err\n"[..]));
        assert_eq!(output.status.code(), Some(3));
    }
}
