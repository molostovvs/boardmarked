use std::collections::{BTreeMap, BTreeSet, HashMap};
use std::path::{Path, PathBuf};
use std::time::{Duration, Instant};

use boardmarked::config::{MAX_SPEED, OutputSettings, Selection};
use boardmarked::ipc::{Output, Status};
use boardmarked::scenes::{Broken, Param, ParamKind, ParamValue};
use boardmarked::{Array, Config, Dirs, Error, Result, Scene, Theme, Value};
use iced::keyboard::key::Named;
use iced::keyboard::{self, Key};
use iced::widget::image::Handle;
use iced::{Size, window};

use crate::color::Hsv;
use crate::disk::Disk;
use crate::pictures::{self, Picture};

const STEPS_OF_A_SLIDER: f64 = 200.0;
const LONGEST_TIME_TO_OPEN: Duration = Duration::from_secs(1);
const MIN_TIME_BETWEEN_WRITES: Duration = Duration::from_millis(50);

pub const OFFERED_PERIODS: [&str; 13] =
    ["0", "30s", "1m", "2m", "5m", "10m", "15m", "30m", "1h", "2h", "4h", "8h", "24h"];
pub const PAUSES: [&str; 3] = ["covered", "fullscreen", "never"];
const THEMES: [&str; 3] = ["auto", "dark", "light"];
const SLOWEST_SPEED: f64 = 0.25;
const STEPS_UNTIL_THE_SPEED_DOUBLES: f64 = 5.0;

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
    ConfirmDelete,
    KeepScene,
    ResetScene,
    Param(String),
    HsvChannel(usize),
    Fps,
    Speed,
    Scale,
    Enabled,
    Show,
    Every,
    Order,
    PauseWhen,
    Theme,
    Follow,
}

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
    ShowScene(String),
    ToggleMember(String),
    Key(keyboard::Event),
    Window(window::Event),
    Shown(Size),
    OpenFolder(String),
    AskToDelete(String),
    Trashed(String, Disk),
    Wake,
    Disk(Disk),
    Written { disk: Disk, failure: Option<Error> },
    Daemon(Option<Status>),
    Desktop(Theme),
    Answer(Result<Status>),
    Failed(String),
    Picture(String, Theme, Picture),
}

#[derive(Debug, Clone, PartialEq)]
pub enum Effect {
    Write(Edits),
    WakeAfter(Duration),
    DrawPictures(Theme),
    Request(String),
    StartDaemon,
    Open(String),
    Trash(String, PathBuf),
    FocusAndReveal(Control),
    RevealScene(String),
    Blur,
    MeasureWindow,
    Exit,
}

type NewValueOrUnset = Option<String>;
pub type Edits = BTreeMap<String, NewValueOrUnset>;

#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Dial {
    pub min: f64,
    pub max: f64,
    pub step: f64,
    pub value: f64,
}

#[derive(Debug, Clone, Copy)]
pub struct Card<'a> {
    pub id: &'a str,
    pub dir: &'a Path,
    pub scene: Option<&'a Scene>,
    pub error: Option<&'a str>,
}

const ANY_MONITOR: &str = "";

struct MonitorSettings {
    settings: OutputSettings,
    members: Option<Vec<String>>,
}

pub struct App {
    dirs: Dirs,
    pub config: Config,
    pub config_error: Option<String>,
    resolved: HashMap<String, MonitorSettings>,
    pub scenes: Vec<Scene>,
    pub broken: Vec<Broken>,
    disk_sequence: u64,
    fingerprints: BTreeMap<String, u64>,
    fresh: Vec<(String, &'static str)>,
    pub deleting: Option<(String, PathBuf)>,

    waiting: Edits,
    writing: Option<Edits>,
    written_at: Option<Instant>,
    wake_set: bool,
    request_after_write: Option<String>,
    closing: bool,

    pub daemon: Option<Status>,
    desktop_theme: Theme,
    pub theme: Theme,
    pub starting: bool,
    pub problem: Option<String>,
    pub pictures: HashMap<String, Picture>,
    pub grid_pictures: HashMap<String, Handle>,
    grid_picture_size: (u32, u32),
    pub frame_gpu_ms: HashMap<String, f64>,

    pub size_px: Size,
    shown_at: Option<Instant>,
    pub scale: f32,
    pub page: Page,
    pub monitor: Option<String>,
    pub focus: Option<Control>,
    focus_is_visible: bool,
    pub grid_cursor: Option<String>,
    pub filter: String,
    pub open_color: Option<(String, Hsv)>,
    pub unfinished_color: Option<(String, String)>,
}

impl App {
    pub fn new(dirs: Dirs, disk: Disk, size: Size) -> Self {
        let mut app = App {
            config: disk.config.clone(),
            config_error: disk.config_error.clone(),
            resolved: HashMap::new(),
            scenes: disk.scenes.clone(),
            broken: disk.broken.clone(),
            fingerprints: disk.fingerprints.clone(),
            fresh: Vec::new(),
            deleting: None,
            disk_sequence: disk.sequence,
            dirs,
            waiting: Edits::new(),
            writing: None,
            written_at: None,
            wake_set: false,
            request_after_write: None,
            closing: false,
            daemon: None,
            desktop_theme: Theme::default(),
            theme: Theme::default(),
            starting: false,
            problem: None,
            pictures: HashMap::new(),
            grid_pictures: HashMap::new(),
            grid_picture_size: (0, 0),
            frame_gpu_ms: HashMap::new(),
            size_px: size,
            shown_at: None,
            scale: 1.0,
            page: Page::default(),
            monitor: None,
            focus: None,
            focus_is_visible: false,
            grid_cursor: None,
            filter: String::new(),
            open_color: None,
            unfinished_color: None,
        };
        app.resolve();
        app
    }

