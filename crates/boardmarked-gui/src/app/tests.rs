//! Messages in, state and effects out. The config and the scenes are real files in a directory of the test.

use std::fs;
use std::path::PathBuf;
use std::sync::mpsc;
use std::thread;

use iced::keyboard::key::{Code, Physical};
use iced::keyboard::{Location, Modifiers};

use super::*;
use crate::disk;

const MS: Duration = Duration::from_millis(1);

struct Desk {
    dirs: Dirs,
    app: App,
    now: Instant,
}

impl Drop for Desk {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(self.dirs.user_scenes.parent().unwrap());
    }
}

impl Desk {
    fn new(config: &str) -> Self {
        let name = thread::current().name().unwrap().replace("::", "-");
        let root = std::env::temp_dir().join(format!("boardmarked-gui-{}-{name}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        let dirs = Dirs {
            config: root.join("config/config.toml"),
            user_scenes: root.join("scenes"),
            system_scenes: root.join("system"),
            socket: root.join("socket"),
        };
        for id in ["dunes", "orbits", "rain"] {
            let toml = "author = \"Me\"\nfrag = \"image.frag\"\nfps = 30\n[params.color]\ntype = \"color\"\ndefault = \"#7aa2f7\"\n\
                        [params.count]\ntype = \"int\"\ndefault = 12\nmin = 1\nmax = 64\n[params.wide]\ntype = \"bool\"\ndefault = false\n";
            fs::create_dir_all(dirs.user_scenes.join(id)).unwrap();
            fs::write(dirs.user_scenes.join(id).join("scene.toml"), toml).unwrap();
        }
        fs::create_dir_all(dirs.config.parent().unwrap()).unwrap();
        fs::write(&dirs.config, config).unwrap();
        let app = App::new(dirs.clone(), Disk::read(&dirs), Size::new(1100.0, 720.0));
        Desk { dirs, app, now: Instant::now() }
    }

    fn send(&mut self, message: Message) -> Vec<Effect> {
        self.app.update(message, self.now)
    }

    fn key(&mut self, key: Key) -> Vec<Effect> {
        self.press_key(key, Code::KeyA, Modifiers::empty())
    }

    fn press_key(&mut self, key: Key, code: Code, modifiers: Modifiers) -> Vec<Effect> {
        self.send(Message::Key(keyboard::Event::KeyPressed {
            modified_key: key.clone(),
            key,
            physical_key: Physical::Code(code),
            location: Location::Standard,
            modifiers,
            text: None,
            repeat: false,
        }))
    }

    /// Does the writes among the effects as the program does, until nothing is left to write. Returns the others.
    fn settle(&mut self, effects: Vec<Effect>) -> Vec<Effect> {
        let mut others = Vec::new();
        for effect in effects {
            let next = match effect {
                Effect::Write(edits) => {
                    let (disk, error) = disk::write(&self.dirs, &edits);
                    self.send(Message::Written(disk, error))
                }
                Effect::WakeAfter(time) => {
                    self.now += time;
                    self.send(Message::Wake)
                }
                other => {
                    others.push(other);
                    continue;
                }
            };
            others.extend(self.settle(next));
        }
        others
    }

    fn file(&self) -> String {
        fs::read_to_string(&self.dirs.config).unwrap()
    }

    fn connect(&mut self, outputs: &[(&str, &str)]) {
        self.send(Message::Daemon(Some(status(outputs))));
    }

    fn speed(&self) -> f64 {
        self.app.dial(&Control::Speed).unwrap().value
    }
}

fn status(outputs: &[(&str, &str)]) -> Status {
    let output = |(name, scene): &(&str, &str)| Output {
        name: (*name).into(),
        width: 1920,
        height: 1080,
        refresh: 60.0,
        scene: Some((*scene).into()),
        state: "running".into(),
        fps: Some(30.0),
        scale: Some(1.0),
        gpu_ms: Some(0.2),
        error: None,
    };
    let outputs = outputs.iter().map(output).collect();
    Status { version: String::new(), pid: 1, config: String::new(), error: None, outputs }
}

fn write(key: &str, value: &str) -> Effect {
    Effect::Write(Edits::from([(key.into(), Some(value.into()))]))
}

#[test]
fn a_dragged_slider_writes_every_50_ms_and_always_its_last_value() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    assert_eq!(desk.send(Message::Slide(Control::Speed, 1.5)), [write("scenes.orbits.speed", "1.5")]);
    // The first write is still on its way.
    desk.now += 10 * MS;
    assert_eq!(desk.send(Message::Slide(Control::Speed, 2.0)), []);
    let (disk, error) = disk::write(&desk.dirs, &Edits::from([("scenes.orbits.speed".into(), Some("1.5".into()))]));
    assert_eq!(desk.send(Message::Written(disk, error)), [Effect::WakeAfter(40 * MS)]);
    assert_eq!(desk.speed(), 2.0, "the older value in the file does not move the slider back");
    // One timer is enough, however many values come.
    desk.now += 10 * MS;
    assert_eq!(desk.send(Message::Slide(Control::Speed, 2.2)), []);
    assert_eq!(desk.send(Message::Slide(Control::Speed, 2.51)), []);
    desk.now += 30 * MS;
    let last = desk.send(Message::Wake);
    assert_eq!(last, [write("scenes.orbits.speed", "2.5")]);
    assert_eq!(desk.settle(last), []);
    assert!(desk.file().contains("speed = 2.5"), "{}", desk.file());
}

