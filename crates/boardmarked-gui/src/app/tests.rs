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
            let toml = "author = \"Me\"\nfrag = \"image.frag\"\nfps = 30\n[params.color]\ntype = \"color\"\ndefault = \"#7aa2f7\"\nlight = \"#2e4a8f\"\n\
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

    fn settle(&mut self, effects: Vec<Effect>) -> Vec<Effect> {
        let mut others = Vec::new();
        for effect in effects {
            let next = match effect {
                Effect::Write(edits) => {
                    let (disk, failure) = disk::write(&self.dirs, &edits);
                    self.send(Message::Written { disk, failure })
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
        self.app.speed().unwrap()
    }

    fn move_speed_to(&mut self, speed: f64) -> Vec<Effect> {
        self.send(Message::Slide(Control::Speed, position_of_speed(speed)))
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
        gpu_ms_p50: None,
        gpu_ms_p95: None,
        gpu_ms_max: None,
        error: None,
    };
    let outputs = outputs.iter().map(output).collect();
    Status { version: String::new(), pid: 1, config: String::new(), error: None, theme: Theme::Dark, outputs }
}

fn write(key: &str, value: &str) -> Effect {
    Effect::Write(Edits::from([(key.into(), Some(value.into()))]))
}

#[test]
fn a_dragged_slider_writes_every_50_ms_and_always_its_last_value() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    assert_eq!(desk.move_speed_to(1.6), [write("scenes.orbits.speed", "1.6")]);
    desk.now += 10 * MS;
    assert_eq!(desk.move_speed_to(2.0), []);
    let (disk, failure) = disk::write(&desk.dirs, &Edits::from([("scenes.orbits.speed".into(), Some("1.6".into()))]));
    assert_eq!(desk.send(Message::Written { disk, failure }), [Effect::WakeAfter(40 * MS)]);
    assert_eq!(desk.speed(), 2.0, "the older value in the file does not move the slider back");
    desk.now += 10 * MS;
    assert_eq!(desk.move_speed_to(2.4), []);
    assert_eq!(desk.move_speed_to(2.9), []);
    desk.now += 30 * MS;
    let last = desk.send(Message::Wake);
    assert_eq!(last, [write("scenes.orbits.speed", "2.8")]);
    assert_eq!(desk.settle(last), []);
    assert!(desk.file().contains("speed = 2.8"), "{}", desk.file());
}

#[test]
fn an_edit_from_outside_while_dragging_shows_at_once_and_nobody_loses_a_value() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let first = desk.move_speed_to(1.6);
    desk.settle(first);
    desk.now += 10 * MS;
    let timer = desk.move_speed_to(3.2);
    fs::write(&desk.dirs.config, "# mine\nscene = \"orbits\"\n[scenes.orbits]\nscale = 0.5\nspeed = 0.1\n").unwrap();
    let disk = Disk::read(&desk.dirs);
    desk.send(Message::Disk(disk));
    assert_eq!(desk.app.dial(&Control::Scale).unwrap().value, 0.5);
    assert_eq!(desk.speed(), 3.2, "the hand on the slider wins");
    desk.settle(timer);
    assert_eq!(desk.file(), "# mine\nscene = \"orbits\"\n[scenes.orbits]\nscale = 0.5\nspeed = 3.2\n");
    fs::write(&desk.dirs.config, "scene = \"orbits\"\n[scenes.orbits]\nspeed = 0.2\n").unwrap();
    let disk = Disk::read(&desk.dirs);
    desk.send(Message::Disk(disk));
    assert_eq!(desk.speed(), 0.2);
}

#[test]
fn an_older_reading_of_the_files_changes_nothing() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let old = Disk::read(&desk.dirs);
    let effects = desk.send(Message::ShowScene("rain".into()));
    desk.settle(effects);
    desk.send(Message::Disk(old));
    assert_eq!(desk.app.scene().unwrap().id, "rain");
}

