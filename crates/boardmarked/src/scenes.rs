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
    pub user: bool,
    pub name: String,
    pub description: Option<String>,
    pub author: Option<String>,
    pub license: Option<String>,
    pub source: Option<String>,
    pub tags: Vec<String>,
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
    pub light: Option<ParamValue>,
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
    Color(String),
}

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

const COMPILED_SHADERS: &str = "shaders.bin";
const DAEMON_ID_BYTES: usize = 64;
const LARGEST_INT_EXACT_IN_FLOAT: f64 = 16777216.0;
const LARGEST_FLOAT: f64 = 1e30;
const MOST_BYTES_OF_A_DESCRIPTION: u64 = 1 << 20;
const MOST_PARAMS: usize = 16;
const DAEMON_PARAM_NAME_BYTES: usize = 32;

pub fn valid_id(id: &str) -> bool {
    (1..DAEMON_ID_BYTES).contains(&id.len())
        && id.bytes().all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'-')
}

pub(crate) fn not_an_id(name: &str) -> Error {
    Error::new(format!("{name:?} is not a scene id: use lowercase letters, digits and `-`"))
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

pub fn find(dirs: &Dirs, name: &str) -> Result<Scene> {
    if Path::new(name).is_absolute() {
        return read(dirs, Path::new(name));
    }
    if !valid_id(name) {
        return Err(not_an_id(name));
    }
    match [&dirs.user_scenes, &dirs.system_scenes].map(|root| root.join(name)).iter().find(|dir| dir.is_dir()) {
        Some(dir) => read(dirs, dir),
        None => err!("no scene {name:?}; `boardmarked list` shows the scenes"),
    }
}

const SMALLEST_SHADER: &str = "\
void mainImage(out vec4 fragColor, in vec2 fragCoord) {
    vec2 p = (2.0 * fragCoord - iResolution.xy) / iResolution.y;
    float d = abs(length(p) - 0.5 - 0.1 * sin(iTime));
    fragColor = vec4(vec3(0.01 / d), 1.0);
}
";

pub fn create(dirs: &Dirs, id: &str, from: Option<&Scene>) -> Result<Scene> {
    if !valid_id(id) {
        return Err(not_an_id(id));
    }
    let taken = [&dirs.user_scenes, &dirs.system_scenes].map(|root| root.join(id));
    if let Some(dir) = taken.iter().find(|dir| dir.symlink_metadata().is_ok()) {
        return err!("there is already a scene {id:?} in {}", dir.display());
    }
    let mut name: Vec<char> = id.replace('-', " ").chars().collect();
    if let Some(first) = name.first_mut() {
        *first = first.to_ascii_uppercase();
    }
    let name: String = name.into_iter().collect();
    if let Some(from) = from {
        return copy(dirs, id, &name, from);
    }
    let toml = format!("name = \"{name}\"\nfrag = \"image.frag\"\n");
    write_files(dirs, id, &[("image.frag", SMALLEST_SHADER), ("scene.toml", &toml)])
}

fn copy(dirs: &Dirs, id: &str, name: &str, from: &Scene) -> Result<Scene> {
    let read_scene = |file: &Path| Error::new(format!("cannot read {}", file.display()));
    let toml_file = from.dir.join("scene.toml");
    let text = files::read_text(&toml_file, MOST_BYTES_OF_A_DESCRIPTION).map_err(|_| read_scene(&toml_file))?;
    let mut document: DocumentMut = text.parse().map_err(|_| read_scene(&toml_file))?;
    match document.get_mut("name").and_then(|old| old.as_value_mut()) {
        Some(old) => {
            let spaces_and_comment = old.decor().clone();
            *old = name.into();
            *old.decor_mut() = spaces_and_comment;
        }
        None => {
            document.insert("name", name.into());
        }
    }
    let files: Vec<_> = files::visible_tree(&from.dir).files.into_iter().filter(|file| file.is_file()).collect();
    if let Some(file) = files.iter().find(|file| !files::is_inside(file, &from.dir)) {
        return err!("{} is a link to a file outside of the scene; put the file itself there first", file.display());
    }
    let dir = dirs.user_scenes.join(id);
    for file in files {
        let Ok(inside) = file.strip_prefix(&from.dir) else { continue };
        if [Path::new("scene.toml"), Path::new(COMPILED_SHADERS)].contains(&inside) {
            continue;
        }
        let content = fs::read(&file).map_err(|_| read_scene(&file))?;
        files::write(&dir.join(inside), &content)?;
    }
    files::write(&dir.join("scene.toml"), document.to_string().as_bytes())?;
    read(dirs, &dir)
}

