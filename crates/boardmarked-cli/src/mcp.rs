//! The MCP server: the same actions as the command, described for an agent that does not know boardmarked.

use std::collections::BTreeMap;
use std::fs;

use boardmarked::ipc;
use boardmarked::scenes::{self, Scene};
use boardmarked::{Config, Dirs, Error, Value};
use rmcp::handler::server::wrapper::Parameters;
use rmcp::model::{CallToolResult, ContentBlock};
use rmcp::{ServerHandler, ServiceExt, tool, tool_handler, tool_router};
use schemars::JsonSchema;
use serde::{Deserialize, Serialize};
use serde_json::{Value as Json, json};

use crate::actions;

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
struct SceneName {
    /// Id from list_scenes
    scene: String,
}

#[derive(Deserialize, JsonSchema)]
struct ShowScene {
    /// Id from list_scenes
    scene: String,
    /// Also return the text of scene.toml and the shaders
    #[serde(default)]
    files: bool,
}

#[derive(Deserialize, JsonSchema)]
struct ChangeSettings {
    /// Settings by key, for example {"scene": "orbits", "scenes.orbits.params.color": "#7aa2f7"}
    #[serde(default)]
    set: BTreeMap<String, Json>,
    /// Keys to remove, so that their defaults apply again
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
    /// Monitor name from status, for next and previous. Without it, all monitors change
    output: Option<String>,
}

#[derive(Deserialize, JsonSchema)]
struct Preview {
    /// Id from list_scenes
    scene: String,
    /// Animation time in seconds, default 5. Compare two times to see the motion
    seconds: Option<f64>,
    /// Picture width in pixels, default 960. The picture has the shape of the monitor
    width: Option<u32>,
    /// Parameter values to try, without saving them, for example {"color": "#ff0000"}
    #[serde(default)]
    params: BTreeMap<String, Json>,
}

#[derive(Deserialize, JsonSchema)]
struct WriteScene {
    /// Id of a scene of the user, new or existing: lowercase letters, digits and "-"
    scene: String,
    /// Complete content by file name. Files that are not named here stay as they are
    files: BTreeMap<String, String>,
}

#[derive(Deserialize, JsonSchema)]
struct ImportShader {
    /// Path of a file with shader JSON from Shadertoy or GLSL code with mainImage, the text itself, or a Shadertoy link
    source: String,
    /// Name of the scene, for GLSL code that has none
    name: Option<String>,
    /// Import a shader of Shadertoy again and lose every change in its scene. Only when the user wants that
    #[serde(default)]
    replace: bool,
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

#[tool_router]
impl Server {
    fn scene(&self, name: &str) -> Result<Scene, CallToolResult> {
        scenes::find(&self.dirs, name).map_err(failed)
    }

    /// Show what runs on each monitor with its GPU time and errors, and the user's settings.
    #[tool(annotations(read_only_hint = true))]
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

    /// List all scenes with description, tags and parameters.
    #[tool(annotations(read_only_hint = true))]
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

    /// Show one scene: author, license, parameters with ranges, the settings in force, and on request its files.
    #[tool(annotations(read_only_hint = true))]
    async fn show_scene(&self, Parameters(request): Parameters<ShowScene>) -> Answer {
        let scene = self.scene(&request.scene)?;
        let settings = Config::load(&self.dirs).map_err(failed)?.scene_settings(None, &scene);
        let mut files = BTreeMap::new();
        if request.files {
            for entry in fs::read_dir(&scene.dir).into_iter().flatten().flatten() {
                let name = entry.file_name().to_string_lossy().into_owned();
                let text = [".toml", ".frag", ".vert", ".glsl"].iter().any(|end| name.ends_with(end));
                // Images and compiled files are not text; their names are enough.
                let content = if text { fs::read_to_string(entry.path()).ok() } else { None };
                files.insert(name, content);
            }
        }
        let mut shown = json!({ "scene": scene, "settings": settings });
        if request.files {
            shown["files"] = json!(files);
        }
        answer(shown)
    }

    /// Change settings of the user. They apply at once. All changes of a call are saved together, or none if one is
    /// not allowed.
    ///
    /// Keys: `scene` (an id, a list of ids to show in turn, or "all"), `every` (time per scene as "90s", "30m", "2h",
    /// or "0" to change only by hand), `shuffle` (true/false), `fps` (0 to 240, 0 is a still picture), `pause` ("covered",
    /// "fullscreen" or "never": when to stop drawing). `outputs.NAME.KEY` sets one of these for one monitor;
    /// `outputs.NAME.enabled` = false leaves a monitor alone. `scenes.ID.fps`, `scenes.ID.speed` (0 to 10),
    /// `scenes.ID.scale` (0.1 to 1, lower is cheaper and softer) and `scenes.ID.params.PARAM` belong to one scene.
    #[tool(annotations(idempotent_hint = true, destructive_hint = false))]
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

