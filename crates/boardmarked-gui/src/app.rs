//! What the window knows and how it changes: messages go in, [`Effect`]s come out. Nothing here waits or draws.

use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use boardmarked::config::{OutputSettings, Selection};
use boardmarked::ipc::{Output, Status};
use boardmarked::scenes::{Broken, Param, ParamKind, ParamValue};
use boardmarked::{Array, Config, Dirs, Error, Result, Scene, Value};
use iced::keyboard::key::Named;
use iced::keyboard::{self, Key};
use iced::widget::image::Handle;
use iced::{Size, window};

use crate::color::Hsv;
use crate::disk::Disk;
use crate::pictures::{self, Picture};

/// Dragging a slider writes the config file at most this often.
const WRITE_EVERY: Duration = Duration::from_millis(50);

/// Seconds between two scenes that the slider offers. The config file takes any number.
pub const PERIODS: [&str; 13] = ["0", "30s", "1m", "2m", "5m", "10m", "15m", "30m", "1h", "2h", "4h", "8h", "24h"];
pub const PAUSES: [&str; 3] = ["covered", "fullscreen", "never"];

/// Everything a hand or a key can work on.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Control {
    Page(Page),
    Monitor(Option<String>),
    Start,
    EditConfig,
    Previous,
    Next,
    Pause,
    Filter,
    Grid,
    Source,
    Folder,
    Delete,
    /// The answers to the question before a scene goes to the trash.
    Confirm,
    Keep,
    ResetScene,
    Param(String),
    /// One of [`Hsv`] of the color that is open.
    Channel(usize),
    Fps,
    Speed,
    Scale,
    Enabled,
    Show,
    Every,
    Order,
    PauseWhen,
    Follow,
}

/// A narrow window shows one of them at a time.
#[derive(Debug, Clone, Copy, PartialEq, Eq, Default)]
pub enum Page {
    #[default]
    Scenes,
    Settings,
}

#[derive(Debug, Clone)]
pub enum Message {
    Press(Control),
    Slide(Control, f64),
    Typed(Control, String),
    Reset(Control),
    /// A click on a scene.
    Pick(String),
    /// Puts a scene into the rotation or takes it out.
    Member(String),
    Key(keyboard::Event),
    Window(window::Event),
    /// Opens the directory of a scene.
    Folder(String),
    /// Asks before a scene goes to the trash.
    Delete(String),
    Trashed(String, Disk),
    Wake,
    Disk(Disk),
    /// After a write, and why it failed.
    Written(Disk, Option<Error>),
    /// `None`: no daemon runs.
    Daemon(Option<Status>),
    Answer(Result<Status>),
    Failed(String),
    Picture(String, Picture),
}

#[derive(Debug, Clone, PartialEq)]
pub enum Effect {
    Write(Edits),
    WakeAfter(Duration),
    Request(String),
    StartDaemon,
    Open(String),
    Trash(String, PathBuf),
    /// Moves the keyboard to a control and scrolls to it.
    Focus(Control),
    Blur,
    /// Asks for the size of the window.
    Measure,
    Exit,
}

/// Keys of the config file with their new values. `None` removes the key.
pub type Edits = BTreeMap<String, Option<String>>;

#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Dial {
    pub min: f64,
    pub max: f64,
    pub step: f64,
    pub value: f64,
}

/// A place in the grid: a scene, or a directory that is not one yet.
#[derive(Debug, Clone, Copy)]
pub struct Card<'a> {
    pub id: &'a str,
    pub dir: &'a Path,
    pub scene: Option<&'a Scene>,
    pub error: Option<&'a str>,
}

/// What the config file says for one monitor.
struct Resolved {
    settings: OutputSettings,
    /// The scenes of the rotation when it is a list, also with a single one in it.
    members: Option<Vec<String>>,
}

pub struct App {
    dirs: Dirs,
    /// The file with the edits that are not written yet.
    pub config: Config,
    pub config_error: Option<String>,
    /// By monitor; "" for one without settings of its own. Resolving reads scene files, too slow for every view.
    resolved: HashMap<String, Resolved>,
    pub scenes: Vec<Scene>,
    pub broken: Vec<Broken>,
    disk_at: u64,
    versions: BTreeMap<String, u64>,
    /// What appeared or changed since the window is open, the latest first, and the word for it.
    fresh: Vec<(String, &'static str)>,
    /// The scene that the window asks about before it goes to the trash.
    pub deleting: Option<(String, PathBuf)>,

    waiting: Edits,
    writing: Option<Edits>,
    written_at: Option<Instant>,
    wake_set: bool,
    /// Sent when the edits are in the file.
    request: Option<String>,
    closing: bool,

    pub daemon: Option<Status>,
    pub starting: bool,
    pub problem: Option<String>,
    pub pictures: HashMap<String, Picture>,
    /// The pictures as large as the grid shows them now.
    pub scaled: HashMap<String, Handle>,
    scaled_to: (u32, u32),
    /// GPU milliseconds of a frame, as measured the last time.
    pub costs: HashMap<String, f64>,

    /// In pixels of the screen.
    pub size: Size,
    pub scale: f32,
    pub page: Page,
    /// The settings of one monitor, or of all.
    pub monitor: Option<String>,
    pub focus: Option<Control>,
    /// The frame around the focus is for those who use the keyboard.
    by_keyboard: bool,
    /// The scene that Enter picks in the grid.
    pub cursor: Option<String>,
    pub filter: String,
    /// The color parameter whose sliders are open.
    pub color: Option<(String, Hsv)>,
    /// What is in the text field of a color while it is not a color.
    pub typing: Option<(String, String)>,
}

impl App {
    pub fn new(dirs: Dirs, disk: Disk, size: Size) -> Self {
        let mut app = App {
            config: disk.config.clone(),
            config_error: disk.config_error.clone(),
            resolved: HashMap::new(),
            scenes: disk.scenes.clone(),
            broken: disk.broken.clone(),
            versions: disk.versions.clone(),
            fresh: Vec::new(),
            deleting: None,
            disk_at: disk.at,
            dirs,
            waiting: Edits::new(),
            writing: None,
            written_at: None,
            wake_set: false,
            request: None,
            closing: false,
            daemon: None,
            starting: false,
            problem: None,
            pictures: HashMap::new(),
            scaled: HashMap::new(),
            scaled_to: (0, 0),
            costs: HashMap::new(),
            size,
            scale: 1.0,
            page: Page::default(),
            monitor: None,
            focus: None,
            by_keyboard: false,
            cursor: None,
            filter: String::new(),
            color: None,
            typing: None,
        };
        app.resolve();
        app
    }