#[test]
fn a_write_that_fails_says_so_and_shows_what_is_in_the_file() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let effects = desk.move_speed_to(1.6);
    fs::write(&desk.dirs.config, "scene = \"orbits\"\nfps = \n").unwrap();
    assert_eq!(desk.settle(effects), []);
    assert!(desk.app.problem.as_ref().unwrap().starts_with("Not saved: "), "{:?}", desk.app.problem);
    assert!(desk.app.config_error().unwrap().contains("line 2"), "{:?}", desk.app.config_error());
    assert_eq!(desk.file(), "scene = \"orbits\"\nfps = \n");
}

#[test]
fn closing_the_window_waits_for_the_last_value() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let first = desk.move_speed_to(1.6);
    desk.move_speed_to(2.0);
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
    let effects = desk.send(Message::ShowScene("rain".into()));
    assert_eq!(desk.app.scene().unwrap().id, "rain", "at once, before the daemon has done it");
    assert_eq!(desk.settle(effects), []);
    assert_eq!(desk.file(), "scene = \"rain\"\n");

    let effects = desk.send(Message::Slide(Control::Show, 1.0));
    desk.settle(effects);
    assert_eq!(desk.file(), "scene = [\"rain\"]\n");
    desk.connect(&[("DP-1", "rain")]);
    desk.now += 60 * MS;
    let effects = desk.send(Message::ShowScene("dunes".into()));
    assert!(matches!(effects.as_slice(), [Effect::Write(_)]));
    assert_eq!(desk.settle(effects), [Effect::Request("show dunes".into())]);
    assert_eq!(desk.file(), "scene = [\"rain\", \"dunes\"]\n");
    assert_eq!(desk.send(Message::ShowScene("rain".into())), [Effect::Request("show rain".into())]);

    let effects = desk.send(Message::ToggleMember("rain".into()));
    desk.settle(effects);
    let effects = desk.send(Message::ToggleMember("dunes".into()));
    desk.settle(effects);
    assert_eq!(desk.file(), "scene = [\"dunes\"]\n", "a rotation keeps its last scene");
}

#[test]
fn a_setting_for_all_monitors_reaches_the_ones_with_their_own() {
    let mut desk = Desk::new("[outputs.DP-1]\nscene = \"rain\"\nfps = 60\n[outputs.away]\nscene = \"rain\"\n");
    desk.connect(&[("DP-1", "rain"), ("DP-2", "dunes")]);
    let effects = desk.send(Message::ShowScene("orbits".into()));
    desk.settle(effects);
    assert_eq!(desk.app.shown_on(&desk.app.scenes[1]), ["DP-1", "DP-2"]);
    let file = desk.file();
    assert!(!file.contains("[outputs.DP-1]\nscene") && file.contains("[outputs.away]\nscene = \"rain\""), "{file}");

    desk.send(Message::Press(Control::Monitor(Some("DP-2".into()))));
    let effects = desk.send(Message::ShowScene("dunes".into()));
    desk.settle(effects);
    assert!(desk.app.is_monitor_changed());
    assert_eq!(desk.app.shown_on(&desk.app.scenes[0]), ["DP-2"]);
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
    assert_eq!(desk.send(Message::ShowScene("waves".into())), [], "not a scene yet");

    fs::write(scenes.join("waves/scene.toml"), "name = \"Waves\"\nfrag = \"image.frag\"\n").unwrap();
    fs::write(scenes.join("rain/image.frag"), "void mainImage").unwrap();
    desk.send(Message::Disk(Disk::read(&desk.dirs)));
    assert_eq!(grid(&desk), ["rain", "waves", "dunes", "orbits"]);
    assert_eq!((desk.app.fresh_word("rain"), desk.app.fresh_word("waves")), (Some("changed"), Some("new")));
    assert!(desk.app.cards()[1].scene.is_some());
    assert_eq!(desk.app.scene().unwrap().id, "orbits", "the wallpaper stays");

    fs::write(scenes.join("waves/image.frag"), "void mainImage()").unwrap();
    desk.send(Message::Disk(Disk::read(&desk.dirs)));
    assert_eq!(grid(&desk), ["rain", "waves", "dunes", "orbits"]);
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
    desk.app.grid_cursor = Some("rain".into());
    let delete = |desk: &mut Desk| desk.press_key(Key::Named(Named::Delete), Code::Delete, Modifiers::SHIFT);
    assert_eq!(delete(&mut desk), [Effect::FocusAndReveal(Control::ConfirmDelete)]);
    assert_eq!(desk.app.controls()[..2], [Control::ConfirmDelete, Control::KeepScene]);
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
    assert_eq!(desk.send(Message::AskToDelete("stars".into())), []);
    assert_eq!(desk.send(Message::OpenFolder("stars".into())), []);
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
    let effects = desk.send(Message::Slide(Control::HsvChannel(1), 0.0));
    desk.settle(effects);
    assert_eq!(shown(&desk), "#f7f7f7");
    assert_eq!(desk.app.dial(&Control::HsvChannel(0)).unwrap().value.round(), 221.0);
    assert_eq!(desk.send(Message::Typed(color.clone(), "ff00".into())), []);
    let effects = desk.send(Message::Typed(color.clone(), "ff0000".into()));
    desk.settle(effects);
    assert_eq!((shown(&desk), desk.app.dial(&Control::HsvChannel(1)).unwrap().value), ("#ff0000".into(), 100.0));
    let effects = desk.send(Message::Reset(color));
    desk.settle(effects);
    assert_eq!(shown(&desk), "#7aa2f7");
    assert_eq!(desk.app.dial(&Control::HsvChannel(0)).unwrap().value.round(), 221.0);
}

