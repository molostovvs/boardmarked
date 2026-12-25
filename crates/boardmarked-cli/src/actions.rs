//! What the command and the MCP server both do.

use std::thread;
use std::time::{Duration, Instant};

use boardmarked::ipc::{self, Status};
use boardmarked::render::{self, Check, Preview};
use boardmarked::scenes::{Param, ParamValue};
use boardmarked::shadertoy::{self, Imported};
use boardmarked::{Config, Dirs, Error, Result, Scene};
use serde::Serialize;

/// Opening a scene takes the daemon a moment, mostly for its shaders.
const PATIENCE: Duration = Duration::from_secs(3);

/// Changes the config file and returns what the daemon makes of it, or `None` when no daemon runs.
pub fn change(dirs: &Dirs, change: impl FnOnce(&mut Config) -> Result<()>) -> Result<Option<Status>> {
    let mut config = Config::load(dirs)?;
    change(&mut config)?;
    config.save()?;
    let begun = Instant::now();
    // The daemon also watches the file. Asking for it makes sure that the answer already knows the change.
    let mut status = match ipc::request(dirs, "reload") {
        Err(Error::NotRunning) => return Ok(None),
        answer => answer?,
    };
    while status.error.is_none() && begun.elapsed() < PATIENCE && opens_scene(&config, &status) {
        thread::sleep(Duration::from_millis(50));
        status = ipc::request(dirs, "status")?;
    }
    Ok(Some(status))
}

fn opens_scene(config: &Config, status: &Status) -> bool {
    // The daemon may open a scene for a covered or paused monitor much later.
    let mut visible = status.outputs.iter().filter(|output| ["running", "still"].contains(&output.state.as_str()));
    visible.any(|output| {
        let settings = config.output(&output.name);
        let boardmarked::config::Selection::Scenes(wanted) = settings.scene else { return false };
        let shown = |scene: &String| wanted.iter().any(|name| name.rsplit('/').next() == Some(scene));
        settings.enabled && output.error.is_none() && !output.scene.as_ref().is_some_and(shown)
    })
}

/// The errors in a status, each with the place it belongs to.
pub fn errors(status: &Status) -> Vec<String> {
    let config = status.error.iter().map(|error| format!("config.toml: {error}"));
    let outputs =
        status.outputs.iter().filter_map(|output| Some(format!("{}: {}", output.name, output.error.as_ref()?)));
    config.chain(outputs).collect()
}

/// The size of the first monitor, when a daemon can tell it.
pub fn screen(dirs: &Dirs) -> Option<(u32, u32)> {
    let status = ipc::request(dirs, "status").ok()?;
    status.outputs.first().map(|output| (output.width, output.height))
}

pub fn check(dirs: &Dirs, scene: &Scene, size: Option<(u32, u32)>) -> Result<Check> {
    render::check(scene, size.or_else(|| screen(dirs)))
}

/// Draws a scene with the settings of the user, except for `params`.
pub fn preview(
    dirs: &Dirs,
    scene: &Scene,
    size: (u32, u32),
    seconds: f64,
    params: &[(String, boardmarked::Value)],
) -> Result<Vec<u8>> {
    let settings = Config::load(dirs)?.scene_settings(None, scene);
    let mut values: Vec<(String, ParamValue)> = settings.params.into_iter().collect();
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
    if !(0.0..1e6).contains(&seconds) {
        return Err(Error::new("the time must be a number of seconds from 0"));
    }
    render::preview(scene, &Preview { size, seconds, scale: settings.scale, params: &values })
}

/// The result of an import with the measurement that came after it.
#[derive(Serialize)]
pub struct Import {
    #[serde(flatten)]
    pub scene: Imported,
    pub check: Option<Check>,
    /// Why there is no `check` of a new scene.
    #[serde(skip_serializing_if = "Option::is_none")]
    pub check_failed: Option<String>,
}

/// `text` is what `shadertoy::load` reads. Only with `replace` it writes a scene that an earlier import made.
pub fn import(dirs: &Dirs, text: &str, name: Option<&str>, replace: bool) -> Result<Vec<Import>> {
    let existing = |scene| Import { scene, check: None, check_failed: None };
    // A link to a shader that is here needs neither the API key nor the network.
    let earlier = shadertoy::shader_id(text).and_then(|id| shadertoy::imported(dirs, id));
    if let (Some(scene), false) = (earlier, replace) {
        return Ok(vec![existing(scene)]);
    }
    let shaders = shadertoy::load(dirs, text, name)?;
    let screen = screen(dirs);
    let import = |shader| {
        let scene = match replace {
            true => shadertoy::replace(dirs, shader, shadertoy::download)?,
            false => shadertoy::import(dirs, shader, shadertoy::download)?,
        };
        if scene.existing {
            return Ok(existing(scene));
        }
        let check = boardmarked::scenes::find(dirs, &scene.id).and_then(|scene| render::tune(&scene, screen));
        let (check, check_failed) = match check {
            Ok(check) => (Some(check), None),
            Err(error) => (None, Some(error.to_string())),
        };
        Ok(Import { scene, check, check_failed })
    };
    shaders.iter().map(import).collect()
}