#[test]
fn an_edit_from_outside_while_dragging_shows_at_once_and_nobody_loses_a_value() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let first = desk.send(Message::Slide(Control::Speed, 1.5));
    desk.settle(first);
    desk.now += 10 * MS;
    let timer = desk.send(Message::Slide(Control::Speed, 3.0));
    // An agent saves the file: another key, and the one that is dragged.
    fs::write(&desk.dirs.config, "# mine\nscene = \"orbits\"\n[scenes.orbits]\nscale = 0.5\nspeed = 0.1\n").unwrap();
    let disk = Disk::read(&desk.dirs);
    desk.send(Message::Disk(disk));
    assert_eq!(desk.app.dial(&Control::Scale).unwrap().value, 0.5);
    assert_eq!(desk.speed(), 3.0, "the hand on the slider wins");
    desk.settle(timer);
    assert_eq!(desk.file(), "# mine\nscene = \"orbits\"\n[scenes.orbits]\nscale = 0.5\nspeed = 3\n");
    // After the drag, the file decides.
    fs::write(&desk.dirs.config, "scene = \"orbits\"\n[scenes.orbits]\nspeed = 0.2\n").unwrap();
    let disk = Disk::read(&desk.dirs);
    desk.send(Message::Disk(disk));
    assert_eq!(desk.speed(), 0.2);
}

#[test]
fn an_older_reading_of_the_files_changes_nothing() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let old = Disk::read(&desk.dirs);
    let effects = desk.send(Message::Pick("rain".into()));
    desk.settle(effects);
    desk.send(Message::Disk(old));
    assert_eq!(desk.app.scene().unwrap().id, "rain");
}

#[test]
fn a_write_that_fails_says_so_and_shows_what_is_in_the_file() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let effects = desk.send(Message::Slide(Control::Speed, 1.5));
    fs::write(&desk.dirs.config, "scene = \"orbits\"\nfps = \n").unwrap();
    assert_eq!(desk.settle(effects), []);
    assert!(desk.app.problem.as_ref().unwrap().starts_with("Not saved: "), "{:?}", desk.app.problem);
    assert!(desk.app.config_error().unwrap().contains("line 2"), "{:?}", desk.app.config_error());
    assert_eq!(desk.file(), "scene = \"orbits\"\nfps = \n");
}

#[test]
fn closing_the_window_waits_for_the_last_value() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let first = desk.send(Message::Slide(Control::Speed, 1.5));
    desk.send(Message::Slide(Control::Speed, 2.0));
    assert_eq!(desk.press_key(Key::Character("q".into()), Code::KeyQ, Modifiers::CTRL), []);
    assert_eq!(desk.settle(first), [Effect::Exit]);
    assert!(desk.file().contains("speed = 2\n"));
    let mut idle = Desk::new("");
    assert_eq!(idle.send(Message::Window(window::Event::CloseRequested)), [Effect::Exit]);
}

