//! Draws the window without a compositor, with the renderer that the program uses.
//!
//! `SNAPSHOTS=/some/dir cargo test -p boardmarked-gui -- --ignored draws` writes pictures of the window as it is with
//! the scenes and the config that the XDG variables point to.

use std::env;
use std::path::PathBuf;
use std::sync::mpsc;
use std::time::Instant;

use boardmarked::ipc::Status;
use boardmarked::scenes::Broken;
use boardmarked::{Dirs, files};
use iced::advanced::clipboard;
use iced::advanced::graphics::text::font_system;
use iced::advanced::renderer::{Headless, Style};
use iced::advanced::widget::{Id, Operation};
use iced::keyboard::key::{Named, NativeCode, Physical};
use iced::keyboard::{self, Key};
use iced::{Event, Pixels, Rectangle, Renderer, Size, Theme, mouse, window};
use iced_runtime::user_interface::{Cache, UserInterface};

use crate::app::{App, Control, Message, Page};
use crate::disk::Disk;
use crate::pictures::{self, Picture};
use crate::{style, view};

pub fn renderer() -> Renderer {
    let mut fonts = font_system().write().expect("no other test panicked");
    fonts.load_font(include_bytes!("../fonts/B612-Regular.ttf").as_slice().into());
    fonts.load_font(include_bytes!("../fonts/B612-Bold.ttf").as_slice().into());
    drop(fonts);
    let renderer = <Renderer as Headless>::new(style::REGULAR, Pixels(16.0), None);
    iced::futures::executor::block_on(renderer).expect("the software renderer always works")
}

/// RGBA pixels of the window.
pub fn draw(app: &App, renderer: &mut Renderer) -> (Size<u32>, Vec<u8>) {
    let mut ui = UserInterface::build(view::view(app), app.size, Cache::new(), renderer);
    let event = Event::Window(window::Event::RedrawRequested(Instant::now()));
    let _ = ui.update(&[event], mouse::Cursor::Unavailable, renderer, &mut clipboard::Null, &mut Vec::new());
    ui.draw(renderer, &Theme::Dark, &Style { text_color: style::TEXT }, mouse::Cursor::Unavailable);
    let size = Size::new(app.size.width as u32, app.size.height as u32);
    (size, renderer.screenshot(size, 1.0, style::PAPER))
}

fn save(app: &App, renderer: &mut Renderer, name: &str) {
    let (size, pixels) = draw(app, renderer);
    let mut data = Vec::new();
    let mut encoder = png::Encoder::new(&mut data, size.width, size.height);
    encoder.set_color(png::ColorType::Rgba);
    encoder.write_header().unwrap().write_image_data(&pixels).unwrap();
    let dir = PathBuf::from(env::var_os("SNAPSHOTS").expect("the directory for the pictures"));
    files::write(&dir.join(format!("gui-{name}.png")), &data).unwrap();
}

fn key(name: Named) -> keyboard::Event {
    let key = Key::Named(name);
    keyboard::Event::KeyPressed {
        modified_key: key.clone(),
        key,
        physical_key: Physical::Unidentified(NativeCode::Unidentified),
        location: keyboard::Location::Standard,
        modifiers: keyboard::Modifiers::empty(),
        text: None,
        repeat: false,
    }
}

fn status(outputs: &[(&str, &str, &str, Option<&str>)]) -> Status {
    let output = |(name, scene, state, error): &(&str, &str, &str, Option<&str>)| {
        serde_json::json!({
            "name": name, "width": 3440, "height": 1440, "refresh": 144.0, "scene": scene, "state": state,
            "fps": 30.0, "scale": 1.0, "gpu_ms": 0.31, "error": error,
        })
    };
    let outputs: Vec<_> = outputs.iter().map(output).collect();
    serde_json::from_value(serde_json::json!({
        "version": "0.1.0", "pid": 1, "config": "/", "error": null, "outputs": outputs,
    }))
    .unwrap()
}

#[derive(Default)]
struct Ids(Vec<Id>);

impl Operation for Ids {
    fn traverse(&mut self, operate: &mut dyn FnMut(&mut dyn Operation)) {
        operate(self);
    }