    /// Runs after every change of the config and of the monitors.
    fn resolve(&mut self) {
        let names = self.outputs().iter().map(|output| output.name.clone()).chain([String::new()]);
        let resolve = |name: String| {
            let key = if name.is_empty() { "scene".into() } else { format!("outputs.{}.scene", quoted(&name)) };
            let list = self.config.get(&key).ok().flatten();
            let ids = |list: &Array| list.iter().filter_map(|id| Some(id.as_str()?.to_owned())).collect();
            let members = list.as_ref().and_then(Value::as_array).map(ids);
            let settings = self.config.output(&name);
            (name, Resolved { settings, members })
        };
        self.resolved = names.map(resolve).collect();
    }

    pub fn update(&mut self, message: Message, now: Instant) -> Vec<Effect> {
        use Message::{Key, Member, Pick, Press, Reset, Slide, Typed};
        match message {
            Key(keyboard::Event::KeyPressed { .. }) | Typed(..) => self.by_keyboard = true,
            Press(_) | Slide(..) | Pick(_) | Member(_) | Reset(_) => self.by_keyboard = false,
            _ => {}
        }
        match message {
            Message::Press(control) => return self.press(control, now),
            Message::Slide(control, value) => return self.slide(&control, value, now),
            Message::Typed(control, text) => return self.typed(control, text, now),
            Message::Reset(control) => return self.reset(&control, now),
            Message::Pick(id) => {
                self.focus = Some(Control::Grid);
                return self.show(&id, now);
            }
            Message::Member(id) => return self.toggle_member(&id, now),
            Message::Key(event) => return self.press_key(event, now),
            Message::Window(event) => return self.window(event, now),
            Message::Folder(id) => return self.open_folder(&id),
            Message::Delete(id) => return self.ask_to_delete(&id),
            Message::Trashed(id, disk) => {
                self.take_disk(disk);
                return self.forget(&id, now);
            }
            Message::Wake => {
                self.wake_set = false;
                return self.write(now);
            }
            Message::Disk(disk) => self.take_disk(disk),
            Message::Written(disk, error) => return self.written(disk, error, now),
            Message::Daemon(status) => self.take_status(status),
            Message::Answer(Ok(status)) => self.take_status(Some(status)),
            Message::Answer(Err(Error::NotRunning)) => {
                self.take_status(None);
                if std::mem::take(&mut self.starting) {
                    self.problem =
                        Some("boardmarked did not start. Run `boardmarkedd` in a terminal to see why.".into());
                }
            }
            Message::Answer(Err(error)) => self.problem = Some(error.to_string()),
            Message::Failed(error) => {
                self.starting = false;
                self.problem = Some(error);
            }
            Message::Picture(id, picture) => {
                self.scaled.remove(&id);
                self.pictures.insert(id, picture);
                self.scale_pictures();
            }
        }
        Vec::new()
    }

    // ---- the config file

    /// Changes keys now in the window, and in the file as soon as it may be written again.
    fn edit(&mut self, edits: impl IntoIterator<Item = (String, Option<String>)>, now: Instant) -> Vec<Effect> {
        for (key, value) in edits {
            if let Err(error) = apply(&mut self.config, &key, value.as_deref()) {
                self.problem = Some(error.to_string());
                return Vec::new();
            }
            if value.is_none() {
                let inside = format!("{key}.");
                self.waiting.retain(|other, _| !other.starts_with(&inside));
            }
            self.waiting.insert(key, value);
        }
        self.resolve();
        self.problem = None;
        self.write(now)
    }

    fn write(&mut self, now: Instant) -> Vec<Effect> {
        if self.writing.is_some() {
            return Vec::new();
        }
        if self.waiting.is_empty() {
            let request = self.request.take().map(Effect::Request);
            let exit = self.closing.then_some(Effect::Exit);
            return request.into_iter().chain(exit).collect();
        }
        let due = self.written_at.map_or(now, |last| last + WRITE_EVERY);
        if now < due && !self.closing {
            if std::mem::replace(&mut self.wake_set, true) {
                return Vec::new();
            }
            return vec![Effect::WakeAfter(due - now)];
        }
        self.written_at = Some(now);
        let edits = std::mem::take(&mut self.waiting);
        self.writing = Some(edits.clone());
        vec![Effect::Write(edits)]
    }

    fn written(&mut self, disk: Disk, error: Option<Error>, now: Instant) -> Vec<Effect> {
        self.writing = None;
        self.take_disk(disk);
        if let Some(error) = error {
            self.problem = Some(format!("Not saved: {error}"));
        }
        self.write(now)
    }