#[test]
fn keys_work_on_any_layout_and_move_through_every_control() {
    let mut desk = Desk::new("scene = [\"orbits\", \"rain\"]\n");
    desk.connect(&[("DP-1", "orbits")]);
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
    assert_eq!(desk.app.grid_cursor.as_deref(), Some("orbits"), "it begins at the scene on screen");
    desk.key(Key::Named(Named::ArrowRight));
    desk.key(Key::Named(Named::ArrowRight));
    assert_eq!(desk.app.grid_cursor.as_deref(), Some("rain"));
    let effects = desk.key(Key::Named(Named::Enter));
    desk.settle(effects);
    assert_eq!(desk.app.scene().unwrap().id, "rain");
    desk.now += 60 * MS;
    desk.send(Message::Typed(Control::Filter, "du".into()));
    assert_eq!(grid(&desk), ["dunes"]);
    let effects = desk.send(Message::Press(Control::Grid));
    assert_eq!(desk.settle(effects), [Effect::FocusAndReveal(Control::Grid)]);
    assert_eq!(desk.app.scene().unwrap().id, "dunes");
}

#[test]
fn a_daemon_that_ends_leaves_the_window_working() {
    let mut desk = Desk::new("scene = [\"orbits\", \"rain\"]\n");
    desk.connect(&[("DP-1", "rain")]);
    desk.send(Message::Daemon(None));
    assert!(desk.app.controls().contains(&Control::Start));
    assert!(!desk.app.controls().contains(&Control::Next));
    let effects = desk.send(Message::ShowScene("dunes".into()));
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
        light: None,
        min: Some(min),
        max: Some(max),
    };
    assert_eq!(range(&param(0.0, 1.0), 0.5, false).step, 0.005);
    assert_eq!(range(&param(1.0, 64.0), 12.0, true).step, 1.0);
    assert_eq!(range(&param(1000.0, 200_000.0), 36_000.0, true).step, 1000.0);
    assert_eq!(decimal(0.1 + 0.2, 0.05), "0.3");
    assert_eq!(decimal(30.0, 1.0), "30");
    assert_eq!(OFFERED_PERIODS.map(seconds)[..4], [0, 30, 60, 120]);
}

fn watch(desk: &Desk) -> impl Fn(&dyn Fn(&Disk) -> bool) {
    let (sender, disks) = mpsc::channel();
    let dirs = desk.dirs.clone();
    thread::spawn(move || disk::watch(&dirs, |disk| sender.send(disk).is_ok()));
    move |what| {
        while let Ok(disk) = disks.recv_timeout(Duration::from_secs(10)) {
            if what(&disk) {
                return;
            }
        }
        panic!("the change did not arrive");
    }
}