    fn resolve(&mut self) {
        let names = self.outputs().iter().map(|output| output.name.clone()).chain([ANY_MONITOR.to_owned()]);
        let resolve = |name: String| {
            let key = if name == ANY_MONITOR { "scene".into() } else { format!("outputs.{}.scene", quoted(&name)) };
            let list = self.config.get(&key).ok().flatten();
            let ids = |list: &Array| list.iter().filter_map(|id| Some(id.as_str()?.to_owned())).collect();
            let members = list.as_ref().and_then(Value::as_array).map(ids);
            let settings = self.config.output(&name);
            (name, MonitorSettings { settings, members })
        };
        self.resolved = names.map(resolve).collect();
        let theme_of_the_daemon = self.daemon.as_ref().map(|status| status.theme);
        self.theme = self.config.theme().or(theme_of_the_daemon).unwrap_or(self.desktop_theme);
    }

    pub fn update(&mut self, message: Message, now: Instant) -> Vec<Effect> {
        let theme = self.theme;
        let place = self.place_of_the_chosen_scene().filter(|_| self.shown_at.is_some());
        let mut effects = self.take(message, now);
        if self.theme != theme {
            self.unfinished_color = None;
            self.follow_open_color();
            self.scale_pictures();
            effects.push(Effect::DrawPictures(self.theme));
        }
        let moved = self.place_of_the_chosen_scene().filter(|now| place.as_ref() != Some(now));
        if self.is_opening(now)
            && let Some((id, ..)) = moved
        {
            effects.push(Effect::RevealScene(id));
        }
        effects
    }

    fn place_of_the_chosen_scene(&self) -> Option<(String, Size, f32)> {
        let only_one = matches!(&self.settings().scene, Selection::Scenes(list) if list.len() == 1);
        let id = self.scene().filter(|_| only_one)?.id.clone();
        Some((id, self.size_px, self.scale))
    }

    fn is_opening(&self, now: Instant) -> bool {
        self.shown_at.is_some_and(|shown_at| now < shown_at + LONGEST_TIME_TO_OPEN)
    }