    fn container(&mut self, id: Option<&Id>, bounds: Rectangle) {
        assert!(bounds.width >= 0.0);
        self.0.extend(id.cloned());
    }
}

/// The order of the Tab key and the view are written in two places.
#[test]
fn every_control_of_the_tab_key_is_in_the_window() {
    let mut renderer = renderer();
    let dirs = Dirs {
        config: "/nonexistent/config.toml".into(),
        user_scenes: concat!(env!("CARGO_MANIFEST_DIR"), "/../../scenes").into(),
        system_scenes: "/nonexistent".into(),
        socket: "/nonexistent/socket".into(),
        shadertoy_key: "/nonexistent/key".into(),
    };
    let now = Instant::now();
    for (width, page) in
        [(500.0, Page::Scenes), (500.0, Page::Settings), (1100.0, Page::Scenes), (1700.0, Page::Scenes)]
    {
        let mut app = App::new(dirs.clone(), Disk::read(&dirs), Size::new(width, 700.0));
        app.page = page;
        for rich in [false, true] {
            if rich {
                let mut status = status(&[("DP-1", "drift", "running", None), ("DP-2", "drift", "running", None)]);
                status.error = Some("line 1: no".into());
                app.update(Message::Daemon(Some(status)), now);
                app.update(Message::Press(Control::Monitor(Some("DP-1".into()))), now);
                app.update(Message::Pick("drift".into()), now);
                app.update(Message::Slide(Control::Show, 1.0), now);
                app.update(Message::Slide(Control::Speed, 2.0), now);
                app.deleting = Some(("drift".into(), "/nonexistent".into()));
                app.update(Message::Press(Control::Param("color".into())), now);
                app.cursor = Some("drift".into());
            }
            let mut ids = Ids::default();
            let mut ui = UserInterface::build(view::view(&app), app.size, Cache::new(), &mut renderer);
            ui.operate(&renderer, &mut ids);
            for control in app.controls() {
                let id = if control == Control::Grid { view::card_id("drift") } else { view::id(&control) };
                let found = ids.0.contains(&id) || control == Control::Filter;
                assert!(found, "{control:?} is not in a window of {width}, page {page:?}");
            }
            assert_eq!(
                app.controls().contains(&Control::Channel(2)),
                rich && !(app.is_narrow() && page == Page::Scenes)
            );
        }
    }
}