#[test]
fn the_files_are_read_again_when_someone_changes_them() {
    let desk = Desk::new("scene = \"orbits\"\n");
    let real = desk.dirs.user_scenes.with_file_name("dotfiles");
    fs::create_dir_all(&real).unwrap();
    fs::rename(&desk.dirs.config, real.join("config.toml")).unwrap();
    std::os::unix::fs::symlink(real.join("config.toml"), &desk.dirs.config).unwrap();
    let next = watch(&desk);
    next(&|disk| disk.scenes.len() == 3);
    fs::write(real.join("config.toml"), "scene = \"rain\"\n").unwrap();
    next(&|disk| disk.config.text() == "scene = \"rain\"\n");
    let new: PathBuf = desk.dirs.user_scenes.join("new");
    fs::create_dir_all(&new).unwrap();
    fs::write(new.join("scene.toml"), "name = \"New\"\nfrag = \"image.frag\"\n").unwrap();
    next(&|disk| disk.scenes.iter().any(|scene| scene.name == "New"));
    fs::write(new.join("scene.toml"), "name = \"Newer\"\nfrag = \"image.frag\"\n").unwrap();
    next(&|disk| disk.scenes.iter().any(|scene| scene.name == "Newer"));
}

#[test]
fn files_that_come_right_after_their_directory_are_not_missed() {
    let desk = Desk::new("");
    let next = watch(&desk);
    for number in 0..40 {
        let dir = desk.dirs.user_scenes.join(format!("fast-{number}"));
        fs::create_dir(&dir).unwrap();
        fs::write(dir.join("scene.toml"), "frag = \"image.frag\"\n").unwrap();
        thread::sleep(MS);
        fs::write(dir.join("image.frag"), "void mainImage").unwrap();
        next(&|disk| disk.fingerprints.get(&format!("fast-{number}")) == Some(&disk::fingerprint(&dir)));
    }
}

#[test]
fn a_changed_file_below_the_directory_of_a_scene_is_a_change_of_the_scene() {
    let desk = Desk::new("");
    let parts = desk.dirs.user_scenes.join("rain/parts/deep");
    fs::create_dir_all(&parts).unwrap();
    fs::write(parts.join("noise.glsl"), "1").unwrap();
    let before = disk::fingerprint(&desk.dirs.user_scenes.join("rain"));
    let next = watch(&desk);
    next(&|disk| disk.fingerprints["rain"] == before);
    fs::write(parts.join("noise.glsl"), "22").unwrap();
    next(&|disk| disk.fingerprints["rain"] != before);
}

#[test]
fn a_click_keeps_the_members_of_a_list_that_are_missing() {
    let mut desk = Desk::new("scene = [\"orbits\", \"gone\"]\n");
    let effects = desk.send(Message::ShowScene("rain".into()));
    desk.settle(effects);
    assert_eq!(desk.app.problem, None);
    assert_eq!(desk.file(), "scene = [\"orbits\", \"gone\", \"rain\"]\n");
}

#[test]
fn a_slider_reaches_the_exact_ends_of_a_range() {
    let mut desk = Desk::new("scene = \"rain\"\n");
    let toml = "frag = \"image.frag\"\n[params.size]\ntype = \"float\"\ndefault = 1.0\nmin = 0.015\nmax = 1.985\n";
    fs::write(desk.dirs.user_scenes.join("rain/scene.toml"), toml).unwrap();
    desk.send(Message::Disk(Disk::read(&desk.dirs)));
    for (end, written) in [(0.0, "size = 0.015\n"), (9.0, "size = 1.985\n")] {
        desk.now += 60 * MS;
        let effects = desk.send(Message::Slide(Control::Param("size".into()), end));
        desk.settle(effects);
        assert_eq!(desk.app.problem, None);
        assert!(desk.file().ends_with(written), "{}", desk.file());
    }
}

