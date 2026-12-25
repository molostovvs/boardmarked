use std::path::{Path, PathBuf};
use std::process::{Command, Output, Stdio};
use std::{env, fs, process};

use serde::{Deserialize, Serialize};
use toml_edit::Value;

use crate::error::{Error, Result, err};
use crate::image::Image;
use crate::scenes::{ParamValue, Scene};

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
pub struct Check {
    pub ok: bool,
    pub gpu_ms: Option<f64>,
    pub vram_mb: Option<f64>,
    pub compile_ms: Option<f64>,
    pub scale: Option<f64>,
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

pub fn check(scene: &Scene, size: Option<(u32, u32)>) -> Result<Check> {
    let mut command = daemon("check", scene);
    if let Some((width, height)) = size {
        command.arg("--size").arg(format!("{width}x{height}"));
    }
    let output = run(&mut command)?;
    serde_json::from_slice(&output.stdout).map_err(|_| failure("check", &output))
}

pub struct Preview<'a> {
    pub size: (u32, u32),
    pub seconds: f64,
    pub scale: f64,
    pub params: &'a [(String, ParamValue)],
}

pub fn preview(scene: &Scene, options: &Preview) -> Result<Vec<u8>> {
    frame(scene, options).map(|image| image.to_png())
}

pub fn frame(scene: &Scene, options: &Preview) -> Result<Image> {
    let time = options.seconds.to_string();
    let prefix = directory_of_the_user_alone().join(format!("boardmarked-{}", process::id()));
    let mut command = daemon("render", scene);
    command.arg(&prefix).arg("--size").arg(format!("{}x{}", options.size.0, options.size.1));
    command.arg("--scale").arg(options.scale.to_string());
    for (name, value) in options.params {
        let value = match value {
            ParamValue::Color(color) => color.clone(),
            other => Value::from(other.clone()).to_string(),
        };
        command.arg("--param").arg(format!("{name}={value}"));
    }
    let output = run(command.arg(&time))?;
    let file = format!("{}-{time}.ppm", prefix.display());
    let picture = fs::read(&file);
    let _ = fs::remove_file(&file);
    match picture {
        Ok(picture) if output.status.success() => read_ppm(&picture),
        _ => Err(failure("render", &output)),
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

fn run(command: &mut Command) -> Result<Output> {
    command.stdin(Stdio::null()).output().map_err(|error| {
        Error::new(format!("cannot start boardmarkedd: {error}; is boardmarked installed completely?"))
    })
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
