use std::collections::BTreeMap;
use std::fs;
use std::io::ErrorKind;
use std::path::Path;

use serde::Serialize;
use toml_edit::{Array, Document, DocumentMut, Item, Key, Table, TableLike, Value};

use crate::error::{Error, Result, err, toml_error};
use crate::files;
use crate::scenes::{self, Param, ParamValue, Scene};
use crate::{Dirs, Theme};

#[derive(Debug, Clone)]
pub struct Config {
    dirs: Dirs,
    saved: String,
    document: DocumentMut,
}

pub struct Change {
    pub config: Config,
    pub written: bool,
}

#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct OutputSettings {
    pub enabled: bool,
    pub scene: Selection,
    pub every: u64,
    pub shuffle: bool,
    pub pause: Pause,
}

#[derive(Debug, Clone, PartialEq, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Selection {
    All,
    Scenes(Vec<String>),
}

#[derive(Debug, Clone, Copy, PartialEq, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Pause {
    Covered,
    Fullscreen,
    Never,
}

#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct SceneSettings {
    pub fps: f64,
    pub speed: f64,
    pub scale: f64,
    pub params: BTreeMap<String, ParamValue>,
    pub light_params: BTreeMap<String, ParamValue>,
}

impl SceneSettings {
    pub fn params_in(&self, theme: Theme) -> BTreeMap<String, ParamValue> {
        let mut params = self.params.clone();
        if theme == Theme::Light {
            params.extend(self.light_params.clone());
        }
        params
    }
}

pub const MAX_SPEED: f64 = 16.0;

impl Config {
    pub fn load(dirs: &Dirs) -> Result<Self> {
        let path = &dirs.config;
        let saved = match fs::read_to_string(path) {
            Ok(text) => text,
            Err(error) if error.kind() == ErrorKind::NotFound => String::new(),
            Err(error) => return err!("cannot read {}: {error}", path.display()),
        };
        let document =
            saved.parse().map_err(|e: toml_edit::TomlError| toml_error(path, &saved, e.message(), e.span()))?;
        Ok(Config { dirs: dirs.clone(), saved, document })
    }

    pub fn change(dirs: &Dirs, change: impl FnOnce(&mut Config) -> Result<()>) -> Result<Change> {
        let _until_the_end = lock_out_our_other_programs(dirs)?;
        let mut config = Config::load(dirs)?;
        change(&mut config)?;
        let written = config.save()?;
        Ok(Change { config, written })
    }

    fn save(&mut self) -> Result<bool> {
        let path = &self.dirs.config;
        let text = self.document.to_string();
        if text == self.saved {
            return Ok(false);
        }
        files::write_if(path, text.as_bytes(), || match fs::read_to_string(path).unwrap_or_default() == self.saved {
            true => Ok(()),
            false => err!("{} was changed by another program at the same moment; try again", path.display()),
        })?;
        self.saved = text;
        Ok(true)
    }

    pub fn text(&self) -> String {
        self.document.to_string()
    }

    pub fn to_json(&self) -> serde_json::Value {
        table_to_json(self.document.as_table())
    }

    pub fn is_set(&self, key: &str) -> Result<bool> {
        Ok(self.item(&split(key)?).is_some())
    }

    pub fn get(&self, key: &str) -> Result<Option<Value>> {
        let path = split(key)?;
        let rule = self.rule(&path)?;
        Ok(self.checked(&path, &rule).or_else(|| match (&rule, path.as_slice()) {
            (Rule::Param(param), _) => Some(param.default.clone().into()),
            (_, [top, id, setting]) if top == "scenes" => {
                let scene = self.find_scene(id).ok()?;
                let settings = self.scene_settings(None, &scene);
                Some(match setting.as_str() {
                    "fps" => integer_if_whole(settings.fps),
                    "speed" => integer_if_whole(settings.speed),
                    _ => integer_if_whole(settings.scale),
                })
            }
            (_, [top, _, setting]) if top == "outputs" && setting != "enabled" => self.get(setting).ok()?,
            (_, path) => default(path.last()?),
        }))
    }

    pub fn set(&mut self, key: &str, value: impl Into<Value>) -> Result<()> {
        let path = split(key)?;
        let rule = self.rule(&path)?;
        let mut value = rule
            .check(value.into())
            .and_then(|value| match rule {
                Rule::Scene => self.with_scenes_that_exist(value),
                _ => Ok(value),
            })
            .map_err(|error| Error::new(format!("{key}: {error}")))?;
        let (name, parents) = path.split_last().expect("a key has at least one part");
        let mut table: &mut dyn TableLike = self.document.as_table_mut();
        for parent in parents {
            let mut new = Table::new();
            new.set_implicit(true);
            table = match table.entry(parent).or_insert(Item::Table(new)).as_table_like_mut() {
                Some(table) => table,
                None => return err!("{key}: {parent:?} is not a table in {}", self.dirs.config.display()),
            };
        }
        match table.get_mut(name).and_then(Item::as_value_mut) {
            Some(old) => {
                let spaces_and_comment = old.decor().clone();
                *value.decor_mut() = spaces_and_comment;
                *old = value;
            }
            None => {
                table.insert(name, Item::Value(value));
            }
        }
        Ok(())
    }