#[test]
fn a_click_shows_a_scene_and_keeps_the_rotation() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    desk.connect(&[("DP-1", "orbits")]);
    let effects = desk.send(Message::Pick("rain".into()));
    assert_eq!(desk.app.scene().unwrap().id, "rain", "at once, before the daemon has done it");
    assert_eq!(desk.settle(effects), []);
    assert_eq!(desk.file(), "scene = \"rain\"\n");

    let effects = desk.send(Message::Slide(Control::Show, 1.0));
    desk.settle(effects);
    assert_eq!(desk.file(), "scene = [\"rain\"]\n");
    desk.connect(&[("DP-1", "rain")]);
    // The daemon hears of it when the list is in the file.
    desk.now += 60 * MS;
    let effects = desk.send(Message::Pick("dunes".into()));
    assert!(matches!(effects.as_slice(), [Effect::Write(_)]));
    assert_eq!(desk.settle(effects), [Effect::Request("show dunes".into())]);
    assert_eq!(desk.file(), "scene = [\"rain\", \"dunes\"]\n");
    assert_eq!(desk.send(Message::Pick("rain".into())), [Effect::Request("show rain".into())]);

    let effects = desk.send(Message::Member("rain".into()));
    desk.settle(effects);
    let effects = desk.send(Message::Member("dunes".into()));
    desk.settle(effects);
    assert_eq!(desk.file(), "scene = [\"dunes\"]\n", "a rotation keeps its last scene");
}

#[test]
fn a_setting_for_all_monitors_reaches_the_ones_with_their_own() {
    let mut desk = Desk::new("[outputs.DP-1]\nscene = \"rain\"\nfps = 60\n[outputs.away]\nscene = \"rain\"\n");
    desk.connect(&[("DP-1", "rain"), ("DP-2", "dunes")]);
    let effects = desk.send(Message::Pick("orbits".into()));
    desk.settle(effects);
    assert_eq!(desk.app.shown_on(&desk.app.scenes[1]), ["DP-1", "DP-2"]);
    let file = desk.file();
    assert!(!file.contains("[outputs.DP-1]\nscene") && file.contains("[outputs.away]\nscene = \"rain\""), "{file}");

    desk.send(Message::Press(Control::Monitor(Some("DP-2".into()))));
    let effects = desk.send(Message::Pick("dunes".into()));
    desk.settle(effects);
    assert!(desk.app.is_monitor_changed());
    assert_eq!(desk.app.shown_on(&desk.app.scenes[0]), ["DP-2"]);
    // Its rate comes from the scene, but DP-1 has one of its own, which would win over that.
    desk.send(Message::Press(Control::Monitor(Some("DP-1".into()))));
    let effects = desk.send(Message::Slide(Control::Fps, 24.0));
    desk.settle(effects);
    assert!(desk.file().contains("[outputs.DP-1]\nfps = 24\n"), "{}", desk.file());
}

#[test]
fn the_only_monitor_has_no_hidden_settings_of_its_own() {
    let mut desk = Desk::new("[outputs.DP-1]\nscene = [\"rain\", \"dunes\"]\npause = \"never\"\n");
    desk.connect(&[("DP-1", "rain")]);
    assert_eq!(desk.app.dial(&Control::Show).unwrap().value, 1.0);
    assert_eq!(desk.app.dial(&Control::PauseWhen).unwrap().value, 2.0);
    let effects = desk.send(Message::Slide(Control::PauseWhen, 1.0));
    desk.settle(effects);
    assert_eq!(desk.app.dial(&Control::PauseWhen).unwrap().value, 1.0);
}

/// The ids in the grid.
fn grid(desk: &Desk) -> Vec<&str> {
    desk.app.cards().iter().map(|card| card.id).collect()
}