#[test]
fn only_a_web_address_is_a_link() {
    let mut desk = Desk::new("scene = \"rain\"\n");
    for (source, opens) in [("https://a.example/x", true), ("file:///etc/passwd", false), ("smb://host/x", false)] {
        let toml = format!("frag = \"image.frag\"\nsource = \"{source}\"\n");
        fs::write(desk.dirs.user_scenes.join("rain/scene.toml"), toml).unwrap();
        desk.send(Message::Disk(Disk::read(&desk.dirs)));
        assert_eq!(desk.app.controls().contains(&Control::Source), opens);
        let expected = if opens { vec![Effect::Open(source.into())] } else { Vec::new() };
        assert_eq!(desk.send(Message::Press(Control::Source)), expected);
    }
}

#[test]
fn half_of_the_slider_for_the_speed_is_for_slow_and_usual_values() {
    let mut desk = Desk::new("scene = \"orbits\"\n");
    let mut seen = vec![desk.speed()];
    desk.app.focus = Some(Control::Speed);
    for _ in 0..5 {
        desk.key(Key::Named(Named::ArrowRight));
        seen.push(desk.speed());
    }
    assert_eq!(seen, [1.0, 1.2, 1.4, 1.6, 1.8, 2.0]);
    let dial = desk.app.dial(&Control::Speed).unwrap();
    assert!((0.4..0.6).contains(&(dial.value / dial.max)));
    for (position, speed) in [(0.0, 0.0), (1.0, 0.25), (2.0, 0.3), (6.0, 0.5), (11.0, 1.0), (31.0, 16.0), (99.0, 16.0)]
    {
        desk.send(Message::Slide(Control::Speed, position));
        assert_eq!(desk.speed(), speed);
    }
    for speed in [0.0, 0.1, 0.25, 0.7, 1.0, 2.65, 11.3, 16.0] {
        assert!((speed_at(position_of_speed(speed)) - speed).abs() < 1e-9, "{speed}");
    }
}

#[test]
fn an_exact_speed_from_the_file_stays_as_it_is() {
    let desk = Desk::new("scene = \"orbits\"\n[scenes.orbits]\nspeed = 2.65\n");
    assert_eq!(desk.speed(), 2.65);
}

#[test]
fn the_theme_comes_from_the_config_then_the_daemon_then_the_desktop() {
    let mut desk = Desk::new("");
    assert_eq!(desk.app.theme, Theme::Dark, "nobody has answered");
    assert_eq!(desk.send(Message::Desktop(Theme::Light)), [Effect::DrawPictures(Theme::Light)]);
    assert_eq!(desk.send(Message::Desktop(Theme::Light)), []);
    desk.connect(&[("DP-1", "orbits")]);
    assert_eq!(desk.app.theme, Theme::Dark);
    let mut light = status(&[("DP-1", "orbits")]);
    light.theme = Theme::Light;
    assert_eq!(desk.send(Message::Daemon(Some(light))), [Effect::DrawPictures(Theme::Light)]);

    let effects = desk.send(Message::Slide(Control::Theme, 1.0));
    assert_eq!(desk.app.theme, Theme::Dark, "at once, before the daemon knows it");
    assert_eq!(desk.settle(effects), [Effect::DrawPictures(Theme::Dark)]);
    assert_eq!(desk.file(), "theme = \"dark\"\n");
    desk.now += 60 * MS;
    let effects = desk.send(Message::Slide(Control::Theme, 0.0));
    desk.settle(effects);
    assert_eq!((desk.file().as_str(), desk.app.theme), ("theme = \"auto\"\n", Theme::Light));
}