    pub fn unset(&mut self, key: &str) -> Result<bool> {
        let path = split(key)?;
        let Some(item) = self.item(&path) else {
            return Ok(false);
        };
        if item.is_value()
            && let Some(text) = without_line(&self.document.to_string(), &path)
        {
            self.document = text.parse().expect("the file without one line is still valid");
            return Ok(true);
        }
        let (name, parents) = path.split_last().expect("a key has at least one part");
        let mut table: &mut dyn TableLike = self.document.as_table_mut();
        for parent in parents {
            table = table.get_mut(parent).and_then(Item::as_table_like_mut).expect("item() went the same way");
        }
        table.remove(name);
        Ok(true)
    }

    pub fn theme(&self) -> Option<Theme> {
        match self.checked(&["theme".to_owned()], &THEME)?.as_str()? {
            "dark" => Some(Theme::Dark),
            "light" => Some(Theme::Light),
            _ => None,
        }
    }

    pub fn output(&self, name: &str) -> OutputSettings {
        let path = |key: &str| ["outputs", name, key].map(str::to_owned);
        let value = |key: &str| {
            let rule = top_rule(key).expect("a key of this file");
            self.checked(&path(key), &rule)
                .or_else(|| self.checked(&[key.to_owned()], &rule))
                .or_else(|| default(key))
                .expect("every key but fps has a default")
        };
        let scene = value("scene");
        OutputSettings {
            enabled: self.checked(&path("enabled"), &Rule::Bool).and_then(|v| v.as_bool()).unwrap_or(true),
            scene: match (&scene, scene.as_str()) {
                (_, Some("all")) => Selection::All,
                (Value::Array(list), _) => {
                    Selection::Scenes(list.iter().filter_map(|id| Some(id.as_str()?.to_owned())).collect())
                }
                (_, one) => Selection::Scenes(one.map(str::to_owned).into_iter().collect()),
            },
            every: value("every").as_str().and_then(seconds).unwrap_or(0),
            shuffle: value("shuffle").as_bool().unwrap_or(false),
            pause: match value("pause").as_str() {
                Some("fullscreen") => Pause::Fullscreen,
                Some("never") => Pause::Never,
                _ => Pause::Covered,
            },
        }
    }

    pub fn scene_settings(&self, output: Option<&str>, scene: &Scene) -> SceneSettings {
        let in_scene = |key: &str, max| {
            let path = ["scenes", &scene.id, key].map(str::to_owned);
            self.checked(&path, &Rule::Number(if key == "scale" { 0.1 } else { 0.0 }, max)).as_ref().and_then(as_number)
        };
        let fps = |path: &[String]| self.checked(path, &FPS).as_ref().and_then(as_number);
        let param = |table: &str, param: &Param, default: &ParamValue| {
            let path = ["scenes", &scene.id, table, &param.name].map(str::to_owned);
            let value = self.item(&path).and_then(Item::as_value).and_then(|value| param.check(value).ok());
            (param.name.clone(), value.unwrap_or_else(|| default.clone()))
        };
        let params = scene.params.iter().map(|it| param("params", it, &it.default));
        let light_params = scene.params.iter().filter_map(|it| Some(param("light_params", it, it.light.as_ref()?)));
        SceneSettings {
            fps: output
                .and_then(|output| fps(&["outputs", output, "fps"].map(str::to_owned)))
                .or_else(|| in_scene("fps", 240.0))
                .or_else(|| fps(&["fps".to_owned()]))
                .or(scene.fps)
                .unwrap_or(30.0),
            speed: in_scene("speed", MAX_SPEED).unwrap_or(1.0),
            scale: in_scene("scale", 1.0).unwrap_or(scene.scale),
            params: params.collect(),
            light_params: light_params.collect(),
        }
    }

    fn item(&self, path: &[String]) -> Option<&Item> {
        path.iter().try_fold(self.document.as_item(), |item, key| item.as_table_like()?.get(key))
    }

    fn checked(&self, path: &[String], rule: &Rule) -> Option<Value> {
        rule.check(self.item(path)?.as_value()?.clone()).ok()
    }