#[test]
fn a_scene_that_someone_writes_comes_to_the_front_and_stays_there() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let scenes = desk.dirs.user_scenes.clone();
    fs::create_dir(scenes.join("waves")).unwrap();
    desk.send(Message::Disk(Disk::read(&desk.dirs)));
    assert_eq!(grid(&desk), ["waves", "dunes", "orbits", "rain"]);
    assert!(desk.app.cards()[0].error.unwrap().contains("no scene.toml"));
    assert_eq!(desk.app.fresh_word("waves"), Some("new"));
    assert_eq!(desk.send(Message::Pick("waves".into())), [], "not a scene yet");

    fs::write(scenes.join("waves/scene.toml"), "name = \"Waves\"\nfrag = \"image.frag\"\n").unwrap();
    fs::write(scenes.join("rain/image.frag"), "void mainImage").unwrap();
    desk.send(Message::Disk(Disk::read(&desk.dirs)));
    assert_eq!(grid(&desk), ["rain", "waves", "dunes", "orbits"]);
    assert_eq!((desk.app.fresh_word("rain"), desk.app.fresh_word("waves")), (Some("changed"), Some("new")));
    assert!(desk.app.cards()[1].scene.is_some());
    assert_eq!(desk.app.scene().unwrap().id, "orbits", "the wallpaper stays");

    // The card under the hand of the user does not move with every step of the work.
    fs::write(scenes.join("waves/image.frag"), "void mainImage()").unwrap();
    desk.send(Message::Disk(Disk::read(&desk.dirs)));
    assert_eq!(grid(&desk), ["rain", "waves", "dunes", "orbits"]);
    // An unfinished file of an editor is no change.
    fs::write(scenes.join("dunes/.image.frag.swp"), "x").unwrap();
    fs::remove_dir_all(scenes.join("waves")).unwrap();
    desk.send(Message::Disk(Disk::read(&desk.dirs)));
    assert_eq!(grid(&desk), ["rain", "dunes", "orbits"]);
}

#[test]
fn a_scene_goes_to_the_trash_after_a_question_and_out_of_the_config() {
    let mut desk =
        Desk::new("scene = [\"orbits\", \"rain\"]\n[outputs.DP-7]\nscene = \"rain\"\n[scenes.rain]\nspeed = 2.0\n");
    let rain = desk.dirs.user_scenes.join("rain");
    desk.app.focus = Some(Control::Grid);
    desk.app.cursor = Some("rain".into());
    let delete = |desk: &mut Desk| desk.press_key(Key::Named(Named::Delete), Code::Delete, Modifiers::SHIFT);
    assert_eq!(delete(&mut desk), [Effect::Focus(Control::Confirm)]);
    assert_eq!(desk.app.controls()[..2], [Control::Confirm, Control::Keep]);
    desk.key(Key::Named(Named::Escape));
    assert!(desk.app.deleting.is_none());

    delete(&mut desk);
    assert_eq!(desk.key(Key::Named(Named::Enter)), [Effect::Trash("rain".into(), rain.clone())]);
    fs::remove_dir_all(&rain).unwrap();
    let effects = desk.send(Message::Trashed("rain".into(), Disk::read(&desk.dirs)));
    desk.settle(effects);
    assert_eq!(desk.app.problem, None);
    assert_eq!(desk.file(), "scene = [\"orbits\"]\n[outputs.DP-7]\n[scenes.rain]\nspeed = 2.0\n");
}

#[test]
fn scenes_of_boardmarked_cannot_be_deleted() {
    let mut desk = Desk::new("scene = \"stars\"\n");
    let stars = desk.dirs.system_scenes.join("stars");
    fs::create_dir_all(&stars).unwrap();
    fs::copy(desk.dirs.user_scenes.join("rain/scene.toml"), stars.join("scene.toml")).unwrap();
    desk.send(Message::Disk(Disk::read(&desk.dirs)));
    assert_eq!(desk.app.scene().unwrap().id, "stars");
    assert!(!desk.app.controls().iter().any(|control| matches!(control, Control::Delete | Control::Folder)));
    assert_eq!(desk.send(Message::Delete("stars".into())), []);
    assert_eq!(desk.send(Message::Folder("stars".into())), []);
    assert!(desk.app.deleting.is_none());
}