    /// Takes over what is on disk, with the edits on top that the disk does not have yet.
    fn take_disk(&mut self, disk: Disk) {
        if disk.at <= self.disk_at {
            return;
        }
        self.disk_at = disk.at;
        self.config = disk.config;
        self.config_error = disk.config_error;
        self.scenes = disk.scenes;
        self.broken = disk.broken;
        self.note_changes(disk.versions);
        for (key, value) in self.writing.iter().flatten().chain(&self.waiting) {
            // Fails when the scene of a setting is gone; the write will tell.
            let _ = apply(&mut self.config, key, value.as_deref());
        }
        self.resolve();
        if self.cursor.as_ref().is_some_and(|id| !self.versions.contains_key(id)) {
            self.cursor = None;
        }
        if self.deleting.as_ref().is_some_and(|(id, _)| !self.versions.contains_key(id)) {
            self.deleting = None;
        }
        self.pictures.retain(|id, _| self.scenes.iter().any(|scene| scene.id == *id));
        self.scaled.retain(|id, _| self.pictures.contains_key(id));
        self.scale_pictures();
        self.drop_old_color();
    }

    /// What changes while the window is open comes to the front of the grid once, and then keeps its place.
    fn note_changes(&mut self, versions: BTreeMap<String, u64>) {
        self.fresh.retain(|(id, _)| versions.contains_key(id));
        for (id, version) in &versions {
            let word = match self.versions.get(id) {
                Some(known) if known == version => continue,
                Some(_) => "changed",
                None => "new",
            };
            if self.fresh_word(id).is_none() {
                self.fresh.insert(0, (id.clone(), word));
            }
        }
        self.versions = versions;
    }

    pub fn fresh_word(&self, id: &str) -> Option<&'static str> {
        self.fresh.iter().find(|(fresh, _)| fresh == id).map(|(_, word)| *word)
    }

    /// Closes the sliders of a color that the shown scene does not have, and follows a color that changed elsewhere.
    fn drop_old_color(&mut self) {
        let Some((name, hsv)) = &self.color else { return };
        match self.dial_param(name).map(|(_, value)| value) {
            Some(ParamValue::Color(color)) if hsv.to_hex() != color => {
                self.color = Hsv::from_hex(&color).map(|hsv| (name.clone(), hsv));
            }
            Some(ParamValue::Color(_)) => {}
            _ => self.color = None,
        }
    }

    // ---- the daemon

    fn take_status(&mut self, status: Option<Status>) {
        if status.is_some() {
            self.starting = false;
        }
        if let Some(name) = &self.monitor
            && status.as_ref().is_some_and(|status| !status.outputs.iter().any(|output| output.name == *name))
        {
            self.monitor = None;
        }
        for output in status.iter().flat_map(|status| &status.outputs) {
            if let (Some(scene), Some(ms)) = (&output.scene, output.gpu_ms) {
                self.costs.insert(scene.clone(), ms);
            }
        }
        self.daemon = status;
        self.resolve();
        self.drop_old_color();
    }

    pub fn outputs(&self) -> &[Output] {
        self.daemon.as_ref().map_or(&[], |status| &status.outputs)
    }

    /// The monitor whose scene and state the window shows.
    pub fn output(&self) -> Option<&Output> {
        match &self.monitor {
            Some(name) => self.outputs().iter().find(|output| output.name == *name),
            None => self.outputs().iter().find(|output| output.state != "disabled").or(self.outputs().first()),
        }
    }

    fn output_name(&self) -> &str {
        self.output().map_or("", |output| &output.name)
    }

    pub fn paused(&self) -> bool {
        self.outputs().iter().any(|output| output.state == "paused")
    }

    /// The name of the scene that the config chooses for a monitor. With a rotation only the daemon knows.
    fn chosen(&self, output: &str) -> Option<String> {
        let shown = self.outputs().iter().find(|o| o.name == output).and_then(|o| o.scene.clone());
        match self.resolved.get(output).or(self.resolved.get(""))?.settings.scene.clone() {
            Selection::All => shown.or_else(|| Some(self.scenes.first()?.id.clone())),
            Selection::Scenes(list) if list.len() == 1 => list.into_iter().next(),
            Selection::Scenes(list) => shown.filter(|shown| list.contains(shown)).or_else(|| list.into_iter().next()),
        }
    }

    pub fn scene(&self) -> Option<&Scene> {
        let name = self.scene_name()?;
        self.scenes.iter().find(|scene| is(scene, &name))
    }

    /// As the config writes it, also when there is no such scene.
    pub fn scene_name(&self) -> Option<String> {
        self.chosen(self.output_name())
    }

    /// The monitors that show a scene.
    pub fn shown_on(&self, scene: &Scene) -> Vec<&str> {
        let on = |output: &&Output| {
            output.state != "disabled" && self.chosen(&output.name).is_some_and(|name| is(scene, &name))
        };
        self.outputs().iter().filter(on).map(|output| output.name.as_str()).collect()
    }

    // ---- scenes

    /// For the chosen monitor. For all of them, what applies to those without their own.
    fn here(&self) -> &Resolved {
        let name = match (&self.monitor, self.outputs()) {
            (Some(name), _) => name,
            (None, [one]) => &one.name,
            (None, _) => "",
        };
        self.resolved.get(name).unwrap_or_else(|| &self.resolved[""])
    }

    pub fn settings(&self) -> &OutputSettings {
        &self.here().settings
    }

    pub fn members(&self) -> Option<&[String]> {
        self.here().members.as_deref()
    }