pub fn write_files(dirs: &Dirs, id: &str, files: &[(&str, &str)]) -> Result<Scene> {
    if !valid_id(id) {
        return Err(not_an_id(id));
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
    let (scene_toml, named_in_it): (Vec<_>, Vec<_>) = files.iter().partition(|(file, _)| *file == "scene.toml");
    for (file, content) in named_in_it.iter().chain(&scene_toml) {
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
    #[serde(deny_unknown_fields)]
    struct FileParam {
        r#type: ParamKind,
        default: ParamValue,
        light: Option<ParamValue>,
        label: Option<String>,
        min: Option<f64>,
        max: Option<f64>,
    }

    let path = dir.join("scene.toml");
    let text = files::read_text(&path, MOST_BYTES_OF_A_DESCRIPTION).map_err(|error| match error.kind() {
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
        let Some(FileParam { r#type: kind, default, light, label, min, max }) = file.params.remove(&name) else {
            continue;
        };
        let param = Param { name, label, kind, default, light, min, max };
        params.push(param.checked().map_err(|error| Error::new(format!("{}: params.{error}", path.display())))?);
    }
    let wrong = |what: &str| err!("{}: {what}", path.display());
    if params.len() > MOST_PARAMS {
        return wrong("more than 16 parameters");
    }
    if file.fps.is_some_and(|fps| !(0.0..=240.0).contains(&fps)) {
        return wrong("fps: use a number from 0 to 240");
    }
    if file.scale.is_some_and(|scale| !(0.1..=1.0).contains(&scale)) {
        return wrong("scale: use a number from 0.1 to 1");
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
    fn checked(mut self) -> Result<Self> {
        let name = &self.name;
        let known = |c: u8| c.is_ascii_lowercase() || c.is_ascii_digit() || c == b'_';
        if !(1..DAEMON_PARAM_NAME_BYTES).contains(&name.len()) || !name.bytes().all(known) || name.contains("__") {
            return err!("{name}: a name has at most 31 lowercase letters, digits and single \"_\"");
        }
        let has_limits = self.min.is_some() || self.max.is_some();
        if has_limits && matches!(self.kind, ParamKind::Bool | ParamKind::Color) {
            return err!("{name}: only a number has min and max");
        }
        let (min, max) = self.limits();
        let widest = self.widest();
        if !(-widest..=widest).contains(&min) || !(min..=widest).contains(&max) {
            return err!("{name}: min and max go from {} to {widest}, and max is not below min", -widest);
        }
        self.default =
            self.check(&self.default.clone().into()).map_err(|e| Error::new(format!("{name}.default: {e}")))?;
        if let Some(light) = &self.light {
            self.light = Some(self.check(&light.clone().into()).map_err(|e| Error::new(format!("{name}.light: {e}")))?);
        }
        Ok(self)
    }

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
                Some(n) if self.contains(n) => Ok(ParamValue::Float(n)),
                _ => err!("use a number{}", self.range()),
            },
        }
    }

    fn contains(&self, n: f64) -> bool {
        let (min, max) = self.limits();
        (min..=max).contains(&n)
    }

    fn widest(&self) -> f64 {
        if self.kind == ParamKind::Int { LARGEST_INT_EXACT_IN_FLOAT } else { LARGEST_FLOAT }
    }

    fn limits(&self) -> (f64, f64) {
        let widest = self.widest();
        (self.min.unwrap_or(-widest), self.max.unwrap_or(widest))
    }

    fn range(&self) -> String {
        match (self.min, self.max) {
            (None, None) if self.kind == ParamKind::Float => String::new(),
            (Some(min), None) if self.kind == ParamKind::Float => format!(" of at least {min}"),
            (None, Some(max)) if self.kind == ParamKind::Float => format!(" of at most {max}"),
            _ => format!(" from {} to {}", self.limits().0, self.limits().1),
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
