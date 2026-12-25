//! `config.toml`, as in `docs/config.md`: the only place where settings live.
//!
//! ```no_run
//! # fn main() -> boardmarked::Result<()> {
//! let mut config = boardmarked::Config::load(&boardmarked::Dirs::from_env())?;
//! config.set("outputs.DP-1.fps", 60)?;
//! config.save()?;
//! # Ok(()) }
//! ```

use std::collections::BTreeMap;
use std::fs;
use std::io::ErrorKind;

use serde::Serialize;
use toml_edit::{Array, Document, DocumentMut, Item, Key, Table, TableLike, Value};

use crate::Dirs;
use crate::error::{Error, Result, err, toml_error};
use crate::files;
use crate::scenes::{self, Param, ParamValue, Scene};

/// The file with changes that are not saved yet. Keep it only for one change: other programs edit the file, too.
#[derive(Debug, Clone)]
pub struct Config {
    dirs: Dirs,
    saved: String,
    document: DocumentMut,
}

/// What one monitor shows and when. The rest depends on the scene: see [`SceneSettings`].
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct OutputSettings {
    pub enabled: bool,
    pub scene: Selection,
    /// Seconds before the next scene, 0 to change only by hand.
    pub every: u32,
    pub shuffle: bool,
    pub pause: Pause,
}

#[derive(Debug, Clone, PartialEq, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Selection {
    All,
    /// Ids or absolute paths, at least one.
    Scenes(Vec<String>),
}

#[derive(Debug, Clone, Copy, PartialEq, Serialize)]
#[serde(rename_all = "lowercase")]
pub enum Pause {
    Covered,
    Fullscreen,
    Never,
}

/// How a scene runs on a monitor.
#[derive(Debug, Clone, PartialEq, Serialize)]
pub struct SceneSettings {
    pub fps: f64,
    pub speed: f64,
    pub scale: f64,
    pub params: BTreeMap<String, ParamValue>,
}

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

    /// Writes the file, unless nothing changed.
    pub fn save(&mut self) -> Result<()> {
        let path = &self.dirs.config;
        let text = self.document.to_string();
        if text == self.saved {
            return Ok(());
        }
        if fs::read_to_string(path).unwrap_or_default() != self.saved {
            return err!("{} was changed by another program at the same moment; try again", path.display());
        }
        files::write(path, text.as_bytes())?;
        self.saved = text;
        Ok(())
    }

    /// The content of the file with the changes.
    pub fn text(&self) -> String {
        self.document.to_string()
    }

    /// What the file sets, as JSON.
    pub fn to_json(&self) -> serde_json::Value {
        table_to_json(self.document.as_table())
    }

    /// Whether the file itself sets the key.
    pub fn is_set(&self, key: &str) -> Result<bool> {
        Ok(self.item(&split(key)?).is_some())
    }

    /// The value in force: from the file, else what `docs/config.md` says applies without the key. `None` for the `fps`
    /// of a monitor or at the top: without it, each scene uses its own rate.
    pub fn get(&self, key: &str) -> Result<Option<Value>> {
        let path = split(key)?;
        let rule = self.rule(&path)?;
        Ok(self.checked(&path, &rule).or_else(|| match (&rule, path.as_slice()) {
            (Rule::Param(param), _) => Some(param.default.clone().into()),
            (_, [top, id, setting]) if top == "scenes" => {
                let scene = scenes::find(&self.dirs, id).ok()?;
                let settings = self.scene_settings(None, &scene);
                Some(match setting.as_str() {
                    "fps" => number(settings.fps),
                    "speed" => number(settings.speed),
                    _ => number(settings.scale),
                })
            }
            (_, [top, _, setting]) if top == "outputs" && setting != "enabled" => self.get(setting).ok()?,
            (_, path) => default(path.last()?),
        }))
    }

    /// Sets a key as it is written in the file, for example `scenes.orbits.params.color`. A string may also hold the
    /// text form of another type, as a command line gives it. A value that is not allowed changes nothing.
    pub fn set(&mut self, key: &str, value: impl Into<Value>) -> Result<()> {
        let path = split(key)?;
        let mut value =
            self.rule(&path)?.check(&self.dirs, value.into()).map_err(|error| Error::new(format!("{key}: {error}")))?;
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
                // The spaces and the comment around the value.
                *value.decor_mut() = old.decor().clone();
                *old = value;
            }
            None => {
                table.insert(name, Item::Value(value));
            }
        }
        Ok(())
    }

    /// Removes a key, or a whole table as `scenes.orbits`. Returns whether it was there.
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

    /// What applies to a monitor. A value that is not allowed counts as absent: the daemon reports it.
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

    /// How a scene runs on a monitor, or on one without settings of its own.
    pub fn scene_settings(&self, output: Option<&str>, scene: &Scene) -> SceneSettings {
        let in_scene = |key: &str, max| {
            let path = ["scenes", &scene.id, key].map(str::to_owned);
            self.checked(&path, &Rule::Number(if key == "scale" { 0.1 } else { 0.0 }, max)).as_ref().and_then(as_number)
        };
        let fps = |path: &[String]| self.checked(path, &FPS).as_ref().and_then(as_number);
        let params = scene.params.iter().map(|param| {
            let path = ["scenes", &scene.id, "params", &param.name].map(str::to_owned);
            let value = self.item(&path).and_then(Item::as_value).and_then(|value| param.check(value).ok());
            (param.name.clone(), value.unwrap_or_else(|| param.default.clone()))
        });
        SceneSettings {
            fps: output
                .and_then(|output| fps(&["outputs", output, "fps"].map(str::to_owned)))
                .or_else(|| in_scene("fps", 240.0))
                .or_else(|| fps(&["fps".to_owned()]))
                .or(scene.fps)
                .unwrap_or(30.0),
            speed: in_scene("speed", 10.0).unwrap_or(1.0),
            scale: in_scene("scale", 1.0).unwrap_or(scene.scale),
            params: params.collect(),
        }
    }

    fn item(&self, path: &[String]) -> Option<&Item> {
        path.iter().try_fold(self.document.as_item(), |item, key| item.as_table_like()?.get(key))
    }

    fn checked(&self, path: &[String], rule: &Rule) -> Option<Value> {
        rule.check(&self.dirs, self.item(path)?.as_value()?.clone()).ok()
    }

    fn rule(&self, path: &[String]) -> Result<Rule> {
        let path: Vec<&str> = path.iter().map(String::as_str).collect();
        let known = match path.as_slice() {
            ["outputs", _, "enabled"] => Some(Rule::Bool),
            ["outputs", _, key] | [key] => top_rule(key),
            ["scenes", _, "fps"] => Some(FPS),
            ["scenes", _, "speed"] => Some(Rule::Number(0.0, 10.0)),
            ["scenes", _, "scale"] => Some(Rule::Number(0.1, 1.0)),
            ["scenes", id, "params", name] => {
                let scene = scenes::find(&self.dirs, id)?;
                let names: Vec<_> = scene.params.iter().map(|param| param.name.as_str()).collect();
                match scene.params.iter().find(|param| param.name == *name) {
                    Some(param) => Some(Rule::Param(param.clone())),
                    None if names.is_empty() => return err!("scene {id:?} has no parameters"),
                    None => return err!("scene {id:?} has no parameter {name:?}, only: {}", names.join(", ")),
                }
            }
            _ => None,
        };
        if let ["scenes", id, ..] = path.as_slice() {
            scenes::find(&self.dirs, id)?;
        }
        known.ok_or_else(|| {
            Error::new(format!(
                "unknown key {:?}; the keys are scene, every, shuffle, fps, pause, outputs.NAME.(the same or enabled), \
                 scenes.ID.(fps, speed, scale) and scenes.ID.params.NAME",
                path.join(".")
            ))
        })
    }
}