    /// Change to the next or previous scene of the list in the setting `scene`, or pause and resume drawing.
    #[tool]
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

    /// Draw one frame of a scene and return the picture. The wallpaper itself does not change.
    #[tool(annotations(read_only_hint = true))]
    async fn preview(&self, Parameters(request): Parameters<Preview>) -> Answer {
        let scene = self.scene(&request.scene)?;
        let (screen_width, screen_height) = actions::screen(&self.dirs).unwrap_or((16, 9));
        let width = request.width.unwrap_or(960).clamp(64, 1920);
        let size = (width, (width * screen_height / screen_width).max(1));
        let params = request.params.iter().map(|(name, value)| Ok((name.clone(), setting(value)?)));
        let params = params.collect::<Result<Vec<_>, _>>().map_err(failed)?;
        let seconds = request.seconds.unwrap_or(5.0);
        let picture = actions::preview(&self.dirs, &scene, size, seconds, &params).map_err(failed)?;
        Ok(CallToolResult::success(vec![ContentBlock::image(base64(&picture), "image/png")]))
    }

    /// Create a scene or change files of a scene of the user, then compile and measure it. If it is on screen, the
    /// screen follows at once.
    ///
    /// The smallest scene is `scene.toml` with the lines `name = "Pulse"` and `frag = "image.frag"`, and `image.frag`
    /// with `void mainImage(out vec4 fragColor, in vec2 fragCoord)` as on Shadertoy (iTime, iResolution, iFrame).
    /// A parameter that the user can set is a table in scene.toml, for example
    /// `[params.color]` `type = "color"` `default = "#7aa2f7"`, or `type = "float"` (also "int") with `min` and `max`,
    /// or `type = "bool"`. The shader reads it as `param_color`. Scenes that came with boardmarked cannot be changed: read their files with
    /// show_scene and write them under a new id.
    #[tool(annotations(destructive_hint = true))]
    async fn write_scene(&self, Parameters(request): Parameters<WriteScene>) -> Answer {
        let files: Vec<_> = request.files.iter().map(|(name, content)| (name.as_str(), content.as_str())).collect();
        let scene = scenes::write_files(&self.dirs, &request.scene, &files).map_err(failed)?;
        let check = actions::check(&self.dirs, &scene, None).map_err(|error| {
            failed(Error::new(format!("the files are written to {}, but not checked: {error}", scene.dir.display())))
        })?;
        answer(json!({ "dir": scene.dir, "check": check }))
    }

    /// Compile a scene and measure it at the size of the monitor: GPU milliseconds per frame, video memory, errors
    /// with file and line. `scale` is the drawing scale at which the scene is cheap: if it is lower than the scale in
    /// show_scene, set `scenes.ID.scale` to it.
    #[tool(annotations(read_only_hint = true))]
    async fn check_scene(&self, Parameters(request): Parameters<SceneName>) -> Answer {
        let scene = self.scene(&request.scene)?;
        answer(actions::check(&self.dirs, &scene, None).map_err(failed)?)
    }

    /// Make a scene from a Shadertoy shader, then compile and measure it. `notes` in the answer say what was replaced
    /// and may look different. `existing` = true: this shader was imported before, and its scene stays as it is.
    ///
    /// A link uses the Shadertoy.com API and works only with an API key of the user. Without one, pass the JSON or the
    /// code, or a file with it. Show the scene afterwards with change_settings.
    #[tool]
    async fn import_shader(&self, Parameters(request): Parameters<ImportShader>) -> Answer {
        let ImportShader { source, name, replace } = request;
        answer(actions::import(&self.dirs, &source, name.as_deref(), replace).map_err(failed)?)
    }
}

#[tool_handler(
    name = "boardmarked",
    instructions = "boardmarked draws the animated wallpaper of this Linux desktop. A scene is a set of GLSL shaders with \
        parameters. Start with status and list_scenes. Change what is on screen with change_settings and look at the \
        result with preview. For a new look, write_scene or import_shader, then correct what check reports and look at \
        previews at two times. A wallpaper sits behind windows and draws all day: keep it calm, dark enough for text on \
        top, and below 1 ms of GPU time per frame."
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