    fn take(&mut self, message: Message, now: Instant) -> Vec<Effect> {
        use Message::{Key, Press, Reset, Slide, Typed};
        match message {
            Key(keyboard::Event::KeyPressed { .. }) | Typed(..) => self.focus_is_visible = true,
            Press(_) | Slide(..) | Message::ShowScene(_) | Message::ToggleMember(_) | Reset(_) => {
                self.focus_is_visible = false
            }
            _ => {}
        }
        if matches!(
            message,
            Key(_) | Typed(..) | Press(_) | Slide(..) | Message::ShowScene(_) | Message::ToggleMember(_)
        ) {
            self.shown_at = None;
        }
        match message {
            Message::Press(control) => return self.press(control, now),
            Message::Slide(control, value) => return self.slide(&control, value, now),
            Message::Typed(control, text) => return self.typed(control, text, now),
            Message::Reset(control) => return self.reset(&control, now),
            Message::ShowScene(id) => {
                self.focus = Some(Control::Grid);
                return self.show(&id, now);
            }
            Message::ToggleMember(id) => return self.toggle_member(&id, now),
            Message::Key(event) => return self.press_key(event, now),
            Message::Window(event) => return self.window(event, now),
            Message::Shown(size) => {
                self.shown_at = Some(now);
                self.size_px = size;
                self.scale_pictures();
            }
            Message::OpenFolder(id) => return self.open_folder(&id),
            Message::AskToDelete(id) => return self.ask_to_delete(&id),
            Message::Trashed(id, disk) => {
                self.take_disk(disk);
                return self.remove_from_config(&id, now);
            }
            Message::Wake => {
                self.wake_set = false;
                return self.write(now);
            }
            Message::Disk(disk) => self.take_disk(disk),
            Message::Written { disk, failure } => return self.written(disk, failure, now),
            Message::Daemon(status) => self.take_status(status),
            Message::Desktop(theme) => {
                self.desktop_theme = theme;
                self.resolve();
            }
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
            Message::Picture(_, theme, _) if theme != self.theme => {}
            Message::Picture(id, _, picture) => {
                self.grid_pictures.remove(&id);
                self.pictures.insert(id, picture);
                self.scale_pictures();
            }
        }
        Vec::new()
    }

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
            let request = self.request_after_write.take().map(Effect::Request);
            let exit = self.closing.then_some(Effect::Exit);
            return request.into_iter().chain(exit).collect();
        }
        let due = self.written_at.map_or(now, |last| last + MIN_TIME_BETWEEN_WRITES);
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

    fn written(&mut self, disk: Disk, failure: Option<Error>, now: Instant) -> Vec<Effect> {
        self.writing = None;
        self.take_disk(disk);
        if let Some(failure) = failure {
            self.problem = Some(format!("Not saved: {failure}"));
        }
        self.write(now)
    }

    fn take_disk(&mut self, disk: Disk) {
        if disk.sequence <= self.disk_sequence {
            return;
        }
        self.disk_sequence = disk.sequence;
        self.config = disk.config;
        self.config_error = disk.config_error;
        self.scenes = disk.scenes;
        self.broken = disk.broken;
        self.bring_changes_to_the_front(disk.fingerprints);
        for (key, value) in self.writing.iter().flatten().chain(&self.waiting) {
            apply_if_valid(&mut self.config, key, value.as_deref());
        }
        self.resolve();
        if self.grid_cursor.as_ref().is_some_and(|id| !self.fingerprints.contains_key(id)) {
            self.grid_cursor = None;
        }
        if self.deleting.as_ref().is_some_and(|(id, _)| !self.fingerprints.contains_key(id)) {
            self.deleting = None;
        }
        self.pictures.retain(|id, _| self.scenes.iter().any(|scene| scene.id == *id));
        self.grid_pictures.retain(|id, _| self.pictures.contains_key(id));
        self.scale_pictures();
        self.follow_open_color();
    }

    fn bring_changes_to_the_front(&mut self, fingerprints: BTreeMap<String, u64>) {
        self.fresh.retain(|(id, _)| fingerprints.contains_key(id));
        for (id, fingerprint) in &fingerprints {
            let word = match self.fingerprints.get(id) {
                Some(known) if known == fingerprint => continue,
                Some(_) => "changed",
                None => "new",
            };
            if self.fresh_word(id).is_none() {
                self.fresh.insert(0, (id.clone(), word));
            }
        }
        self.fingerprints = fingerprints;
    }

