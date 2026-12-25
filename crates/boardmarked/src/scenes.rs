//! Scenes on disk, as in `docs/scenes.md`.

use std::collections::{BTreeMap, HashMap};
use std::fs;
use std::io::ErrorKind;
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

use toml_edit::{DocumentMut, Value};

use crate::Dirs;
use crate::error::{Error, Result, err, toml_error};
use crate::files;

#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct Scene {
    pub id: String,
    pub dir: PathBuf,
    /// In the user's directory, so it may be edited. Otherwise it came with boardmarked.
    pub user: bool,
    pub name: String,
    pub description: Option<String>,
    pub author: Option<String>,
    pub license: Option<String>,
    pub source: Option<String>,
    pub tags: Vec<String>,
    /// The rate its author chose.
    pub fps: Option<f64>,
    pub scale: f64,
    pub params: Vec<Param>,
}

#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct Param {
    pub name: String,
    pub label: Option<String>,
    #[serde(rename = "type")]
    pub kind: ParamKind,
    pub default: ParamValue,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub min: Option<f64>,
    #[serde(skip_serializing_if = "Option::is_none")]
    pub max: Option<f64>,
}

#[derive(Debug, Clone, Copy, PartialEq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub enum ParamKind {
    Float,
    Int,
    Bool,
    Color,
}

#[derive(Debug, Clone, PartialEq, Serialize, Deserialize)]
#[serde(untagged)]
pub enum ParamValue {
    Bool(bool),
    Int(i64),
    Float(f64),
    /// `#rrggbb`
    Color(String),
}

/// Every scene, sorted by id, and what is wrong with the directories that are not one.
#[derive(Debug, Clone, Default, Serialize)]
pub struct List {
    pub scenes: Vec<Scene>,
    pub broken: Vec<Broken>,
}

#[derive(Debug, Clone, Serialize)]
pub struct Broken {
    pub id: String,
    pub dir: PathBuf,
    pub error: String,
}

pub fn valid_id(id: &str) -> bool {
    // The daemon keeps an id in 64 bytes.
    (1..64).contains(&id.len()) && id.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'-')
}

pub fn list(dirs: &Dirs) -> List {
    let mut found = BTreeMap::new();
    for root in [&dirs.system_scenes, &dirs.user_scenes] {
        for entry in fs::read_dir(root).into_iter().flatten().flatten() {
            let id = entry.file_name().to_string_lossy().into_owned();
            if valid_id(&id) && entry.path().is_dir() {
                found.insert(id, entry.path());
            }
        }
    }
    let mut list = List::default();
    for (id, dir) in found {
        match read(dirs, &dir) {
            Ok(scene) => list.scenes.push(scene),
            Err(error) => list.broken.push(Broken { id, dir, error: error.to_string() }),
        }
    }
    list
}

/// Finds a scene by its id or by the absolute path of its directory.
pub fn find(dirs: &Dirs, name: &str) -> Result<Scene> {
    if Path::new(name).is_absolute() {
        return read(dirs, Path::new(name));
    }
    if !valid_id(name) {
        return err!("{name:?} is not a scene id: use lowercase letters, digits and `-`");
    }
    match [&dirs.user_scenes, &dirs.system_scenes].map(|root| root.join(name)).iter().find(|dir| dir.is_dir()) {
        Some(dir) => read(dirs, dir),
        None => err!("no scene {name:?}; `boardmarked list` shows the scenes"),
    }
}

/// The smallest scene of `docs/scenes.md`.
const SMALLEST: &str = "\
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float d = abs(length(p) - 0.5 - 0.1 * sin(iTime));
    fragColor = vec4(vec3(0.01 / d), 1.0);
}
";

/// Makes a new scene of the user from the smallest example.
pub fn create(dirs: &Dirs, id: &str) -> Result<Scene> {
    if let Ok(scene) = find(dirs, id) {
        return err!("there is already a scene {id:?} in {}", scene.dir.display());
    }
    let mut name: Vec<char> = id.replace('-', " ").chars().collect();
    if let Some(first) = name.first_mut() {
        *first = first.to_ascii_uppercase();
    }
    let toml = format!("name = \"{}\"\nfrag = \"image.frag\"\n", name.iter().collect::<String>());
    write_files(dirs, id, &[("image.frag", SMALLEST), ("scene.toml", &toml)])
}

/// Writes text files of a scene of the user and never anything outside of its directory, so that a program may pass
/// on names it got from somewhere else.
pub fn write_files(dirs: &Dirs, id: &str, files: &[(&str, &str)]) -> Result<Scene> {
    if !valid_id(id) {
        return err!("{id:?} is not a scene id: use lowercase letters, digits and `-`");
    }
    let dir = dirs.user_scenes.join(id);
    if dir.is_symlink() {
        return err!("{} is a link; change the files where it points to", dir.display());
    }
    for (file, _) in files {
        let plain = file.bytes().all(|b| b.is_ascii_alphanumeric() || b"-_.".contains(&b)) && !file.starts_with('.');
        if !plain || !["toml", "frag", "vert", "glsl"].iter().any(|end| file.ends_with(&format!(".{end}"))) {
            return err!(
                "{file:?} is not a file of a scene; use scene.toml or a plain name with .frag, .vert or .glsl"
            );
        }
        if dir.join(file).is_symlink() {
            return err!("{} is a link; change the file where it points to", dir.join(file).display());
        }
    }
    let new = !dir.join("scene.toml").exists();
    if new && dirs.system_scenes.join(id).exists() {
        return err!("{id:?} came with boardmarked and stays as it is; write the changed copy under a new id");
    }
    if new && !files.iter().any(|(file, _)| *file == "scene.toml") {
        return err!("there is no scene {id:?} of the user yet; a new one needs a scene.toml, too");
    }
    // `scene.toml` comes last, because it names the other files.
    let (toml, shaders): (Vec<_>, Vec<_>) = files.iter().partition(|(file, _)| *file == "scene.toml");
    for (file, content) in shaders.iter().chain(&toml) {
        files::write(&dir.join(file), content.as_bytes())?;
    }
    read(dirs, &dir)
}

