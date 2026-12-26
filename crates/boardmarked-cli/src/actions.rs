use std::thread;
use std::time::{Duration, Instant};

use boardmarked::config::{Change, Selection};
use boardmarked::image::{Image, Part};
use boardmarked::ipc::{self, Status};
use boardmarked::render::{self, Check, Conditions, Preview};
use boardmarked::scenes::{Param, ParamValue};
use boardmarked::{Config, Dirs, Error, Result, Scene, Theme};
use serde::Serialize;

const SCENE_OPENING_TIMEOUT: Duration = Duration::from_secs(3);
const DEFAULT_FPS: f64 = 30.0;
const SCREEN_WITHOUT_A_DAEMON: (u32, u32) = (2560, 1440);
const WIDTH_OF_ONE_AMONG_SEVERAL: u32 = 1280;

pub fn change(dirs: &Dirs, change: impl FnOnce(&mut Config) -> Result<()>) -> Result<Option<Status>> {
    let Change { config, written } = Config::change(dirs, change)?;
    let begun = Instant::now();
    let request = if written { "status" } else { "reload" };
    let mut status = match ipc::request(dirs, request) {
        Err(Error::NotRunning) => return Ok(None),
        answer => answer?,
    };
    while status.error.is_none()
        && begun.elapsed() < SCENE_OPENING_TIMEOUT
        && an_output_still_opens_its_scene(&config, &status)
    {
        thread::sleep(Duration::from_millis(50));
        status = ipc::request(dirs, "status")?;
    }
    Ok(Some(status))
}

fn an_output_still_opens_its_scene(config: &Config, status: &Status) -> bool {
    status.outputs.iter().any(|output| {
        let settings = config.output(&output.name);
        let Selection::Scenes(wanted) = settings.scene else { return false };
        let shows_it = output.scene.as_ref().is_some_and(|scene| wanted.contains(scene));
        settings.enabled && output.error.is_none() && !shows_it
    })
}

pub fn errors(status: &Status) -> Vec<String> {
    let config = status.error.iter().map(|error| format!("config.toml: {error}"));
    let outputs =
        status.outputs.iter().filter_map(|output| Some(format!("{}: {}", output.name, output.error.as_ref()?)));
    config.chain(outputs).collect()
}

pub fn screen(dirs: &Dirs) -> (u32, u32) {
    let status = ipc::request(dirs, "status").ok();
    let first = status.as_ref().and_then(|status| status.outputs.first());
    first.map_or(SCREEN_WITHOUT_A_DAEMON, |output| (output.width, output.height))
}

fn theme_of_the_wallpaper(dirs: &Dirs) -> Theme {
    ipc::request(dirs, "status").map(|status| status.theme).unwrap_or_default()
}

pub struct Look<'a> {
    pub theme: Option<Theme>,
    pub speed: f64,
    pub params: &'a [(String, boardmarked::Value)],
}

pub const NORMAL_SPEED: f64 = 1.0;

#[derive(Serialize)]
pub struct CheckInTheme {
    pub theme: Theme,
    #[serde(flatten)]
    pub result: Check,
}

pub fn check(
    dirs: &Dirs,
    scene: &Scene,
    size: Option<(u32, u32)>,
    seconds: Option<f64>,
    look: &Look,
) -> Result<CheckInTheme> {
    let params = with_params(scene, Vec::new(), look.params)?;
    let theme = look.theme.unwrap_or_else(|| theme_of_the_wallpaper(dirs));
    let size = size.unwrap_or_else(|| screen(dirs));
    let result = render::check(scene, &Conditions { theme, speed: look.speed, size, seconds, params: &params })?;
    Ok(CheckInTheme { theme, result })
}

pub fn fps(scene: &Scene) -> f64 {
    scene.fps.unwrap_or(DEFAULT_FPS)
}

pub fn percent_of_gpu_time(scene: &Scene, check: &Check) -> f64 {
    const MS_PER_PERCENT_OF_A_SECOND: f64 = 10.0;
    check.gpu_ms.unwrap_or_default() * fps(scene) / MS_PER_PERCENT_OF_A_SECOND
}

pub fn size_of_each((width, height): (u32, u32), pictures: usize, cropped: bool) -> (u32, u32) {
    if pictures == 1 || cropped || width <= WIDTH_OF_ONE_AMONG_SEVERAL {
        return (width, height);
    }
    (WIDTH_OF_ONE_AMONG_SEVERAL, (WIDTH_OF_ONE_AMONG_SEVERAL * height / width).max(1))
}

pub fn preview(
    dirs: &Dirs,
    columns: &[&Scene],
    size_of_each: (u32, u32),
    crop: Option<Part>,
    rows_in_seconds: &[f64],
    look: &Look,
) -> Result<(Theme, Vec<u8>)> {
    if rows_in_seconds.is_empty() || !rows_in_seconds.iter().all(|seconds| (0.0..1e6).contains(seconds)) {
        return Err(Error::new("a time is a number of seconds from 0"));
    }
    let theme = look.theme.unwrap_or_else(|| theme_of_the_wallpaper(dirs));
    let config = Config::load(dirs)?;
    let mut looks = Vec::new();
    for (i, scene) in columns.iter().enumerate() {
        let settings = config.scene_settings(None, scene);
        let saved = settings.params_in(theme).into_iter().collect();
        let values = with_params(scene, saved, if i == 0 { look.params } else { &[] })?;
        looks.push((scene, settings.scale, values));
    }
    let mut pictures = Vec::new();
    for &seconds in rows_in_seconds {
        for (scene, scale, params) in &looks {
            let (size, scale, speed) = (size_of_each, *scale, look.speed);
            let whole = render::frame(scene, &Preview { theme, speed, size, seconds, scale, params })?;
            pictures.push(match crop {
                Some(part) => whole.crop(part)?,
                None => whole,
            });
        }
    }
    Ok((theme, Image::grid(columns.len(), &pictures).to_png()))
}

fn with_params(
    scene: &Scene,
    mut values: Vec<(String, ParamValue)>,
    params: &[(String, boardmarked::Value)],
) -> Result<Vec<(String, ParamValue)>> {
    for (name, value) in params {
        let known = |param: &&Param| param.name == *name;
        let Some(param) = scene.params.iter().find(known) else {
            let names: Vec<_> = scene.params.iter().map(|param| param.name.as_str()).collect();
            return Err(Error::new(format!(
                "scene {:?} has no parameter {name:?}, only: {}",
                scene.id,
                names.join(", ")
            )));
        };
        let value = param.check(value).map_err(|error| Error::new(format!("{name}: {error}")))?;
        values.retain(|(other, _)| other != name);
        values.push((name.clone(), value));
    }
    Ok(values)
}

pub fn guide() -> String {
    let skill = include_str!("../../../skills/boardmarked-scenes/SKILL.md");
    let without_front_matter = skill.splitn(3, "---\n").last().expect("splitn returns a part").trim_start();
    format!("{without_front_matter}\n---\n\n{}", include_str!("../../../docs/scenes.md"))
}