enum Rule {
    Scene,
    Every,
    Bool,
    Pause,
    Number(f64, f64),
    Param(Param),
}

const FPS: Rule = Rule::Number(0.0, 240.0);

fn top_rule(key: &str) -> Option<Rule> {
    match key {
        "scene" => Some(Rule::Scene),
        "every" => Some(Rule::Every),
        "shuffle" => Some(Rule::Bool),
        "fps" => Some(FPS),
        "pause" => Some(Rule::Pause),
        _ => None,
    }
}

fn default(key: &str) -> Option<Value> {
    match key {
        "scene" => Some("terrain".into()),
        "every" => Some("30m".into()),
        "shuffle" => Some(false.into()),
        "pause" => Some("covered".into()),
        "enabled" => Some(true.into()),
        _ => None,
    }
}

impl Rule {
    /// The value as it belongs into the file.
    fn check(&self, dirs: &Dirs, value: Value) -> Result<Value> {
        let text = value.as_str().map(str::trim);
        match self {
            Rule::Scene => match (&value, text) {
                (_, Some(list)) if list.starts_with('[') => match list.parse::<Value>() {
                    Ok(list @ Value::Array(_)) => self.check(dirs, list),
                    _ => err!("cannot read the list; write it as [\"one\", \"two\"]"),
                },
                (_, Some("all")) => Ok("all".into()),
                (_, Some(id)) => scenes::find(dirs, id).map(|_| id.into()),
                (Value::Array(list), _) if !list.is_empty() => {
                    let mut ids = Array::new();
                    for id in list {
                        match id.as_str() {
                            Some(id) if scenes::valid_id(id) => ids.push(scenes::find(dirs, id)?.id),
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
            Rule::Pause => match text {
                Some(text @ ("covered" | "fullscreen" | "never")) => Ok(text.into()),
                _ => err!("use \"covered\", \"fullscreen\" or \"never\""),
            },
            Rule::Number(min, max) => match as_number(&value).or_else(|| text?.parse().ok()) {
                Some(n) if (*min..=*max).contains(&n) => Ok(number(n)),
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

/// `30`, not `30.0`, as a person writes it.
fn number(n: f64) -> Value {
    if n.fract() == 0.0 { (n as i64).into() } else { n.into() }
}

fn seconds(text: &str) -> Option<u32> {
    if text == "0" {
        return Some(0);
    }
    let unit = match text.as_bytes().last()? {
        b's' => 1,
        b'm' => 60,
        b'h' => 3600,
        _ => return None,
    };
    text[..text.len() - 1].parse::<u32>().ok()?.checked_mul(unit)
}

fn split(key: &str) -> Result<Vec<String>> {
    match Key::parse(key) {
        Ok(keys) if !keys.is_empty() => Ok(keys.iter().map(|key| key.get().to_owned()).collect()),
        _ => err!("{key:?} is not a key; write it as in the file, for example scenes.terrain.fps"),
    }
}

/// Removes only the line of a key, so that the comments above it stay. `None` when the key shares its line.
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