    /// Where the settings of this monitor come from: its own table, or the top of the file.
    fn key(&self, key: &str) -> String {
        let own = |name| format!("outputs.{}.{key}", quoted(name));
        match &self.monitor {
            Some(name) => own(name),
            None => Some(own(self.output_name()))
                .filter(|own| self.outputs().len() == 1 && self.config.is_set(own).unwrap_or(false))
                .unwrap_or_else(|| key.into()),
        }
    }

    /// A setting for the chosen monitor. For all monitors it goes to the top of the file, and the monitors that have
    /// their own value lose it.
    fn set(&self, key: &str, value: String) -> Vec<(String, Option<String>)> {
        if self.monitor.is_some() {
            return vec![(self.key(key), Some(value))];
        }
        let own = self.outputs().iter().map(|output| format!("outputs.{}.{key}", quoted(&output.name)));
        let own = own.filter(|own| self.config.is_set(own).unwrap_or(false)).map(|own| (own, None));
        std::iter::once((key.to_owned(), Some(value))).chain(own).collect()
    }

    fn show(&mut self, id: &str, now: Instant) -> Vec<Effect> {
        self.cursor = Some(id.into());
        let Some(name) = self.scenes.iter().find(|scene| scene.id == id).map(|scene| self.name(scene)) else {
            return Vec::new();
        };
        let mut edits = Vec::new();
        match self.members().map(<[String]>::to_vec) {
            Some(list) if list.contains(&name) => {}
            Some(mut list) => {
                list.push(name.clone());
                edits = self.set("scene", ids(&list));
            }
            None if self.settings().scene == Selection::All => {}
            None => return self.edit(self.set("scene", name), now),
        }
        if self.daemon.is_some() {
            let output = self.monitor.iter().map(|name| format!(" {name}")).collect::<String>();
            self.request = Some(format!("show {name}{output}"));
        }
        self.edit(edits, now)
    }

    /// How the config file names a scene.
    fn name(&self, scene: &Scene) -> String {
        match self.config.get("scene") {
            Ok(Some(name)) if name.as_str().is_some_and(|name| Path::new(name) == scene.dir) => {
                scene.dir.to_string_lossy().into_owned()
            }
            _ => scene.id.clone(),
        }
    }

    fn toggle_member(&mut self, id: &str, now: Instant) -> Vec<Effect> {
        let Some(mut list) = self.members().map(<[String]>::to_vec) else { return Vec::new() };
        match list.iter().position(|member| member == id) {
            Some(_) if list.len() == 1 => return Vec::new(),
            Some(at) => {
                list.remove(at);
            }
            None => list.push(id.into()),
        }
        self.cursor = Some(id.into());
        self.edit(self.set("scene", ids(&list)), now)
    }

