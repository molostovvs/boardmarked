use std::collections::BTreeMap;
use std::path::Path;

use boardmarked::image::Part;
use boardmarked::ipc;
use boardmarked::scenes::{self, Scene};
use boardmarked::{Config, Dirs, Error, Value, files};
use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::{CallToolResult, ContentBlock};
use rmcp::{ServerHandler, ServiceExt, tool, tool_handler, tool_router};
use schemars::JsonSchema;
use serde::{Deserialize, Serialize};
use serde_json::{Value as Json, json};

use crate::actions::{self, Look};
use crate::cli::Theme;

#[derive(Clone)]
struct Server {
    dirs: Dirs,
}

pub fn serve(dirs: Dirs) -> Result<(), Error> {
    let failed = |error: &dyn std::fmt::Display| Error::new(format!("the MCP server stopped: {error}"));
    let runtime = tokio::runtime::Builder::new_current_thread().enable_all().build().map_err(|e| failed(&e))?;
    runtime.block_on(async {
        let service = Server { dirs }.serve(rmcp::transport::stdio_pipes()).await.map_err(|e| failed(&e))?;
        service.waiting().await.map_err(|e| failed(&e))?;
        Ok(())
    })
}

#[derive(Deserialize, JsonSchema)]
struct CheckScene {
    #[schemars(description = "Id from list_scenes")]
    scene: String,
    #[schemars(description = "Animation time to measure; default 10, or a moment that costs clearly more")]
    seconds: Option<f64>,
    #[schemars(
        description = "Parameter values to measure with, for example the largest number of objects: {\"count\": 300}"
    )]
    #[serde(default)]
    params: BTreeMap<String, Json>,
    #[schemars(
        description = "Measure in this theme; default the one of the wallpaper. `theme` in the answer says which"
    )]
    theme: Option<Theme>,
    #[schemars(description = "Look for jumps as at this speed, 0 to 16, default 1. Try 16: the user can set it")]
    speed: Option<f64>,
}

#[derive(Deserialize, JsonSchema)]
struct ShowScene {
    #[schemars(description = "Id from list_scenes")]
    scene: String,
    #[schemars(description = "Also return the text of scene.toml and the shaders")]
    #[serde(default)]
    files: bool,
}

#[derive(Deserialize, JsonSchema)]
struct ChangeSettings {
    #[schemars(
        description = "Settings by key, for example {\"scene\": \"orbits\", \"scenes.orbits.params.color\": \"#7aa2f7\"}"
    )]
    #[serde(default)]
    set: BTreeMap<String, Json>,
    #[schemars(description = "Keys to remove, so that their defaults apply again")]
    #[serde(default)]
    unset: Vec<String>,
}

#[derive(Deserialize, JsonSchema)]
#[serde(rename_all = "lowercase")]
enum Action {
    Next,
    Previous,
    Pause,
    Resume,
}

#[derive(Deserialize, JsonSchema)]
struct Control {
    action: Action,
    #[schemars(description = "Monitor name from status, for next and previous. Without it, all monitors change")]
    output: Option<String>,
}

#[derive(Deserialize, JsonSchema)]
struct Preview {
    #[schemars(description = "Id from list_scenes")]
    scene: String,
    #[schemars(
        description = "Another scene to draw on the right, for example the shader that this scene is a port of"
    )]
    compare: Option<String>,
    #[schemars(
        description = "Animation times, at most 6, default [5]. Each one is a row of the picture. Times 1 second apart show the \
        motion"
    )]
    #[serde(default)]
    seconds: Vec<f64>,
    #[schemars(
        description = "Width of one scene in pixels, default 960, with `compare` 768. The picture has the shape of the monitor"
    )]
    width: Option<u32>,
    #[schemars(
        description = "Draw at the size of the monitor and return only this part, WIDTHxHEIGHT+LEFT+TOP in pixels, for example \
        \"960x540+1200+300\". Shows thin lines and grain as they are on the screen"
    )]
    crop: Option<String>,
    #[schemars(description = "Parameter values to try, without saving them, for example {\"color\": \"#ff0000\"}")]
    #[serde(default)]
    params: BTreeMap<String, Json>,
    #[schemars(description = "Draw this theme; default the one of the wallpaper. The answer says which")]
    theme: Option<Theme>,
    #[schemars(
        description = "Draw as at this speed, 0 to 16, default 1. The times stay the same, but iTimeDelta grows, with which \
        scenes blur fast motion"
    )]
    speed: Option<f64>,
}