    fn scenes_named_in_the_file(&self) -> Vec<&str> {
        let outputs = self.document.get("outputs").and_then(Item::as_table_like);
        let own = outputs.into_iter().flat_map(TableLike::iter).filter_map(|(_, output)| output.get("scene"));
        self.document
            .get("scene")
            .into_iter()
            .chain(own)
            .flat_map(|scene| match scene.as_array() {
                Some(list) => list.iter().filter_map(Value::as_str).collect(),
                None => scene.as_str().into_iter().collect::<Vec<_>>(),
            })
            .collect()
    }

    fn with_scenes_that_exist(&self, value: Value) -> Result<Value> {
        let known = self.scenes_named_in_the_file();
        match &value {
            Value::Array(list) => {
                let new = list.iter().filter_map(Value::as_str).filter(|id| !known.contains(id));
                new.map(|id| scenes::find(&self.dirs, id)).collect::<Result<Vec<_>>>()?;
            }
            one => match one.as_str() {
                None | Some("all") => {}
                Some(name) => {
                    scenes::find(&self.dirs, name)?;
                }
            },
        }
        Ok(value)
    }

    pub fn find_scene(&self, id: &str) -> Result<Scene> {
        let is_its_directory =
            |name: &&str| Path::new(name).is_absolute() && Path::new(name).file_name() == Some(id.as_ref());
        let elsewhere = self.scenes_named_in_the_file().into_iter().find(is_its_directory);
        scenes::find(&self.dirs, elsewhere.unwrap_or(id))
    }

    fn rule(&self, path: &[String]) -> Result<Rule> {
        let path: Vec<&str> = path.iter().map(String::as_str).collect();
        let known = match path.as_slice() {
            ["outputs", _, "enabled"] => Some(Rule::Bool),
            ["theme"] => Some(THEME),
            ["outputs", _, key] | [key] => top_rule(key),
            ["scenes", _, "fps"] => Some(FPS),
            ["scenes", _, "speed"] => Some(Rule::Number(0.0, MAX_SPEED)),
            ["scenes", _, "scale"] => Some(Rule::Number(0.1, 1.0)),
            ["scenes", id, table @ ("params" | "light_params"), name] => {
                let scene = self.find_scene(id)?;
                let names: Vec<_> = scene.params.iter().map(|param| param.name.clone()).collect();
                let Some(param) = scene.params.into_iter().find(|param| param.name == *name) else {
                    return match names.as_slice() {
                        [] => err!("scene {id:?} has no parameters"),
                        names => err!("scene {id:?} has no parameter {name:?}, only: {}", names.join(", ")),
                    };
                };
                match (*table, param.light.clone()) {
                    ("params", _) => Some(Rule::Param(param)),
                    (_, Some(light)) => Some(Rule::Param(Param { default: light, ..param })),
                    (_, None) => {
                        return err!("{name:?} has one value for both themes: use scenes.{id}.params.{name}");
                    }
                }
            }
            _ => None,
        };
        if let ["scenes", id, ..] = path.as_slice() {
            self.find_scene(id)?;
        }
        known.ok_or_else(|| {
            Error::new(format!(
                "unknown key {:?}; the keys are scene, every, shuffle, fps, pause, theme, \
                 outputs.NAME.(scene, every, shuffle, fps, pause, enabled), scenes.ID.(fps, speed, scale), \
                 scenes.ID.params.NAME and scenes.ID.light_params.NAME",
                path.join(".")
            ))
        })
    }
}

fn lock_out_our_other_programs(dirs: &Dirs) -> Result<Option<fs::File>> {
    let Some(directory) = dirs.config.parent() else { return Ok(None) };
    fs::create_dir_all(directory)
        .and_then(|()| fs::File::open(directory))
        .map(|lock| lock.lock().is_ok().then_some(lock))
        .map_err(|error| Error::new(format!("cannot open {}: {error}", directory.display())))
}