    /// What the grid shows: everything that matches the filter.
    pub fn cards(&self) -> Vec<Card<'_>> {
        let words: Vec<String> = self.filter.split_whitespace().map(str::to_lowercase).collect();
        let matches = |text: String| words.iter().all(|word| text.to_lowercase().contains(word));
        let scenes = self.scenes.iter().filter(|scene| {
            let author = scene.author.as_deref().unwrap_or_default();
            matches(format!("{} {} {author} {}", scene.id, scene.name, scene.tags.join(" ")))
        });
        let scenes = scenes.map(|scene| Card { id: &scene.id, dir: &scene.dir, scene: Some(scene), error: None });
        let broken = self.broken.iter().filter(|broken| matches(broken.id.clone()));
        let broken =
            broken.map(|broken| Card { id: &broken.id, dir: &broken.dir, scene: None, error: Some(&broken.error) });
        let mut cards: Vec<_> = scenes.chain(broken).collect();
        cards.sort_by_key(|card| (self.fresh.iter().position(|(id, _)| id == card.id).unwrap_or(usize::MAX), card.id));
        cards
    }

    /// The scenes that came with boardmarked stay as they are.
    pub fn is_own(&self, dir: &Path) -> bool {
        dir.starts_with(&self.dirs.user_scenes)
    }

    /// The directory of a card, when it belongs to the user.
    fn own_dir(&self, id: &str) -> Option<PathBuf> {
        let scenes = self.scenes.iter().map(|scene| (&scene.id, &scene.dir));
        let mut dirs = scenes.chain(self.broken.iter().map(|broken| (&broken.id, &broken.dir)));
        dirs.find(|(other, dir)| *other == id && self.is_own(dir)).map(|(_, dir)| dir.clone())
    }

    fn open_folder(&self, id: &str) -> Vec<Effect> {
        self.own_dir(id).map(|dir| Effect::Open(dir.to_string_lossy().into_owned())).into_iter().collect()
    }

    fn ask_to_delete(&mut self, id: &str) -> Vec<Effect> {
        let Some(dir) = self.own_dir(id) else { return Vec::new() };
        self.deleting = Some((id.into(), dir));
        self.focus = Some(Control::Confirm);
        vec![Effect::Focus(Control::Confirm)]
    }

    /// Takes a scene that is gone out of the config, unless one that came with boardmarked has the same id. Its own
    /// settings stay, for the case that it comes back from the trash.
    fn forget(&mut self, id: &str, now: Instant) -> Vec<Effect> {
        if self.versions.contains_key(id) {
            return Vec::new();
        }
        // As the file has it: for the library, a scene that does not exist is no value.
        let config = self.config.to_json();
        let monitors = config["outputs"].as_object().into_iter().flatten();
        let own = monitors.map(|(name, own)| (format!("outputs.{}.scene", quoted(name)), &own["scene"]));
        let edits: Vec<_> = std::iter::once(("scene".to_owned(), &config["scene"]))
            .chain(own)
            .filter_map(|(key, value)| {
                if value == id {
                    return Some((key, None));
                }
                let list: Vec<&str> = value.as_array()?.iter().filter_map(serde_json::Value::as_str).collect();
                let rest: Vec<String> = list.iter().filter(|member| **member != id).map(ToString::to_string).collect();
                (rest.len() < list.len()).then(|| (key, (!rest.is_empty()).then(|| ids(&rest))))
            })
            .collect();
        self.edit(edits, now)
    }

    // ---- settings of the scene and of the monitor

    fn dial_param(&self, name: &str) -> Option<(&Param, ParamValue)> {
        let scene = self.scene()?;
        let param = scene.params.iter().find(|param| param.name == name)?;
        let value = self.config.scene_settings(None, scene).params.remove(name)?;
        Some((param, value))
    }

    /// The number behind a control. A choice is the index of its option.
    pub fn dial(&self, control: &Control) -> Option<Dial> {
        let choice =
            |value: usize, count: usize| Dial { min: 0.0, max: count as f64 - 1.0, step: 1.0, value: value as f64 };
        let settings = self.settings();
        let scene = self.scene();
        let running = scene.map(|scene| self.config.scene_settings(self.output().map(|o| o.name.as_str()), scene));
        Some(match control {
            Control::Param(name) => {
                let (param, value) = self.dial_param(name)?;
                match value {
                    ParamValue::Bool(value) => choice(value.into(), 2),
                    ParamValue::Color(_) => return None,
                    ParamValue::Int(value) => range(param, value as f64, true),
                    ParamValue::Float(value) => range(param, value, param.kind == ParamKind::Int),
                }
            }
            Control::Channel(channel) => {
                Dial { min: 0.0, max: Hsv::MAX[*channel], step: 1.0, value: self.color.as_ref()?.1.0[*channel] }
            }
            Control::Fps => {
                let value = running?.fps;
                let most = self.output().map_or(60.0, |output| output.refresh.round()).min(240.0);
                Dial { min: 0.0, max: most.max(value), step: 1.0, value }
            }
            Control::Speed => {
                let value = running?.speed;
                Dial { min: 0.0, max: 4f64.max(value), step: 0.05, value }
            }
            Control::Scale => Dial { min: 0.1, max: 1.0, step: 0.05, value: running?.scale },
            Control::Enabled => choice(settings.enabled.into(), 2),
            Control::Show => choice(
                match (self.members(), &settings.scene) {
                    (Some(_), _) => 1,
                    (_, Selection::All) => 2,
                    _ => 0,
                },
                3,
            ),
            Control::Every => {
                choice(PERIODS.iter().rposition(|period| seconds(period) <= settings.every).unwrap_or(0), PERIODS.len())
            }
            Control::Order => choice(settings.shuffle.into(), 2),
            Control::PauseWhen => choice(settings.pause as usize, PAUSES.len()),
            _ => return None,
        })
    }

    /// The key of the file that a control of the scene writes.
    fn scene_key(&self, control: &Control) -> Option<String> {
        let scene = &self.scene()?.id;
        Some(match control {
            Control::Param(name) => format!("scenes.{scene}.params.{}", quoted(name)),
            Control::Channel(_) => return self.scene_key(&Control::Param(self.color.as_ref()?.0.clone())),
            Control::Fps => {
                let own = format!("outputs.{}.fps", quoted(self.output_name()));
                match self.config.is_set(&own) {
                    Ok(true) => own,
                    _ => format!("scenes.{scene}.fps"),
                }
            }
            Control::Speed => format!("scenes.{scene}.speed"),
            Control::Scale => format!("scenes.{scene}.scale"),
            _ => return None,
        })
    }

    /// Whether the user has changed what the author of the scene chose.
    pub fn is_changed(&self, control: &Control) -> bool {
        self.scene_key(control).is_some_and(|key| self.config.is_set(&key).unwrap_or(false))
    }

    pub fn is_scene_changed(&self) -> bool {
        self.scene().is_some_and(|scene| self.config.is_set(&format!("scenes.{}", scene.id)).unwrap_or(false))
    }

    /// Whether the chosen monitor has settings of its own.
    pub fn is_monitor_changed(&self) -> bool {
        let table = |name: &String| self.config.is_set(&format!("outputs.{}", quoted(name)));
        self.monitor.as_ref().is_some_and(|name| table(name).unwrap_or(false))
    }

    fn slide(&mut self, control: &Control, value: f64, now: Instant) -> Vec<Effect> {
        let Some(dial) = self.dial(control) else { return Vec::new() };
        // Steps count from 0, so that a slider from 0.1 still stops at 0.5.
        let value = ((value / dial.step).round() * dial.step).clamp(dial.min, dial.max);
        let index = value as usize;
        self.focus = Some(control.clone());
        let edits = match control {
            Control::Enabled => vec![(self.key("enabled"), Some((index == 1).to_string()))],
            Control::Show => {
                let Some(scene) = self.scene().map(|scene| self.name(scene)) else { return Vec::new() };
                self.set(
                    "scene",
                    match (index, &self.settings().scene) {
                        (0, _) => scene,
                        (1, Selection::All) => {
                            ids(&self.scenes.iter().map(|scene| scene.id.clone()).collect::<Vec<_>>())
                        }
                        (1, _) => ids(&[scene]),
                        _ => "all".into(),
                    },
                )
            }
            Control::Every => self.set("every", PERIODS[index].into()),
            Control::Order => self.set("shuffle", (index == 1).to_string()),
            Control::PauseWhen => self.set("pause", PAUSES[index].into()),
            _ => {
                let Some(key) = self.scene_key(control) else { return Vec::new() };
                let value = match control {
                    Control::Param(name) if matches!(self.dial_param(name), Some((_, ParamValue::Bool(_)))) => {
                        (index == 1).to_string()
                    }
                    Control::Channel(channel) => {
                        let Some((_, hsv)) = &mut self.color else { return Vec::new() };
                        hsv.0[*channel] = value;
                        hsv.to_hex()
                    }
                    _ => decimal(value, dial.step),
                };
                vec![(key, Some(value))]
            }
        };
        self.edit(edits, now)
    }

    fn reset(&mut self, control: &Control, now: Instant) -> Vec<Effect> {
        let key = match control {
            Control::ResetScene => self.scene().map(|scene| format!("scenes.{}", scene.id)),
            Control::Follow => self.monitor.as_ref().map(|name| format!("outputs.{}", quoted(name))),
            _ => self.scene_key(control),
        };
        self.typing = None;
        let mut effects = Vec::new();
        if let Some(key) = key.filter(|key| self.config.is_set(key).unwrap_or(false)) {
            effects = self.edit([(key, None)], now);
        }
        // Without its last key, a table of the scene only looks as if something was changed.
        if let Some(scene) = self.scene().map(|scene| scene.id.clone()) {
            let settings = self.config.to_json()["scenes"][&scene].clone();
            let is_empty = |table: &serde_json::Value| table.as_object().is_some_and(|table| table.is_empty());
            if is_empty(&settings)
                || (settings.as_object().is_some_and(|table| table.len() == 1) && is_empty(&settings["params"]))
            {
                effects.extend(self.edit([(format!("scenes.{scene}"), None)], now));
            }
        }
        self.drop_old_color();
        effects
    }

    fn typed(&mut self, control: Control, text: String, now: Instant) -> Vec<Effect> {
        self.focus = Some(control.clone());
        let name = match &control {
            Control::Filter => {
                self.filter = text;
                let first = self.cards().iter().find_map(|card| card.scene).map(|scene| scene.id.clone());
                self.cursor = first.filter(|_| !self.filter.trim().is_empty());
                return Vec::new();
            }
            Control::Param(name) => name.clone(),
            _ => return Vec::new(),
        };
        let color = if text.starts_with('#') { text.clone() } else { format!("#{text}") };
        self.typing = Some((name, text));
        match (Hsv::from_hex(&color), self.scene_key(&control)) {
            (Some(_), Some(key)) => {
                let effects = self.edit([(key, Some(color))], now);
                self.drop_old_color();
                effects
            }
            _ => Vec::new(),
        }
    }

    // ---- keyboard and buttons

    /// The controls on screen, in the order of the Tab key.
    pub fn controls(&self) -> Vec<Control> {
        use Control::*;
        let mut list = Vec::new();
        let narrow = self.is_narrow();
        if self.deleting.is_some() {
            list.extend([Confirm, Keep]);
        }
        if self.daemon.is_none() && !self.starting {
            list.push(Start);
        }
        if self.config_error().is_some() {
            list.push(EditConfig);
        }
        if self.outputs().len() > 1 {
            list.push(Monitor(None));
            list.extend(self.outputs().iter().map(|output| Monitor(Some(output.name.clone()))));
        }
        if self.can_step() {
            list.extend([Previous, Next]);
        }
        if self.daemon.is_some() {
            list.push(Pause);
        }
        if narrow {
            list.extend([Page(self::Page::Scenes), Page(self::Page::Settings)]);
        }
        if !narrow || self.page == self::Page::Scenes {
            list.extend([Filter, Grid]);
        }
        if !narrow || self.page == self::Page::Settings {
            if let Some(scene) = self.scene() {
                if scene.source.is_some() {
                    list.push(Source);
                }
                if scene.user {
                    list.extend([Folder, Delete]);
                }
                for param in &scene.params {
                    list.push(Param(param.name.clone()));
                    if self.color.as_ref().is_some_and(|(open, _)| *open == param.name) {
                        list.extend((0..3).map(Channel));
                    }
                }
                list.extend([Fps, Speed, Scale]);
                if self.is_scene_changed() {
                    list.push(ResetScene);
                }
            }
            if self.monitor.is_some() {
                list.push(Enabled);
            }
            list.push(Show);
            if self.rotates() {
                list.extend([Every, Order]);
            }
            list.push(PauseWhen);
            if self.is_monitor_changed() {
                list.push(Follow);
            }
        }
        list
    }

    pub fn shows_focus(&self, control: &Control) -> bool {
        self.by_keyboard && self.focus.as_ref() == Some(control)
    }

    pub fn is_narrow(&self) -> bool {
        self.width() < crate::view::NARROW
    }

    /// In logical units.
    pub fn width(&self) -> f32 {
        self.size.width / self.scale
    }

    pub fn rotates(&self) -> bool {
        self.members().is_some() || self.settings().scene == Selection::All
    }

    pub fn can_step(&self) -> bool {
        self.daemon.is_some() && self.rotates()
    }

    /// The error of the config file, from the daemon when it runs: it checks more than the library does.
    pub fn config_error(&self) -> Option<String> {
        let daemon = self.daemon.as_ref().and_then(|status| status.error.clone());
        self.config_error.clone().or(daemon.map(|error| format!("config.toml, {error}")))
    }

    fn press(&mut self, control: Control, now: Instant) -> Vec<Effect> {
        use Control::*;
        self.focus = Some(control.clone());
        match control {
            Page(page) => self.page = page,
            Monitor(name) => {
                self.monitor = name;
                self.drop_old_color();
            }
            Start => {
                self.starting = true;
                self.problem = None;
                return vec![Effect::StartDaemon];
            }
            EditConfig => return vec![Effect::Open(self.dirs.config.to_string_lossy().into_owned())],
            Previous | Next if self.can_step() => {
                let output = self.monitor.iter().map(|name| format!(" {name}")).collect::<String>();
                let step = if control == Next { "next" } else { "previous" };
                return vec![Effect::Request(format!("{step}{output}"))];
            }
            Pause if self.daemon.is_some() => {
                return vec![Effect::Request(if self.paused() { "resume" } else { "pause" }.into())];
            }
            Filter => return vec![Effect::Focus(control)],
            Confirm => {
                self.focus = Some(Grid);
                return self.deleting.take().map(|(id, dir)| Effect::Trash(id, dir)).into_iter().collect();
            }
            Keep => {
                self.focus = Some(Grid);
                self.deleting = None;
            }
            Grid => {
                self.enter_grid();
                if let Some(id) = self.cursor.clone() {
                    let mut effects = self.show(&id, now);
                    effects.push(Effect::Focus(Control::Grid));
                    return effects;
                }
            }
            Source => {
                return self.scene().and_then(|scene| scene.source.clone()).map(Effect::Open).into_iter().collect();
            }
            Folder | Delete => {
                let Some(id) = self.scene().map(|scene| scene.id.clone()) else { return Vec::new() };
                return if control == Folder { self.open_folder(&id) } else { self.ask_to_delete(&id) };
            }
            ResetScene | Follow => return self.reset(&control, now),
            Param(ref name) => match self.dial_param(name) {
                Some((_, ParamValue::Color(color))) => {
                    self.color = match self.color.take() {
                        Some((open, _)) if open == *name => None,
                        _ => Hsv::from_hex(&color).map(|hsv| (name.clone(), hsv)),
                    };
                }
                _ => return self.turn(&control, 1.0, now),
            },
            Enabled | Order | Show | PauseWhen => return self.turn(&control, 1.0, now),
            _ => {}
        }
        Vec::new()
    }

    /// Enter on a choice: the next option, and the first one after the last.
    fn turn(&mut self, control: &Control, by: f64, now: Instant) -> Vec<Effect> {
        match self.dial(control) {
            Some(dial) if dial.max - dial.min <= 2.0 && dial.step == 1.0 => {
                let next = if dial.value + by > dial.max { dial.min } else { dial.value + by };
                self.slide(control, next, now)
            }
            _ => Vec::new(),
        }
    }

    fn move_focus(&mut self, back: bool) -> Vec<Effect> {
        let controls = self.controls();
        let at = self.focus.as_ref().and_then(|focus| controls.iter().position(|control| control == focus));
        let next = match (at, back) {
            (None, false) => 0,
            (None, true) => controls.len() - 1,
            (Some(at), false) => (at + 1) % controls.len(),
            (Some(at), true) => (at + controls.len() - 1) % controls.len(),
        };
        self.typing = None;
        self.focus = Some(controls[next].clone());
        if self.focus == Some(Control::Grid) {
            self.enter_grid();
        }
        vec![Effect::Focus(controls[next].clone())]
    }

    fn enter_grid(&mut self) {
        let shown = self.scene().map(|scene| scene.id.clone());
        let wanted = self.cursor.take().or(shown);
        let cards = self.cards();
        let first = cards.first().map(|card| card.id.to_owned());
        self.cursor = wanted.filter(|id| cards.iter().any(|card| card.id == id)).or(first);
    }

    fn move_cursor(&mut self, by: isize) -> Vec<Effect> {
        let ids: Vec<String> = self.cards().iter().map(|card| card.id.to_owned()).collect();
        let at = self.cursor.as_ref().and_then(|cursor| ids.iter().position(|id| id == cursor));
        let Some(at) = at else {
            self.enter_grid();
            self.focus = Some(Control::Grid);
            return vec![Effect::Focus(Control::Grid)];
        };
        let next = at as isize + by;
        if (0..ids.len() as isize).contains(&next) {
            self.cursor = Some(ids[next as usize].clone());
        }
        self.focus = Some(Control::Grid);
        vec![Effect::Focus(Control::Grid)]
    }

    fn press_key(&mut self, event: keyboard::Event, now: Instant) -> Vec<Effect> {
        let keyboard::Event::KeyPressed { key, physical_key, modifiers, .. } = event else { return Vec::new() };
        // By its place on the keyboard: with a Cyrillic layout, Ctrl+Q has no "q".
        let letter = key.to_latin(physical_key);
        if modifiers.control() {
            return match letter {
                Some('q') => self.close(now),
                Some('f') => self.press(Control::Filter, now),
                _ => Vec::new(),
            };
        }
        let dial = self.focus.as_ref().and_then(|focus| Some((focus.clone(), self.dial(focus)?)));
        let columns = crate::view::columns(self) as isize;
        match (&key, dial) {
            (Key::Named(Named::Tab), _) => self.move_focus(modifiers.shift()),
            (Key::Named(Named::Escape), _) => self.escape(),
            (Key::Named(Named::Enter), _) => match self.focus.clone() {
                Some(Control::Filter) | None => self.move_cursor(0),
                Some(focus) => self.press(focus, now),
            },
            (Key::Named(Named::Space), _) => self.press_quietly(Control::Pause, now),
            (Key::Named(Named::ArrowLeft), Some((control, dial))) => self.slide(&control, dial.value - dial.step, now),
            (Key::Named(Named::ArrowRight), Some((control, dial))) => self.slide(&control, dial.value + dial.step, now),
            (Key::Named(Named::ArrowUp), Some(_)) => self.move_focus(true),
            (Key::Named(Named::ArrowDown), Some(_)) => self.move_focus(false),
            (Key::Named(Named::ArrowLeft), None) => self.move_cursor(-1),
            (Key::Named(Named::ArrowRight), None) => self.move_cursor(1),
            (Key::Named(Named::ArrowUp), None) => self.move_cursor(-columns),
            (Key::Named(Named::ArrowDown), None) => self.move_cursor(columns),
            (Key::Named(Named::Delete), _) if modifiers.shift() => match (&self.focus, self.cursor.clone()) {
                (Some(Control::Grid), Some(id)) => self.ask_to_delete(&id),
                _ => Vec::new(),
            },
            (Key::Named(Named::Delete | Named::Backspace), _) => match self.focus.clone() {
                Some(control) => self.reset(&control, now),
                None => Vec::new(),
            },
            _ if key.as_ref() == Key::Character("/") => self.press(Control::Filter, now),
            _ => match letter {
                Some('n') => self.press_quietly(Control::Next, now),
                Some('p') => self.press_quietly(Control::Previous, now),
                _ => Vec::new(),
            },
        }
    }

    /// A shortcut does not move the focus.
    fn press_quietly(&mut self, control: Control, now: Instant) -> Vec<Effect> {
        let focus = self.focus.clone();
        let effects = self.press(control, now);
        self.focus = focus;
        effects
    }

    /// Closes what is open, the last thing first.
    fn escape(&mut self) -> Vec<Effect> {
        if self.deleting.is_some() {
            return self.press(Control::Keep, Instant::now());
        }
        if self.typing.take().is_some() || self.color.take().is_some() {
            return Vec::new();
        }
        if self.problem.take().is_some() {
            return Vec::new();
        }
        self.filter.clear();
        self.focus = None;
        vec![Effect::Blur]
    }

    fn window(&mut self, event: window::Event, now: Instant) -> Vec<Effect> {
        match event {
            window::Event::Opened { size, .. } | window::Event::Resized(size) => self.size = size,
            window::Event::Rescaled(scale) => {
                self.scale = scale;
                // iced converted the size that comes with it by the scale from before.
                return vec![Effect::Measure];
            }
            window::Event::CloseRequested => return self.close(now),
            _ => {}
        }
        self.scale_pictures();
        Vec::new()
    }

    /// Ends the program after the last edit is in the file.
    fn close(&mut self, now: Instant) -> Vec<Effect> {
        self.closing = true;
        self.write(now)
    }

    fn scale_pictures(&mut self) {
        let size = crate::view::picture_size(self);
        if std::mem::replace(&mut self.scaled_to, size) != size {
            self.scaled.clear();
        }
        for (id, picture) in &self.pictures {
            if let Picture::Ready(pixels) = picture
                && !self.scaled.contains_key(id)
            {
                self.scaled.insert(id.clone(), pictures::scale(pixels, size));
            }
        }
    }
}

