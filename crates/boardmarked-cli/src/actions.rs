use std::thread;
use std::time::{Duration, Instant};

use boardmarked::image::Image;
use boardmarked::ipc::{self, Status};
use boardmarked::render::{self, Check, Preview};
use boardmarked::scenes::{Param, ParamValue};
use boardmarked::{Config, Dirs, Error, Result, Scene};

const SCENE_OPENING_TIMEOUT: Duration = Duration::from_secs(3);

pub fn change(dirs: &Dirs, change: impl FnOnce(&mut Config) -> Result<()>) -> Result<Option<Status>> {
    let mut config = Config::load(dirs)?;
    change(&mut config)?;
    config.save()?;
    let begun = Instant::now();
    let mut status = match ipc::request(dirs, "reload") {
        Err(Error::NotRunning) => return Ok(None),
        answer => answer?,
    };
    while status.error.is_none()
        && begun.elapsed() < SCENE_OPENING_TIMEOUT
        && visible_output_still_opens_its_scene(&config, &status)
    {
        thread::sleep(Duration::from_millis(50));
        status = ipc::request(dirs, "status")?;
    }
    Ok(Some(status))
}

fn visible_output_still_opens_its_scene(config: &Config, status: &Status) -> bool {
    let mut visible = status.outputs.iter().filter(|output| ["running", "still"].contains(&output.state.as_str()));
    visible.any(|output| {
        let settings = config.output(&output.name);
        let boardmarked::config::Selection::Scenes(wanted) = settings.scene else { return false };
        let shown = |scene: &String| wanted.iter().any(|name| name.rsplit('/').next() == Some(scene));
        settings.enabled && output.error.is_none() && !output.scene.as_ref().is_some_and(shown)
    })
}

pub fn errors(status: &Status) -> Vec<String> {
    let config = status.error.iter().map(|error| format!("config.toml: {error}"));
    let outputs =
        status.outputs.iter().filter_map(|output| Some(format!("{}: {}", output.name, output.error.as_ref()?)));
    config.chain(outputs).collect()
}

pub fn first_screen(dirs: &Dirs) -> Option<(u32, u32)> {
    let status = ipc::request(dirs, "status").ok()?;
    status.outputs.first().map(|output| (output.width, output.height))
}

pub fn check(dirs: &Dirs, scene: &Scene, size: Option<(u32, u32)>) -> Result<Check> {
    render::check(scene, size.or_else(|| first_screen(dirs)))
}

pub fn preview(
    dirs: &Dirs,
    columns: &[&Scene],
    size_of_each: (u32, u32),
    rows_in_seconds: &[f64],
    params_of_first: &[(String, boardmarked::Value)],
) -> Result<Vec<u8>> {
    if rows_in_seconds.is_empty() || !rows_in_seconds.iter().all(|seconds| (0.0..1e6).contains(seconds)) {
        return Err(Error::new("a time is a number of seconds from 0"));
    }
    let config = Config::load(dirs)?;
    let mut looks = Vec::new();
    for (i, scene) in columns.iter().enumerate() {
        let settings = config.scene_settings(None, scene);
        let values =
            with_params(scene, settings.params.into_iter().collect(), if i == 0 { params_of_first } else { &[] })?;
        looks.push((scene, settings.scale, values));
    }
    let mut pictures = Vec::new();
    for &seconds in rows_in_seconds {
        for (scene, scale, params) in &looks {
            pictures.push(render::frame(scene, &Preview { size: size_of_each, seconds, scale: *scale, params })?);
        }
    }
    Ok(Image::grid(columns.len(), &pictures).to_png())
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