#[test]
#[ignore = "writes pictures to look at"]
fn draws_the_window_in_many_states() {
    let mut renderer = renderer();
    let dirs = Dirs::from_env();
    let now = Instant::now();
    let running = Message::Daemon(Some(status(&[("DP-1", "contours", "running", None)])));
    let mut pictures = Vec::new();
    let (sender, receiver) = mpsc::channel();
    sender.send(Disk::read(&dirs).scenes).unwrap();
    drop(sender);
    pictures::work(&receiver, &pictures::cache_dir(), |id, picture| pictures.push((id, picture)));
    let open = |width: f32, height: f32| {
        let mut app = App::new(dirs.clone(), Disk::read(&dirs), Size::new(width, height));
        for (id, picture) in &pictures {
            app.update(Message::Picture(id.clone(), picture.clone()), now);
        }
        app.costs = [("contours", 0.31), ("drift", 0.42), ("ink", 0.85)].map(|(id, ms)| (id.into(), ms)).into();
        app
    };
    let set = |app: &mut App, key: &str, value: &str| crate::app::apply(&mut app.config, key, Some(value)).unwrap();

    for (width, height) in [(500.0, 700.0), (1100.0, 720.0), (1700.0, 900.0), (3000.0, 1300.0)] {
        let mut app = open(width, height);
        set(&mut app, "scene", "contours");
        app.update(running.clone(), now);
        save(&app, &mut renderer, &format!("{width}"));
        app.page = Page::Settings;
        if app.is_narrow() {
            save(&app, &mut renderer, &format!("{width}-settings"));
        }

        let long = "The Quick Brown Fox That Jumped Over All Lazy Dogs of the Whole Neighborhood";
        app.scenes = (0..40)
            .map(|i| {
                let mut scene = app.scenes[i % app.scenes.len()].clone();
                if i >= app.scenes.len() {
                    scene.id = format!("scene-{i}");
                    scene.name = if i % 5 == 0 { long.into() } else { format!("{} {i}", scene.name) };
                }
                scene
            })
            .collect();
        for (i, scene) in app.scenes.iter().enumerate() {
            let picture = app.pictures.get(&app.scenes[i % 7].id).cloned();
            app.pictures.extend(picture.map(|picture| (scene.id.clone(), picture)));
            app.scaled.extend(app.scaled.get(&app.scenes[i % 7].id).cloned().map(|handle| (scene.id.clone(), handle)));
        }
        app.page = Page::Scenes;
        for _ in 0..5 {
            app.update(Message::Key(key(Named::ArrowRight)), now);
        }
        save(&app, &mut renderer, &format!("{width}-40"));

        let mut app = open(width, height);
        app.scenes.retain(|scene| scene.id == "terrain");
        save(&app, &mut renderer, &format!("{width}-1-no-daemon"));

        let mut app = open(width, height);
        set(&mut app, "scene", "[\"contours\", \"drift\", \"polyhedra\"]");
        set(&mut app, "scenes.drift.speed", "0.4");
        let error = "ink/buffer-a.frag:41: 'smoothstp' : no matching overloaded function found";
        app.update(
            Message::Daemon(Some(status(&[
                ("DP-1", "drift", "running", None),
                ("HDMI-A-1", "contours", "covered", Some(error)),
            ]))),
            now,
        );
        app.update(Message::Key(key(Named::Escape)), now);
        app.focus = Some(Control::Speed);
        save(&app, &mut renderer, &format!("{width}-rotation-error"));
        app.page = Page::Settings;
        if app.is_narrow() {
            save(&app, &mut renderer, &format!("{width}-rotation-settings"));
        }

        let mut app = open(width, height);
        set(&mut app, "scene", "polyhedra");
        app.update(Message::Daemon(Some(status(&[("DP-1", "polyhedra", "running", None)]))), now);
        // An agent writes a scene: first the directory, then a shader with an error, then one that works.
        let mut disk = Disk::read(&dirs);
        let mut versions = disk.versions.clone();
        let mut write = |app: &mut App, id: &str, broken: Option<&str>| {
            versions.insert(id.into(), versions.len() as u64);
            disk.versions = versions.clone();
            disk.at += 1000;
            let dir = dirs.user_scenes.join(id);
            disk.broken.extend(broken.map(|error| Broken { id: id.into(), dir: dir.clone(), error: error.into() }));
            if broken.is_none() {
                let mut scene = disk.scenes[0].clone();
                (scene.id, scene.name, scene.dir) = (id.into(), id.replace('-', " "), dir);
                scene.user = true;
                disk.scenes.push(scene);
            }
            app.update(Message::Disk(disk.clone()), now);
        };
        write(&mut app, "ferns", Some("ferns/scene.toml, line 3: unknown key \"frga\""));
        write(&mut app, "slow-rain", None);
        write(&mut app, "tide-pool", None);
        let error = "tide-pool/image.frag:8: '*' : wrong operand types: no operation '*' exists that takes a left-hand operand of type 'highp 4-component vector of float' and a right operand of type '4-component vector of bool'";
        app.update(Message::Picture("tide-pool".into(), Picture::Failed(error.into())), now);
        app.config = Disk::read(&dirs).config;
        set(&mut app, "scene", "polyhedra");
        save(&app, &mut renderer, &format!("{width}-agent"));
        app.scale = 1.5;
        app.update(Message::Window(window::Event::Resized(Size::new(width * 1.5, height * 1.5))), now);
        app.update(Message::Delete("slow-rain".into()), now);
        save(&app, &mut renderer, &format!("{width}-delete-scale-1.5"));
    }
    let failed = pictures.iter().filter(|(_, picture)| matches!(picture, Picture::Failed(_)));
    println!("no picture of: {:?}", failed.map(|(id, _)| id).collect::<Vec<_>>());
}