#[test]
fn a_control_changes_the_value_for_the_theme_that_is_on() {
    let mut desk = Desk::new("scene = \"orbits\"\ntheme = \"light\"\n");
    let (color, count) = (Control::Param("color".into()), Control::Param("count".into()));
    assert!(desk.app.has_two_values(&color) && !desk.app.has_two_values(&count));
    desk.send(Message::Press(color.clone()));
    assert_eq!(desk.app.open_color.as_ref().unwrap().1.to_hex(), "#2e4a8f");
    let effects = desk.send(Message::Typed(color.clone(), "#112233".into()));
    desk.settle(effects);
    desk.now += 60 * MS;
    let effects = desk.send(Message::Slide(count, 20.0));
    desk.settle(effects);
    let file = desk.file();
    assert!(file.contains("[scenes.orbits.light_params]\ncolor = \"#112233\"\n"), "{file}");
    assert!(file.contains("[scenes.orbits.params]\ncount = 20\n"), "{file}");

    desk.now += 60 * MS;
    let effects = desk.send(Message::Slide(Control::Theme, 1.0));
    desk.settle(effects);
    assert!(!desk.app.is_changed(&color), "the dark value is still the default");
    assert_eq!(desk.app.open_color.as_ref().unwrap().1.to_hex(), "#7aa2f7", "the open sliders follow the theme");
    desk.now += 60 * MS;
    let effects = desk.send(Message::Slide(Control::Theme, 2.0));
    desk.settle(effects);
    for control in [color, Control::Param("count".into())] {
        desk.now += 60 * MS;
        let effects = desk.send(Message::Reset(control));
        desk.settle(effects);
    }
    assert!(!desk.app.is_scene_changed(), "{}", desk.file());
}

#[test]
fn pictures_of_the_other_theme_stay_until_the_new_ones_come() {
    let mut desk = Desk::new("");
    let picture = |value: u8| Picture::ReadyRgb(vec![value; (pictures::SIZE.0 * pictures::SIZE.1 * 3) as usize]);
    let shown = |desk: &Desk| match &desk.app.pictures["rain"] {
        Picture::ReadyRgb(pixels) => pixels[0],
        Picture::Failed(error) => panic!("{error}"),
    };
    desk.send(Message::Picture("rain".into(), Theme::Dark, picture(10)));
    desk.send(Message::Desktop(Theme::Light));
    assert!(desk.app.grid_pictures.contains_key("rain") && shown(&desk) == 10);
    desk.send(Message::Picture("rain".into(), Theme::Dark, picture(20)));
    assert_eq!(shown(&desk), 10, "a late picture of the theme from before");
    desk.send(Message::Picture("rain".into(), Theme::Light, picture(200)));
    assert_eq!(shown(&desk), 200);
}

fn revealed(effects: Vec<Effect>) -> Option<String> {
    effects.into_iter().find_map(|effect| match effect {
        Effect::RevealScene(id) => Some(id),
        _ => None,
    })
}

#[test]
fn only_an_opening_window_scrolls_to_the_chosen_scene() {
    let mut desk = Desk::new("scene = \"rain\"\n");
    let shown = |width| Message::Shown(Size::new(width, 720.0));
    let resized = |width| Message::Window(window::Event::Resized(Size::new(width, 720.0)));
    let picture = |id: &str| Message::Picture(id.into(), Theme::Dark, Picture::Failed(String::new()));
    assert_eq!(revealed(desk.send(resized(900.0))), None, "there is nothing to scroll yet");
    assert_eq!(revealed(desk.send(shown(900.0))).as_deref(), Some("rain"));
    assert_eq!(revealed(desk.send(picture("dunes"))), None);
    assert_eq!(revealed(desk.send(resized(700.0))).as_deref(), Some("rain"), "the compositor gives the last size late");
    desk.now += LONGEST_TIME_TO_OPEN;
    assert_eq!(revealed(desk.send(resized(800.0))), None);

    desk.send(shown(900.0));
    desk.send(Message::ShowScene("dunes".into()));
    assert_eq!(revealed(desk.send(resized(700.0))), None, "the user is at work");
}

#[test]
fn a_window_with_changing_scenes_opens_at_the_top() {
    for scenes in ["\"all\"", "[\"rain\", \"orbits\"]"] {
        let mut desk = Desk::new(&format!("scene = {scenes}\n"));
        assert_eq!(revealed(desk.send(Message::Shown(Size::new(900.0, 720.0)))), None, "{scenes}");
    }
}