#[test]
fn a_color_follows_its_sliders_its_text_and_the_file() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let color = Control::Param("color".into());
    let shown = |desk: &Desk| match desk.app.dial_param("color").unwrap().1 {
        ParamValue::Color(color) => color,
        _ => unreachable!(),
    };
    desk.send(Message::Press(color.clone()));
    // Without saturation there is no hue in the text, but the slider keeps it.
    let effects = desk.send(Message::Slide(Control::Channel(1), 0.0));
    desk.settle(effects);
    assert_eq!(shown(&desk), "#f7f7f7");
    assert_eq!(desk.app.dial(&Control::Channel(0)).unwrap().value.round(), 221.0);
    // Half of a color is no color.
    assert_eq!(desk.send(Message::Typed(color.clone(), "ff00".into())), []);
    let effects = desk.send(Message::Typed(color.clone(), "ff0000".into()));
    desk.settle(effects);
    assert_eq!((shown(&desk), desk.app.dial(&Control::Channel(1)).unwrap().value), ("#ff0000".into(), 100.0));
    let effects = desk.send(Message::Reset(color));
    desk.settle(effects);
    assert_eq!(shown(&desk), "#7aa2f7");
    assert_eq!(desk.app.dial(&Control::Channel(0)).unwrap().value.round(), 221.0);
}

#[test]
fn keys_work_on_any_layout_and_move_through_every_control() {
    let mut desk = Desk::new("scene = [\"orbits\", \"rain\"]\n");
    desk.connect(&[("DP-1", "orbits")]);
    // The key of "n" on a Russian layout.
    assert_eq!(
        desk.press_key(Key::Character("т".into()), Code::KeyN, Modifiers::empty()),
        [Effect::Request("next".into())]
    );
    assert_eq!(desk.key(Key::Named(Named::Space)), [Effect::Request("pause".into())]);
    assert_eq!(desk.app.focus, None);

    let mut seen = Vec::new();
    for _ in 0..desk.app.controls().len() {
        desk.key(Key::Named(Named::Tab));
        seen.push(desk.app.focus.clone().unwrap());
    }
    assert_eq!(seen, desk.app.controls());
    desk.key(Key::Named(Named::Tab));
    assert_eq!(desk.app.focus, Some(seen[0].clone()));

    desk.app.focus = Some(Control::Param("count".into()));
    desk.key(Key::Named(Named::ArrowRight));
    assert_eq!(desk.app.dial(&Control::Param("count".into())).unwrap().value, 13.0);
    assert!(desk.app.is_scene_changed());
    let effects = desk.key(Key::Named(Named::Delete));
    assert_eq!(desk.app.dial(&Control::Param("count".into())).unwrap().value, 12.0);
    assert!(!desk.app.is_scene_changed());
    desk.settle(effects);
    desk.app.focus = Some(Control::Param("wide".into()));
    desk.key(Key::Named(Named::Enter));
    assert_eq!(desk.app.dial(&Control::Param("wide".into())).unwrap().value, 1.0);
}

#[test]
fn the_arrows_move_in_the_grid_and_enter_shows() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    desk.key(Key::Named(Named::ArrowRight));
    assert_eq!(desk.app.cursor.as_deref(), Some("orbits"), "it begins at the scene on screen");
    desk.key(Key::Named(Named::ArrowRight));
    desk.key(Key::Named(Named::ArrowRight));
    assert_eq!(desk.app.cursor.as_deref(), Some("rain"));
    let effects = desk.key(Key::Named(Named::Enter));
    desk.settle(effects);
    assert_eq!(desk.app.scene().unwrap().id, "rain");
    desk.now += 60 * MS;
    desk.send(Message::Typed(Control::Filter, "du".into()));
    assert_eq!(grid(&desk), ["dunes"]);
    // Enter in the text field.
    let effects = desk.send(Message::Press(Control::Grid));
    assert_eq!(desk.settle(effects), [Effect::Focus(Control::Grid)]);
    assert_eq!(desk.app.scene().unwrap().id, "dunes");
}