/// Edits hold text, which the library turns into the type of the key.
pub fn apply(config: &mut Config, key: &str, value: Option<&str>) -> Result<()> {
    match value {
        Some(value) => config.set(key, Value::from(value)),
        None => config.unset(key).map(|_| ()),
    }
}

/// Whether the config or the daemon mean this scene.
pub fn is(scene: &Scene, name: &str) -> bool {
    scene.id == name || scene.dir == Path::new(name)
}

fn ids(list: &[String]) -> String {
    let mut seen = BTreeSet::new();
    let names = list.iter().filter(|id| seen.insert(*id)).map(|id| Value::from(id.as_str()).to_string());
    format!("[{}]", names.collect::<Vec<_>>().join(", "))
}

fn quoted(name: &str) -> String {
    let bare = !name.is_empty() && name.bytes().all(|b| b.is_ascii_alphanumeric() || b == b'-' || b == b'_');
    if bare { name.into() } else { Value::from(name).to_string() }
}

fn range(param: &Param, value: f64, whole: bool) -> Dial {
    let min = param.min.unwrap_or(0.0).min(value);
    let max = param.max.unwrap_or_else(|| (min + 1.0).max(value * 4.0)).max(value);
    // 1, 2 or 5 of a power of ten, about 200 steps from end to end.
    let rough = (max - min).max(1e-6) / 200.0;
    let power = 10f64.powf(rough.log10().floor());
    let step =
        [1.0, 2.0, 5.0, 10.0].map(|n| n * power).into_iter().find(|step| *step >= rough * 0.999).unwrap_or(rough);
    Dial { min, max, step: if whole { step.round().max(1.0) } else { step }, value }
}

/// `0.35`, not `0.35000000000000003`.
pub fn decimal(value: f64, step: f64) -> String {
    let digits = (-step.log10().floor()).max(0.0) as usize;
    let text = format!("{value:.digits$}");
    match text.contains('.') {
        true => text.trim_end_matches('0').trim_end_matches('.').to_owned(),
        false => text,
    }
}

pub fn seconds(period: &str) -> u32 {
    let (number, unit) = period.split_at(period.len() - 1);
    match unit {
        "s" => number.parse().unwrap_or(0),
        "m" => number.parse::<u32>().unwrap_or(0) * 60,
        "h" => number.parse::<u32>().unwrap_or(0) * 3600,
        _ => 0,
    }
}

#[cfg(test)]
mod tests;