#[derive(Deserialize, JsonSchema)]
struct WriteScene {
    #[schemars(description = "Id of a scene of the user, new or existing: lowercase letters, digits and \"-\"")]
    scene: String,
    #[schemars(description = "Complete content by file name. Files that are not named here stay as they are")]
    files: BTreeMap<String, String>,
}

fn look(theme: Option<Theme>, speed: Option<f64>, params: &[(String, Value)]) -> Look<'_> {
    Look { theme: theme.map(Into::into), speed: speed.unwrap_or(actions::NORMAL_SPEED), params }
}

type Answer = Result<CallToolResult, CallToolResult>;

fn failed(error: Error) -> CallToolResult {
    CallToolResult::error(vec![ContentBlock::text(error.to_string())])
}

fn answer(value: impl Serialize) -> Answer {
    let text = serde_json::to_string(&value).expect("plain data");
    Ok(CallToolResult::success(vec![ContentBlock::text(text)]))
}

fn setting(value: &Json) -> Result<Value, Error> {
    Ok(match value {
        Json::Bool(flag) => (*flag).into(),
        Json::Number(n) => match n.as_i64() {
            Some(n) => n.into(),
            None => n.as_f64().unwrap_or(f64::NAN).into(),
        },
        Json::String(text) => text.as_str().into(),
        Json::Array(list) => Value::from_iter(list.iter().map(setting).collect::<Result<Vec<_>, _>>()?),
        Json::Null | Json::Object(_) => {
            return Err(Error::new("a value is a string, a number, true, false or a list; `unset` removes a key"));
        }
    })
}

fn settings(values: &BTreeMap<String, Json>) -> Result<Vec<(String, Value)>, Error> {
    values.iter().map(|(name, value)| Ok((name.clone(), setting(value)?))).collect()
}

fn text_files(scene: &Scene) -> BTreeMap<String, Option<String>> {
    let Ok(root) = scene.dir.canonicalize() else { return BTreeMap::new() };
    let text_or_none = |file: &Path| {
        let is_text = file.extension().is_some_and(|end| ["toml", "frag", "vert", "glsl"].iter().any(|e| end == *e));
        (is_text && files::is_inside(file, &root))
            .then(|| files::read_text(file, files::MOST_BYTES_OF_A_SHADER).ok())
            .flatten()
    };
    let name = |file: &Path| file.strip_prefix(&root).unwrap_or(file).to_string_lossy().into_owned();
    files::visible_tree(&root).files.iter().map(|file| (name(file), text_or_none(file))).collect()
}

#[tool_router]
impl Server {
    fn scene(&self, name: &str) -> Result<Scene, CallToolResult> {
        scenes::find(&self.dirs, name).map_err(failed)
    }