enum Rule {
    Scene,
    Every,
    Bool,
    OneOf([&'static str; 3]),
    Number(f64, f64),
    Param(Param),
}

const FPS: Rule = Rule::Number(0.0, 240.0);
const PAUSE: Rule = Rule::OneOf(["covered", "fullscreen", "never"]);
const THEME: Rule = Rule::OneOf(["auto", "dark", "light"]);

fn top_rule(key: &str) -> Option<Rule> {
    match key {
        "scene" => Some(Rule::Scene),
        "every" => Some(Rule::Every),
        "shuffle" => Some(Rule::Bool),
        "fps" => Some(FPS),
        "pause" => Some(PAUSE),
        _ => None,
    }
}

fn default(key: &str) -> Option<Value> {
    match key {
        "scene" => Some("terrain".into()),
        "every" => Some("30m".into()),
        "shuffle" => Some(false.into()),
        "pause" => Some("covered".into()),
        "theme" => Some("auto".into()),
        "enabled" => Some(true.into()),
        _ => None,
    }
}

impl Rule {
    fn check(&self, value: Value) -> Result<Value> {
        let text = value.as_str().map(str::trim);
        match self {
            Rule::Scene => match (&value, text) {
                (_, Some(list)) if list.starts_with('[') => match list.parse::<Value>() {
                    Ok(list @ Value::Array(_)) => self.check(list),
                    _ => err!("cannot read the list; write it as [\"one\", \"two\"]"),
                },
                (_, Some("all")) => Ok("all".into()),
                (_, Some(name)) if scenes::valid_id(name) || Path::new(name).is_absolute() => Ok(name.into()),
                (_, Some(name)) => Err(scenes::not_an_id(name)),
                (Value::Array(list), _) if !list.is_empty() => {
                    let mut ids = Array::new();
                    for id in list {
                        match id.as_str() {
                            Some(id) if scenes::valid_id(id) => ids.push(id),
                            _ => return err!("a list can only hold scene ids, not {}", id.to_string().trim()),
                        }
                    }
                    Ok(ids.into())
                }
                _ => err!("use a scene id, a list of ids, \"all\" or an absolute path"),
            },
            Rule::Every => match (text, value.as_integer()) {
                (_, Some(0)) => Ok("0".into()),
                (Some(text), _) if seconds(text).is_some() => Ok(text.into()),
                _ => err!("use a number with s, m or h, for example \"90s\", or \"0\" to change only by hand"),
            },
            Rule::Bool => match value.as_bool().or_else(|| text?.parse().ok()) {
                Some(value) => Ok(value.into()),
                None => err!("use true or false"),
            },
            Rule::OneOf(words @ [first, second, third]) => match text {
                Some(text) if words.contains(&text) => Ok(text.into()),
                _ => err!("use {first:?}, {second:?} or {third:?}"),
            },
            Rule::Number(min, max) => match as_number(&value).or_else(|| text?.parse().ok()) {
                Some(n) if (*min..=*max).contains(&n) => Ok(integer_if_whole(n)),
                _ => err!("use a number from {min} to {max}"),
            },
            Rule::Param(param) => param.check(&value).map(Value::from),
        }
    }
}

fn table_to_json(table: &dyn TableLike) -> serde_json::Value {
    let item = |item: &Item| match item.as_table_like() {
        Some(table) => Some(table_to_json(table)),
        None => item.as_value().map(to_json),
    };
    table.iter().filter_map(|(key, value)| Some((key.to_owned(), item(value)?))).collect()
}

pub fn to_json(value: &Value) -> serde_json::Value {
    match value {
        Value::String(text) => text.value().as_str().into(),
        Value::Integer(n) => (*n.value()).into(),
        Value::Float(n) => (*n.value()).into(),
        Value::Boolean(flag) => (*flag.value()).into(),
        Value::Datetime(date) => date.value().to_string().into(),
        Value::Array(list) => list.iter().map(to_json).collect(),
        Value::InlineTable(table) => table_to_json(table),
    }
}

fn as_number(value: &Value) -> Option<f64> {
    value.as_float().or(value.as_integer().map(|n| n as f64))
}

fn integer_if_whole(n: f64) -> Value {
    if n.fract() == 0.0 { (n as i64).into() } else { n.into() }
}

const MOST_DIGITS_OF_A_TIME: usize = 9;

fn seconds(text: &str) -> Option<u64> {
    if text == "0" {
        return Some(0);
    }
    let unit = match text.as_bytes().last()? {
        b's' => 1,
        b'm' => 60,
        b'h' => 3600,
        _ => return None,
    };
    let digits = &text[..text.len() - 1];
    if digits.len() > MOST_DIGITS_OF_A_TIME || !digits.bytes().all(|digit| digit.is_ascii_digit()) {
        return None;
    }
    Some(digits.parse::<u64>().ok()? * unit)
}

fn split(key: &str) -> Result<Vec<String>> {
    match Key::parse(key) {
        Ok(keys) if !keys.is_empty() => Ok(keys.iter().map(|key| key.get().to_owned()).collect()),
        _ => err!("{key:?} is not a key; write it as in the file, for example scenes.terrain.fps"),
    }
}

fn without_line(text: &str, path: &[String]) -> Option<String> {
    let document = Document::parse(text).ok()?;
    let (name, parents) = path.split_last()?;
    let table = parents.iter().try_fold(document.as_table(), |table, key| table.get(key)?.as_table())?;
    let (key, item) = table.get_key_value(name)?;
    let (start, end) = (key.span()?.start, item.span()?.end);
    let start = text[..start].rfind('\n').map_or(0, |i| i + 1);
    let end = text[end..].find('\n').map_or(text.len(), |i| end + i + 1);
    Some(format!("{}{}", &text[..start], &text[end..]))
}