    pub fn fresh_word(&self, id: &str) -> Option<&'static str> {
        self.fresh.iter().find(|(fresh, _)| fresh == id).map(|(_, word)| *word)
    }

    fn follow_open_color(&mut self) {
        let Some((name, hsv)) = &self.open_color else { return };
        match self.dial_param(name).map(|(_, value)| value) {
            Some(ParamValue::Color(color)) if hsv.to_hex() != color => {
                self.open_color = Hsv::from_hex(&color).map(|hsv| (name.clone(), hsv));
            }
            Some(ParamValue::Color(_)) => {}
            _ => self.open_color = None,
        }
    }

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
                self.frame_gpu_ms.insert(scene.clone(), ms);
            }
        }
        self.daemon = status;
        self.resolve();
        self.follow_open_color();
    }

    pub fn outputs(&self) -> &[Output] {
        self.daemon.as_ref().map_or(&[], |status| &status.outputs)
    }

    pub fn output(&self) -> Option<&Output> {
        match &self.monitor {
            Some(name) => self.outputs().iter().find(|output| output.name == *name),
            None => self.outputs().iter().find(|output| output.state != "disabled").or(self.outputs().first()),
        }
    }

    fn output_name(&self) -> &str {
        self.output().map_or(ANY_MONITOR, |output| &output.name)
    }

    pub fn paused(&self) -> bool {
        self.outputs().iter().any(|output| output.state == "paused")
    }

    fn scene_name_on(&self, output: &str) -> Option<String> {
        let shown = self.outputs().iter().find(|o| o.name == output).and_then(|o| o.scene.clone());
        match self.resolved.get(output).or(self.resolved.get(ANY_MONITOR))?.settings.scene.clone() {
            Selection::All => shown.or_else(|| Some(self.scenes.first()?.id.clone())),
            Selection::Scenes(list) if list.len() == 1 => list.into_iter().next(),
            Selection::Scenes(list) => shown.filter(|shown| list.contains(shown)).or_else(|| list.into_iter().next()),
        }
    }

    pub fn scene(&self) -> Option<&Scene> {
        let name = self.scene_name()?;
        self.scenes.iter().find(|scene| is_named(scene, &name))
    }

    pub fn scene_name(&self) -> Option<String> {
        self.scene_name_on(self.output_name())
    }

    pub fn shown_on(&self, scene: &Scene) -> Vec<&str> {
        let on = |output: &&Output| {
            output.state != "disabled" && self.scene_name_on(&output.name).is_some_and(|name| is_named(scene, &name))
        };
        self.outputs().iter().filter(on).map(|output| output.name.as_str()).collect()
    }

    fn chosen_monitor(&self) -> &MonitorSettings {
        let name = match (&self.monitor, self.outputs()) {
            (Some(name), _) => name,
            (None, [one]) => &one.name,
            (None, _) => ANY_MONITOR,
        };
        self.resolved.get(name).unwrap_or_else(|| &self.resolved[ANY_MONITOR])
    }

    pub fn settings(&self) -> &OutputSettings {
        &self.chosen_monitor().settings
    }

    pub fn rotation(&self) -> Option<&[String]> {
        self.chosen_monitor().members.as_deref()
    }

    fn key_in_force(&self, key: &str) -> String {
        let own = |name| format!("outputs.{}.{key}", quoted(name));
        match &self.monitor {
            Some(name) => own(name),
            None => Some(own(self.output_name()))
                .filter(|own| self.outputs().len() == 1 && self.config.is_set(own).unwrap_or(false))
                .unwrap_or_else(|| key.into()),
        }
    }

    fn edits_for_chosen_monitors(&self, key: &str, value: String) -> Vec<(String, Option<String>)> {
        if self.monitor.is_some() {
            return vec![(self.key_in_force(key), Some(value))];
        }
        let own = self.outputs().iter().map(|output| format!("outputs.{}.{key}", quoted(&output.name)));
        let own = own.filter(|own| self.config.is_set(own).unwrap_or(false)).map(|own| (own, None));
        std::iter::once((key.to_owned(), Some(value))).chain(own).collect()
    }

    fn show(&mut self, id: &str, now: Instant) -> Vec<Effect> {
        self.grid_cursor = Some(id.into());
        let Some(name) = self.scenes.iter().find(|scene| scene.id == id).map(|scene| self.name_in_config(scene)) else {
            return Vec::new();
        };
        let mut edits = Vec::new();
        match self.rotation().map(<[String]>::to_vec) {
            Some(list) if list.contains(&name) => {}
            Some(mut list) => {
                list.push(name.clone());
                edits = self.edits_for_chosen_monitors("scene", ids(&list));
            }
            None if self.settings().scene == Selection::All => {}
            None => return self.edit(self.edits_for_chosen_monitors("scene", name), now),
        }
        if self.daemon.is_some() {
            let output = self.monitor.iter().map(|name| format!(" {name}")).collect::<String>();
            self.request_after_write = Some(format!("show {name}{output}"));
        }
        self.edit(edits, now)
    }

    fn name_in_config(&self, scene: &Scene) -> String {
        match self.config.get("scene") {
            Ok(Some(name)) if name.as_str().is_some_and(|name| Path::new(name) == scene.dir) => {
                scene.dir.to_string_lossy().into_owned()
            }
            _ => scene.id.clone(),
        }
    }

    fn toggle_member(&mut self, id: &str, now: Instant) -> Vec<Effect> {
        let Some(mut list) = self.rotation().map(<[String]>::to_vec) else { return Vec::new() };
        match list.iter().position(|member| member == id) {
            Some(_) if list.len() == 1 => return Vec::new(),
            Some(at) => {
                list.remove(at);
            }
            None => list.push(id.into()),
        }
        self.grid_cursor = Some(id.into());
        self.edit(self.edits_for_chosen_monitors("scene", ids(&list)), now)
    }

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

    pub fn is_own(&self, dir: &Path) -> bool {
        dir.starts_with(&self.dirs.user_scenes)
    }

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
        self.focus = Some(Control::ConfirmDelete);
        vec![Effect::FocusAndReveal(Control::ConfirmDelete)]
    }

    fn remove_from_config(&mut self, id: &str, now: Instant) -> Vec<Effect> {
        if self.fingerprints.contains_key(id) {
            return Vec::new();
        }
        let as_written = self.config.to_json();
        let monitors = as_written["outputs"].as_object().into_iter().flatten();
        let own = monitors.map(|(name, own)| (format!("outputs.{}.scene", quoted(name)), &own["scene"]));
        let edits: Vec<_> = std::iter::once(("scene".to_owned(), &as_written["scene"]))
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

    fn dial_param(&self, name: &str) -> Option<(&Param, ParamValue)> {
        let scene = self.scene()?;
        let param = scene.params.iter().find(|param| param.name == name)?;
        let value = self.config.scene_settings(None, scene).params_in(self.theme).remove(name)?;
        Some((param, value))
    }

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
            Control::HsvChannel(channel) => {
                Dial { min: 0.0, max: Hsv::MAX[*channel], step: 1.0, value: self.open_color.as_ref()?.1.0[*channel] }
            }
            Control::Fps => {
                let value = running?.fps;
                let most = self.output().map_or(60.0, |output| output.refresh.round()).min(240.0);
                Dial { min: 0.0, max: most.max(value), step: 1.0, value }
            }
            Control::Speed => {
                Dial { min: 0.0, max: position_of_speed(MAX_SPEED), step: 1.0, value: position_of_speed(self.speed()?) }
            }
            Control::Scale => Dial { min: 0.1, max: 1.0, step: 0.05, value: running?.scale },
            Control::Enabled => choice(settings.enabled.into(), 2),
            Control::Show => choice(
                match (self.rotation(), &settings.scene) {
                    (Some(_), _) => 1,
                    (_, Selection::All) => 2,
                    _ => 0,
                },
                3,
            ),
            Control::Every => choice(
                OFFERED_PERIODS.iter().rposition(|period| seconds(period) <= settings.every).unwrap_or(0),
                OFFERED_PERIODS.len(),
            ),
            Control::Order => choice(settings.shuffle.into(), 2),
            Control::PauseWhen => choice(settings.pause as usize, PAUSES.len()),
            Control::Theme => choice(self.config.theme().map_or(0, |theme| 1 + theme as usize), THEMES.len()),
            _ => return None,
        })
    }

    pub fn speed(&self) -> Option<f64> {
        Some(self.config.scene_settings(None, self.scene()?).speed)
    }

    pub fn has_two_values(&self, control: &Control) -> bool {
        match control {
            Control::Param(name) => self.dial_param(name).is_some_and(|(param, _)| param.light.is_some()),
            _ => false,
        }
    }

    fn scene_key(&self, control: &Control) -> Option<String> {
        let scene = &self.scene()?.id;
        Some(match control {
            Control::Param(name) => {
                let own_value = self.theme == Theme::Light && self.has_two_values(control);
                let table = if own_value { "light_params" } else { "params" };
                format!("scenes.{scene}.{table}.{}", quoted(name))
            }
            Control::HsvChannel(_) => return self.scene_key(&Control::Param(self.open_color.as_ref()?.0.clone())),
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

    pub fn is_changed(&self, control: &Control) -> bool {
        self.scene_key(control).is_some_and(|key| self.config.is_set(&key).unwrap_or(false))
    }

    pub fn is_scene_changed(&self) -> bool {
        self.scene().is_some_and(|scene| self.config.is_set(&format!("scenes.{}", scene.id)).unwrap_or(false))
    }

    pub fn is_monitor_changed(&self) -> bool {
        let table = |name: &String| self.config.is_set(&format!("outputs.{}", quoted(name)));
        self.monitor.as_ref().is_some_and(|name| table(name).unwrap_or(false))
    }

    fn slide(&mut self, control: &Control, value: f64, now: Instant) -> Vec<Effect> {
        let Some(dial) = self.dial(control) else { return Vec::new() };
        let value = nearest_multiple(value, dial.step).clamp(dial.min, dial.max);
        let index = value as usize;
        self.focus = Some(control.clone());
        let edits = match control {
            Control::Enabled => vec![(self.key_in_force("enabled"), Some((index == 1).to_string()))],
            Control::Show => {
                let Some(scene) = self.scene().map(|scene| self.name_in_config(scene)) else { return Vec::new() };
                self.edits_for_chosen_monitors(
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
            Control::Every => self.edits_for_chosen_monitors("every", OFFERED_PERIODS[index].into()),
            Control::Order => self.edits_for_chosen_monitors("shuffle", (index == 1).to_string()),
            Control::PauseWhen => self.edits_for_chosen_monitors("pause", PAUSES[index].into()),
            Control::Theme => vec![("theme".into(), Some(THEMES[index].into()))],
            _ => {
                let Some(key) = self.scene_key(control) else { return Vec::new() };
                let value = match control {
                    Control::Param(name) if matches!(self.dial_param(name), Some((_, ParamValue::Bool(_)))) => {
                        (index == 1).to_string()
                    }
                    Control::HsvChannel(channel) => {
                        let Some((_, hsv)) = &mut self.open_color else { return Vec::new() };
                        hsv.0[*channel] = value;
                        hsv.to_hex()
                    }
                    Control::Speed => decimal(speed_at(value), 0.01),
                    _ if value == dial.min || value == dial.max => value.to_string(),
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
        self.unfinished_color = None;
        let mut effects = Vec::new();
        if let Some(key) = key.filter(|key| self.config.is_set(key).unwrap_or(false)) {
            effects = self.edit([(key, None)], now);
        }
        effects.extend(self.remove_empty_scene_table(now));
        self.follow_open_color();
        effects
    }

    fn remove_empty_scene_table(&mut self, now: Instant) -> Vec<Effect> {
        let Some(scene) = self.scene().map(|scene| scene.id.clone()) else { return Vec::new() };
        let settings = self.config.to_json()["scenes"][&scene].clone();
        let is_empty = |table: &serde_json::Value| table.as_object().is_some_and(|table| table.is_empty());
        match settings.as_object().is_some_and(|table| table.values().all(is_empty)) {
            true => self.edit([(format!("scenes.{scene}"), None)], now),
            false => Vec::new(),
        }
    }

    fn typed(&mut self, control: Control, text: String, now: Instant) -> Vec<Effect> {
        self.focus = Some(control.clone());
        let name = match &control {
            Control::Filter => {
                self.filter = text;
                let first = self.cards().iter().find_map(|card| card.scene).map(|scene| scene.id.clone());
                self.grid_cursor = first.filter(|_| !self.filter.trim().is_empty());
                return Vec::new();
            }
            Control::Param(name) => name.clone(),
            _ => return Vec::new(),
        };
        let color = if text.starts_with('#') { text.clone() } else { format!("#{text}") };
        self.unfinished_color = Some((name, text));
        match (Hsv::from_hex(&color), self.scene_key(&control)) {
            (Some(_), Some(key)) => {
                let effects = self.edit([(key, Some(color))], now);
                self.follow_open_color();
                effects
            }
            _ => Vec::new(),
        }
    }

    pub fn controls(&self) -> Vec<Control> {
        use Control::*;
        let mut list = Vec::new();
        let narrow = self.is_narrow();
        if self.deleting.is_some() {
            list.extend([ConfirmDelete, KeepScene]);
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
                if web_source(scene).is_some() {
                    list.push(Source);
                }
                if scene.user {
                    list.extend([Folder, Delete]);
                }
                for param in &scene.params {
                    list.push(Param(param.name.clone()));
                    if self.open_color.as_ref().is_some_and(|(open, _)| *open == param.name) {
                        list.extend((0..3).map(HsvChannel));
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
            if self.monitor.is_none() {
                list.push(Theme);
            }
            if self.is_monitor_changed() {
                list.push(Follow);
            }
        }
        list
    }

    pub fn shows_focus(&self, control: &Control) -> bool {
        self.focus_is_visible && self.focus.as_ref() == Some(control)
    }

    pub fn is_narrow(&self) -> bool {
        self.logical_width() < crate::view::TWO_PAGES_BELOW_WIDTH
    }

    pub fn logical_width(&self) -> f32 {
        self.size_px.width / self.scale
    }

    pub fn rotates(&self) -> bool {
        self.rotation().is_some() || self.settings().scene == Selection::All
    }

    pub fn can_step(&self) -> bool {
        self.daemon.is_some() && self.rotates()
    }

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
                self.follow_open_color();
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
            Filter => return vec![Effect::FocusAndReveal(control)],
            ConfirmDelete => {
                self.focus = Some(Grid);
                return self.deleting.take().map(|(id, dir)| Effect::Trash(id, dir)).into_iter().collect();
            }
            KeepScene => {
                self.focus = Some(Grid);
                self.deleting = None;
            }
            Grid => {
                self.enter_grid();
                if let Some(id) = self.grid_cursor.clone() {
                    let mut effects = self.show(&id, now);
                    effects.push(Effect::FocusAndReveal(Control::Grid));
                    return effects;
                }
            }
            Source => {
                let source = self.scene().and_then(web_source);
                return source.map(|link| Effect::Open(link.into())).into_iter().collect();
            }
            Folder | Delete => {
                let Some(id) = self.scene().map(|scene| scene.id.clone()) else { return Vec::new() };
                return if control == Folder { self.open_folder(&id) } else { self.ask_to_delete(&id) };
            }
            ResetScene | Follow => return self.reset(&control, now),
            Param(ref name) => match self.dial_param(name) {
                Some((_, ParamValue::Color(color))) => {
                    self.open_color = match self.open_color.take() {
                        Some((open, _)) if open == *name => None,
                        _ => Hsv::from_hex(&color).map(|hsv| (name.clone(), hsv)),
                    };
                }
                _ => return self.next_option(&control, 1.0, now),
            },
            Enabled | Order | Show | PauseWhen | Theme => return self.next_option(&control, 1.0, now),
            _ => {}
        }
        Vec::new()
    }

    fn next_option(&mut self, control: &Control, by: f64, now: Instant) -> Vec<Effect> {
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
        self.unfinished_color = None;
        self.focus = Some(controls[next].clone());
        if self.focus == Some(Control::Grid) {
            self.enter_grid();
        }
        vec![Effect::FocusAndReveal(controls[next].clone())]
    }

    fn enter_grid(&mut self) {
        let shown = self.scene().map(|scene| scene.id.clone());
        let wanted = self.grid_cursor.take().or(shown);
        let cards = self.cards();
        let first = cards.first().map(|card| card.id.to_owned());
        self.grid_cursor = wanted.filter(|id| cards.iter().any(|card| card.id == id)).or(first);
    }

    fn move_cursor(&mut self, by: isize) -> Vec<Effect> {
        let ids: Vec<String> = self.cards().iter().map(|card| card.id.to_owned()).collect();
        let at = self.grid_cursor.as_ref().and_then(|cursor| ids.iter().position(|id| id == cursor));
        let Some(at) = at else {
            self.enter_grid();
            self.focus = Some(Control::Grid);
            return vec![Effect::FocusAndReveal(Control::Grid)];
        };
        let next = at as isize + by;
        if (0..ids.len() as isize).contains(&next) {
            self.grid_cursor = Some(ids[next as usize].clone());
        }
        self.focus = Some(Control::Grid);
        vec![Effect::FocusAndReveal(Control::Grid)]
    }

    fn press_key(&mut self, event: keyboard::Event, now: Instant) -> Vec<Effect> {
        let keyboard::Event::KeyPressed { key, physical_key, modifiers, .. } = event else { return Vec::new() };
        let latin_letter = key.to_latin(physical_key);
        if modifiers.control() {
            return match latin_letter {
                Some('q') => self.close_after_last_write(now),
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
            (Key::Named(Named::Space), _) => self.press_without_focus(Control::Pause, now),
            (Key::Named(Named::ArrowLeft), Some((control, dial))) => self.slide(&control, dial.value - dial.step, now),
            (Key::Named(Named::ArrowRight), Some((control, dial))) => self.slide(&control, dial.value + dial.step, now),
            (Key::Named(Named::ArrowUp), Some(_)) => self.move_focus(true),
            (Key::Named(Named::ArrowDown), Some(_)) => self.move_focus(false),
            (Key::Named(Named::ArrowLeft), None) => self.move_cursor(-1),
            (Key::Named(Named::ArrowRight), None) => self.move_cursor(1),
            (Key::Named(Named::ArrowUp), None) => self.move_cursor(-columns),
            (Key::Named(Named::ArrowDown), None) => self.move_cursor(columns),
            (Key::Named(Named::Delete), _) if modifiers.shift() => match (&self.focus, self.grid_cursor.clone()) {
                (Some(Control::Grid), Some(id)) => self.ask_to_delete(&id),
                _ => Vec::new(),
            },
            (Key::Named(Named::Delete | Named::Backspace), _) => match self.focus.clone() {
                Some(control) => self.reset(&control, now),
                None => Vec::new(),
            },
            _ if key.as_ref() == Key::Character("/") => self.press(Control::Filter, now),
            _ => match latin_letter {
                Some('n') => self.press_without_focus(Control::Next, now),
                Some('p') => self.press_without_focus(Control::Previous, now),
                _ => Vec::new(),
            },
        }
    }

    fn press_without_focus(&mut self, control: Control, now: Instant) -> Vec<Effect> {
        let focus = self.focus.clone();
        let effects = self.press(control, now);
        self.focus = focus;
        effects
    }

    fn escape(&mut self) -> Vec<Effect> {
        if self.deleting.is_some() {
            return self.press(Control::KeepScene, Instant::now());
        }
        if self.unfinished_color.take().is_some() || self.open_color.take().is_some() {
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
            window::Event::Opened { size, .. } | window::Event::Resized(size) => self.size_px = size,
            window::Event::Rescaled(scale) => {
                self.scale = scale;
                return vec![Effect::MeasureWindow];
            }
            window::Event::CloseRequested => return self.close_after_last_write(now),
            _ => {}
        }
        self.scale_pictures();
        Vec::new()
    }

    fn close_after_last_write(&mut self, now: Instant) -> Vec<Effect> {
        self.closing = true;
        self.write(now)
    }

    fn scale_pictures(&mut self) {
        let size = crate::view::picture_size(self);
        if std::mem::replace(&mut self.grid_picture_size, size) != size {
            self.grid_pictures.clear();
        }
        for (id, picture) in &self.pictures {
            if let Picture::ReadyRgb(pixels) = picture
                && !self.grid_pictures.contains_key(id)
            {
                self.grid_pictures.insert(id.clone(), pictures::scale(pixels, size));
            }
        }
    }
}

pub fn apply(config: &mut Config, key: &str, value: Option<&str>) -> Result<()> {
    match value {
        Some(value) => config.set(key, Value::from(value)),
        None => config.unset(key).map(|_| ()),
    }
}

fn apply_if_valid(config: &mut Config, key: &str, value: Option<&str>) {
    let _ = apply(config, key, value);
}

pub fn web_source(scene: &Scene) -> Option<&str> {
    scene.source.as_deref().filter(|source| source.starts_with("https://") || source.starts_with("http://"))
}

pub fn is_named(scene: &Scene, name: &str) -> bool {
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

fn speed_at(position: f64) -> f64 {
    if position < 1.0 {
        return position * SLOWEST_SPEED;
    }
    let doubled = (position - 1.0) / STEPS_UNTIL_THE_SPEED_DOUBLES;
    SLOWEST_SPEED * doubled.floor().exp2() * (1.0 + doubled.fract())
}

pub fn position_of_speed(speed: f64) -> f64 {
    let times_the_slowest = speed / SLOWEST_SPEED;
    if times_the_slowest < 1.0 {
        return times_the_slowest;
    }
    let doubled = times_the_slowest.log2().floor();
    1.0 + STEPS_UNTIL_THE_SPEED_DOUBLES * (doubled + times_the_slowest / doubled.exp2() - 1.0)
}

fn nearest_multiple(value: f64, step: f64) -> f64 {
    (value / step).round() * step
}

fn range(param: &Param, value: f64, whole: bool) -> Dial {
    let min = param.min.unwrap_or(0.0).min(value);
    let max = param.max.unwrap_or_else(|| (min + 1.0).max(value * 4.0)).max(value);
    let step = round_step((max - min).max(1e-6) / STEPS_OF_A_SLIDER);
    Dial { min, max, step: if whole { step.round().max(1.0) } else { step }, value }
}

fn round_step(rough: f64) -> f64 {
    let power = 10f64.powf(rough.log10().floor());
    [1.0, 2.0, 5.0, 10.0].map(|n| n * power).into_iter().find(|step| *step >= rough * 0.999).unwrap_or(rough)
}

pub fn decimal(value: f64, step: f64) -> String {
    let digits = (-step.log10().floor()).max(0.0) as usize;
    let text = format!("{value:.digits$}");
    match text.contains('.') {
        true => text.trim_end_matches('0').trim_end_matches('.').to_owned(),
        false => text,
    }
}

pub fn seconds(period: &str) -> u64 {
    let (number, unit) = period.split_at(period.len() - 1);
    match unit {
        "s" => number.parse().unwrap_or(0),
        "m" => number.parse::<u64>().unwrap_or(0) * 60,
        "h" => number.parse::<u64>().unwrap_or(0) * 3600,
        _ => 0,
    }
}

#[cfg(test)]
mod tests;