    #[tool(
        description = "Read this before you write a scene or port a shader: how scenes work, how to make one that looks good and \
        costs\n\
        little, how to rebuild a shader from Shadertoy, and the whole format of a scene.",
        annotations(read_only_hint = true)
    )]
    async fn guide(&self) -> Answer {
        Ok(CallToolResult::success(vec![ContentBlock::text(actions::guide())]))
    }

    #[tool(
        description = "Show what runs on each monitor with its GPU time and errors, and the user's settings.",
        annotations(read_only_hint = true)
    )]
    async fn status(&self) -> Answer {
        let settings = match Config::load(&self.dirs) {
            Ok(config) => config.to_json(),
            Err(error) => json!({ "error": error.to_string() }),
        };
        match ipc::request(&self.dirs, "status") {
            Ok(status) => answer(json!({ "running": true, "status": status, "settings": settings })),
            Err(Error::NotRunning) => answer(json!({
                "running": false,
                "note": "The wallpaper is not running. Settings and scenes can still be changed; it uses them when it starts.",
                "settings": settings,
            })),
            Err(error) => Err(failed(error)),
        }
    }

    #[tool(description = "List all scenes with description, tags and parameters.", annotations(read_only_hint = true))]
    async fn list_scenes(&self) -> Answer {
        let list = scenes::list(&self.dirs);
        let brief = |scene: &Scene| {
            let params: Vec<_> = scene.params.iter().map(|param| param.name.as_str()).collect();
            json!({
                "id": scene.id, "name": scene.name, "description": scene.description, "tags": scene.tags,
                "params": params, "editable": scene.user,
            })
        };
        let scenes: Vec<_> = list.scenes.iter().map(brief).collect();
        answer(json!({ "scenes": scenes, "broken": list.broken }))
    }

    #[tool(
        description = "Show one scene: author, license, parameters with ranges, the settings in force, and on request its files.\n\
        A parameter with `light` has two values: `params` has the one for the dark theme and `light_params` the one for \
        the light theme.",
        annotations(read_only_hint = true)
    )]
    async fn show_scene(&self, Parameters(request): Parameters<ShowScene>) -> Answer {
        let scene = self.scene(&request.scene)?;
        let settings = Config::load(&self.dirs).map_err(failed)?.scene_settings(None, &scene);
        let mut shown = json!({ "scene": scene, "settings": settings });
        if request.files {
            shown["files"] = json!(text_files(&scene));
        }
        answer(shown)
    }

    #[tool(
        description = "Change settings of the user. They apply at once. All changes of a call are saved together, or none if one \
        is\n\
        not allowed.\n\
        Keys: `scene` (an id, a list of ids to show in turn, or \"all\"), `every` (time per scene as \"90s\", \
        \"30m\", \"2h\",\n\
        or \"0\" to change only by hand), `shuffle` (true/false), `fps` (0 to 240, 0 is a still picture), `pause` \
        (\"covered\",\n\
        \"fullscreen\" or \"never\": when to stop drawing). `outputs.NAME.KEY` sets one of these for one monitor;\n\
        `outputs.NAME.enabled` = false leaves a monitor alone. `theme` (\"auto\" follows the desktop, \"dark\" or \"light\")\n\
        holds for all monitors. `scenes.ID.fps`, `scenes.ID.speed` (0 to 16, 1 is the speed of the author),\n\
        `scenes.ID.scale` (0.1 to 1, lower is cheaper and softer) and `scenes.ID.params.PARAM` belong to one \
        scene.\n\
        A parameter that has `light` in show_scene has a second value for the light theme: `scenes.ID.light_params.PARAM`.",
        annotations(idempotent_hint = true, destructive_hint = false)
    )]
    async fn change_settings(&self, Parameters(request): Parameters<ChangeSettings>) -> Answer {
        let status = actions::change(&self.dirs, |config| {
            for key in &request.unset {
                config.unset(key)?;
            }
            for (key, value) in &request.set {
                let value = setting(value).map_err(|error| Error::new(format!("{key}: {error}")))?;
                config.set(key, value)?;
            }
            Ok(())
        });
        match status.map_err(failed)? {
            Some(status) => answer(json!({ "saved": true, "errors": actions::errors(&status), "status": status })),
            None => {
                answer(json!({ "saved": true, "note": "The wallpaper is not running; it uses this when it starts." }))
            }
        }
    }

    #[tool(
        description = "Change to the next or previous scene of the list in the setting `scene`, or pause and resume drawing."
    )]
    async fn control(&self, Parameters(request): Parameters<Control>) -> Answer {
        let action = match request.action {
            Action::Next => "next",
            Action::Previous => "previous",
            Action::Pause => "pause",
            Action::Resume => "resume",
        };
        let line = match (&request.action, &request.output) {
            (Action::Next | Action::Previous, Some(output)) if !output.contains(char::is_whitespace) => {
                format!("{action} {output}")
            }
            (_, None) => action.into(),
            _ => return Err(failed(Error::new("`output` is a monitor name from status, only for next and previous"))),
        };
        answer(ipc::request(&self.dirs, &line).map_err(failed)?)
    }

    #[tool(
        description = "Draw a scene at one or several times, alone or beside another scene, and return one picture. The wallpaper \
        itself\n\
        does not change.",
        annotations(read_only_hint = true)
    )]
    async fn preview(&self, Parameters(request): Parameters<Preview>) -> Answer {
        let scene = self.scene(&request.scene)?;
        let screen @ (screen_width, screen_height) = actions::screen(&self.dirs);
        let other = request.compare.map(|name| self.scene(&name)).transpose()?;
        let scenes: Vec<_> = std::iter::once(&scene).chain(&other).collect();
        let (usual, most) = if other.is_some() { (768, 960) } else { (960, 1920) };
        let width = request.width.unwrap_or(usual).clamp(64, most);
        let crop: Option<Part> = request.crop.map(|part| part.parse()).transpose().map_err(failed)?;
        let size = match crop {
            Some(_) => actions::size_of_each(screen, scenes.len(), true),
            None => (width, (width * screen_height / screen_width).max(1)),
        };
        let params = settings(&request.params).map_err(failed)?;
        let seconds = if request.seconds.is_empty() { &[5.0] } else { &request.seconds[..] };
        if seconds.len() > 6 {
            return Err(failed(Error::new("use at most 6 times in one call")));
        }
        let look = look(request.theme, request.speed, &params);
        let (theme, picture) = actions::preview(&self.dirs, &scenes, size, crop, seconds, &look).map_err(failed)?;
        Ok(CallToolResult::success(vec![
            ContentBlock::image(base64(&picture), "image/png"),
            ContentBlock::text(format!("in the {theme} theme")),
        ]))
    }

    #[tool(
        description = "Create a scene or change files of a scene of the user, then compile and measure it. If it is on screen, \
        the\n\
        screen follows at once.\n\
        `guide` has the format. Send all files that belong together in one call. Scenes that came with boardmarked \
        cannot\n\
        be changed: read their files with show_scene and write them under a new id.",
        annotations(destructive_hint = true)
    )]
    async fn write_scene(&self, Parameters(request): Parameters<WriteScene>) -> Answer {
        let files: Vec<_> = request.files.iter().map(|(name, content)| (name.as_str(), content.as_str())).collect();
        let scene = scenes::write_files(&self.dirs, &request.scene, &files).map_err(failed)?;
        let check = actions::check(&self.dirs, &scene, None, None, &look(None, None, &[])).map_err(|error| {
            failed(Error::new(format!("the files are written to {}, but not checked: {error}", scene.dir.display())))
        })?;
        answer(json!({ "dir": scene.dir, "check": check }))
    }

    #[tool(
        description = "Compile a scene and measure it at the size of the monitor: GPU milliseconds per frame, video memory, \
        errors\n\
        with file and line, the brightness (`mean`, `peak` and `darkest`, of 255; `dark`, `dim` and `bright`, the shares \
        below a\n\
        quarter, below half and above three quarters). `scale` is the drawing scale at which the scene is cheap: if it is \
        lower\n\
        than the scale in show_scene, find a cheaper technique in `guide`. Only for a scene that came with boardmarked, \
        set\n\
        `scenes.ID.scale` to it. Check a scene that is made for both themes in both of them.",
        annotations(read_only_hint = true)
    )]
    async fn check_scene(&self, Parameters(request): Parameters<CheckScene>) -> Answer {
        let scene = self.scene(&request.scene)?;
        let params = settings(&request.params).map_err(failed)?;
        let look = look(request.theme, request.speed, &params);
        answer(actions::check(&self.dirs, &scene, None, request.seconds, &look).map_err(failed)?)
    }
}

#[tool_handler(
    name = "boardmarked",
    instructions = "boardmarked draws the animated wallpaper of this Linux desktop. A scene is a set of GLSL shaders with \
        parameters. Start with status and list_scenes, and change what is on screen with change_settings. Before you \
        write a scene or port a shader, call guide and follow it: write_scene and check_scene for errors and cost, \
        preview to look at the result, again until both are good, then change_settings to show it."
)]
impl ServerHandler for Server {}

fn base64(data: &[u8]) -> String {
    const DIGITS: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut text = String::with_capacity(data.len().div_ceil(3) * 4);
    for chunk in data.chunks(3) {
        let bits = chunk.iter().fold(0, |bits, byte| bits << 8 | *byte as usize) << (8 * (3 - chunk.len()));
        for digit in 0..4 {
            text.push(if digit <= chunk.len() { DIGITS[bits >> (18 - 6 * digit) & 63] as char } else { '=' });
        }
    }
    text
}