#[test]
fn a_daemon_that_ends_leaves_the_window_working() {
    let mut desk = Desk::new("scene = [\"orbits\", \"rain\"]\n");
    desk.connect(&[("DP-1", "rain")]);
    desk.send(Message::Daemon(None));
    assert!(desk.app.controls().contains(&Control::Start));
    assert!(!desk.app.controls().contains(&Control::Next));
    let effects = desk.send(Message::Pick("dunes".into()));
    assert_eq!(desk.settle(effects), [], "nobody to ask for the scene");
    assert_eq!(desk.send(Message::Press(Control::Start)), [Effect::StartDaemon]);
    desk.send(Message::Failed("boardmarkedd ended: no Vulkan".into()));
    assert!(!desk.app.starting && desk.app.problem.is_some());
}

#[test]
fn values_have_steps_that_a_person_would_choose() {
    let param = |min, max| Param {
        name: "x".into(),
        label: None,
        kind: ParamKind::Float,
        default: ParamValue::Float(0.0),
        min: Some(min),
        max: Some(max),
    };
    assert_eq!(range(&param(0.0, 1.0), 0.5, false).step, 0.005);
    assert_eq!(range(&param(1.0, 64.0), 12.0, true).step, 1.0);
    assert_eq!(range(&param(1000.0, 200_000.0), 36_000.0, true).step, 1000.0);
    assert_eq!(decimal(0.1 + 0.2, 0.05), "0.3");
    assert_eq!(decimal(30.0, 1.0), "30");
    assert_eq!(PERIODS.map(seconds)[..4], [0, 30, 60, 120]);
}

#[test]
fn the_files_are_read_again_when_someone_changes_them() {
    let desk = Desk::new("scene = \"orbits\"\n");
    // Dotfiles: the config is a link to a file in another directory.
    let real = desk.dirs.user_scenes.with_file_name("dotfiles");
    fs::create_dir_all(&real).unwrap();
    fs::rename(&desk.dirs.config, real.join("config.toml")).unwrap();
    std::os::unix::fs::symlink(real.join("config.toml"), &desk.dirs.config).unwrap();
    let (sender, disks) = mpsc::channel();
    let dirs = desk.dirs.clone();
    thread::spawn(move || disk::watch(&dirs, |disk| sender.send(disk).is_ok()));
    let next = |what: &dyn Fn(&Disk) -> bool| {
        while let Ok(disk) = disks.recv_timeout(Duration::from_secs(10)) {
            if what(&disk) {
                return;
            }
        }
        panic!("the change did not arrive");
    };
    next(&|disk| disk.scenes.len() == 3);
    fs::write(real.join("config.toml"), "scene = \"rain\"\n").unwrap();
    next(&|disk| disk.config.text() == "scene = \"rain\"\n");
    let new: PathBuf = desk.dirs.user_scenes.join("new");
    fs::create_dir_all(&new).unwrap();
    fs::write(new.join("scene.toml"), "name = \"New\"\nfrag = \"image.frag\"\n").unwrap();
    next(&|disk| disk.scenes.iter().any(|scene| scene.name == "New"));
    fs::write(new.join("scene.toml"), "name = \"Newer\"\nfrag = \"image.frag\"\n").unwrap();
    next(&|disk| disk.scenes.iter().any(|scene| scene.name == "Newer"));
    // Files that come right after their directory, while the watcher still reads.
    for number in 0..40 {
        let dir = desk.dirs.user_scenes.join(format!("fast-{number}"));
        fs::create_dir(&dir).unwrap();
        fs::write(dir.join("scene.toml"), "frag = \"image.frag\"\n").unwrap();
        thread::sleep(MS);
        fs::write(dir.join("image.frag"), "void mainImage").unwrap();
        next(&|disk| disk.versions.get(&format!("fast-{number}")) == Some(&disk::version(&dir)));
    }
}