fn read(dirs: &Dirs, dir: &Path) -> Result<Scene> {
    #[derive(Deserialize)]
    struct File {
        name: Option<String>,
        description: Option<String>,
        author: Option<String>,
        license: Option<String>,
        source: Option<String>,
        #[serde(default)]
        tags: Vec<String>,
        fps: Option<f64>,
        scale: Option<f64>,
        #[serde(default)]
        params: HashMap<String, FileParam>,
    }
    #[derive(Deserialize)]
    struct FileParam {
        r#type: ParamKind,
        default: ParamValue,
        label: Option<String>,
        min: Option<f64>,
        max: Option<f64>,
    }

    let path = dir.join("scene.toml");
    let text = fs::read_to_string(&path).map_err(|error| match error.kind() {
        ErrorKind::NotFound => Error::new(format!("{} is not a scene: it has no scene.toml", dir.display())),
        _ => Error::new(format!("{}: {error}", path.display())),
    })?;
    let invalid = |error: toml_edit::TomlError| toml_error(&path, &text, error.message(), error.span());
    let document: DocumentMut = text.parse().map_err(invalid)?;
    let order: Vec<String> = match document.get("params").and_then(|params| params.as_table_like()) {
        Some(params) => params.iter().map(|(name, _)| name.to_owned()).collect(),
        None => Vec::new(),
    };
    let mut file: File =
        toml_edit::de::from_str(&text).map_err(|error| toml_error(&path, &text, error.message(), error.span()))?;

    let id = dir.file_name().unwrap_or_default().to_string_lossy().into_owned();
    let mut params = Vec::new();
    for name in order {
        let Some(FileParam { r#type: kind, default, label, min, max }) = file.params.remove(&name) else { continue };
        let mut param = Param { name, label, kind, default: ParamValue::Bool(false), min, max };
        param.default = param
            .check(&default.into())
            .map_err(|error| Error::new(format!("{}: params.{}.default: {error}", path.display(), param.name)))?;
        params.push(param);
    }
    Ok(Scene {
        name: file.name.unwrap_or_else(|| id.clone()),
        id,
        user: dir.starts_with(&dirs.user_scenes),
        dir: dir.to_path_buf(),
        description: file.description,
        author: file.author,
        license: file.license,
        source: file.source,
        tags: file.tags,
        fps: file.fps,
        scale: file.scale.unwrap_or(1.0),
        params,
    })
}

impl Param {
    /// Reads a value for this parameter, also from its text form, as a command line gives it.
    pub fn check(&self, value: &Value) -> Result<ParamValue> {
        let text = value.as_str().map(str::trim);
        let number = value.as_float().or(value.as_integer().map(|n| n as f64)).or_else(|| text?.parse().ok());
        match self.kind {
            ParamKind::Bool => match value.as_bool().or_else(|| text?.parse().ok()) {
                Some(value) => Ok(ParamValue::Bool(value)),
                None => err!("use true or false"),
            },
            ParamKind::Color => match text {
                Some(color) if is_color(color) => Ok(ParamValue::Color(color.to_ascii_lowercase())),
                _ => err!("use a color as \"#rrggbb\""),
            },
            ParamKind::Int => match number {
                Some(n) if n.fract() == 0.0 && self.contains(n) => Ok(ParamValue::Int(n as i64)),
                _ => err!("use a whole number{}", self.range()),
            },
            ParamKind::Float => match number {
                Some(n) if n.is_finite() && self.contains(n) => Ok(ParamValue::Float(n)),
                _ => err!("use a number{}", self.range()),
            },
        }
    }

    fn contains(&self, n: f64) -> bool {
        self.min.is_none_or(|min| n >= min) && self.max.is_none_or(|max| n <= max)
    }

    fn range(&self) -> String {
        match (self.min, self.max) {
            (Some(min), Some(max)) => format!(" from {min} to {max}"),
            (Some(min), None) => format!(" of at least {min}"),
            (None, Some(max)) => format!(" of at most {max}"),
            (None, None) => String::new(),
        }
    }
}

fn is_color(text: &str) -> bool {
    text.strip_prefix('#').is_some_and(|hex| hex.len() == 6 && hex.bytes().all(|b| b.is_ascii_hexdigit()))
}

impl From<ParamValue> for Value {
    fn from(value: ParamValue) -> Self {
        match value {
            ParamValue::Bool(value) => value.into(),
            ParamValue::Int(value) => value.into(),
            ParamValue::Float(value) => value.into(),
            ParamValue::Color(value) => value.into(),
        }
    }
}
