use std::env;
use std::path::PathBuf;
use std::sync::mpsc;
use std::time::Instant;

use boardmarked::ipc::Status;
use boardmarked::scenes::Broken;
use boardmarked::{Dirs, Theme, files};
use iced::advanced::clipboard;
use iced::advanced::graphics::text::font_system;
use iced::advanced::renderer::{Headless, Style};
use iced::advanced::widget::operation::{Outcome, Scrollable};
use iced::advanced::widget::{Id, Operation};
use iced::keyboard::key::{Named, NativeCode, Physical};
use iced::keyboard::{self, Key};
use iced::{Event, Pixels, Rectangle, Renderer, Size, Vector, mouse, window};
use iced_runtime::user_interface::{Cache, UserInterface};

use crate::app::{App, Control, Effect, Message, Page};
use crate::disk::Disk;
use crate::pictures::{self, Picture, Wanted};
use crate::reveal::Reveal;
use crate::{style, view};

pub fn renderer() -> Renderer {
    let mut fonts = font_system().write().expect("no other test panicked");
    fonts.load_font(include_bytes!("../fonts/B612-Regular.ttf").as_slice().into());
    fonts.load_font(include_bytes!("../fonts/B612-Bold.ttf").as_slice().into());
    drop(fonts);
    let renderer = <Renderer as Headless>::new(style::REGULAR, Pixels(16.0), None);
    iced::futures::executor::block_on(renderer).expect("the software renderer always works")
}

pub fn draw(app: &App, renderer: &mut Renderer) -> (Size<u32>, Vec<u8>) {
    let mut ui = UserInterface::build(view::view(app), app.size_px, Cache::new(), renderer);
    let event = Event::Window(window::Event::RedrawRequested(Instant::now()));
    let _ = ui.update(&[event], mouse::Cursor::Unavailable, renderer, &mut clipboard::Null, &mut Vec::new());
    let theme = style::iced_theme(app.theme);
    ui.draw(renderer, &theme, &Style { text_color: style::TEXT.on(&theme) }, mouse::Cursor::Unavailable);
    let size = Size::new(app.size_px.width as u32, app.size_px.height as u32);
    (size, renderer.screenshot(size, 1.0, style::PAPER.on(&theme)))
}

fn save(app: &App, renderer: &mut Renderer, name: &str) {
    let (size, pixels) = draw(app, renderer);
    let mut data = Vec::new();
    let mut encoder = png::Encoder::new(&mut data, size.width, size.height);
    encoder.set_color(png::ColorType::Rgba);
    encoder.write_header().unwrap().write_image_data(&pixels).unwrap();
    let dir = PathBuf::from(env::var_os("SNAPSHOTS").expect("the directory for the pictures"));
    files::write(&dir.join(format!("gui2-{}-{name}.png", app.theme)), &data).unwrap();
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

fn status(theme: Theme, outputs: &[(&str, &str, &str, Option<&str>)]) -> Status {
    let output = |(name, scene, state, error): &(&str, &str, &str, Option<&str>)| {
        serde_json::json!({
            "name": name, "width": 3440, "height": 1440, "refresh": 144.0, "scene": scene, "state": state,
            "fps": 30.0, "scale": 1.0, "gpu_ms": 0.31, "error": error,
        })
    };
    let outputs: Vec<_> = outputs.iter().map(output).collect();
    serde_json::from_value(serde_json::json!({
        "version": "0.1.0", "pid": 1, "config": "/", "error": null, "theme": theme, "outputs": outputs,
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

fn shipped_scenes() -> Dirs {
    Dirs {
        config: "/nonexistent/config.toml".into(),
        user_scenes: concat!(env!("CARGO_MANIFEST_DIR"), "/../../scenes").into(),
        system_scenes: "/nonexistent".into(),
        socket: "/nonexistent/socket".into(),
    }
}

#[test]
fn every_control_of_the_tab_key_is_in_the_window() {
    let mut renderer = renderer();
    let dirs = shipped_scenes();
    let now = Instant::now();
    for (width, page) in
        [(500.0, Page::Scenes), (500.0, Page::Settings), (1100.0, Page::Scenes), (1700.0, Page::Scenes)]
    {
        let mut app = App::new(dirs.clone(), Disk::read(&dirs), Size::new(width, 700.0));
        app.page = page;
        for rich in [false, true] {
            if rich {
                let mut status =
                    status(Theme::Dark, &[("DP-1", "drift", "running", None), ("DP-2", "drift", "running", None)]);
                status.error = Some("line 1: no".into());
                app.update(Message::Daemon(Some(status)), now);
                app.update(Message::Press(Control::Monitor(Some("DP-1".into()))), now);
                app.update(Message::ShowScene("drift".into()), now);
                app.update(Message::Slide(Control::Show, 1.0), now);
                app.update(Message::Slide(Control::Speed, 2.0), now);
                app.deleting = Some(("drift".into(), "/nonexistent".into()));
                app.update(Message::Press(Control::Param("color".into())), now);
                app.grid_cursor = Some("drift".into());
            }
            let mut ids = Ids::default();
            let mut ui = UserInterface::build(view::view(&app), app.size_px, Cache::new(), &mut renderer);
            ui.operate(&renderer, &mut ids);
            for control in app.controls() {
                let id = if control == Control::Grid { view::card_id("drift") } else { view::id(&control) };
                let found = ids.0.contains(&id) || control == Control::Filter;
                assert!(found, "{control:?} is not in a window of {width}, page {page:?}");
            }
            assert_eq!(
                app.controls().contains(&Control::HsvChannel(2)),
                rich && !(app.is_narrow() && page == Page::Scenes)
            );
        }
    }
}

#[derive(Default)]
struct PlaceInGrid {
    target: Option<Id>,
    grid: Rectangle,
    scrolled: f32,
    card: Rectangle,
}

impl Operation for PlaceInGrid {
    fn traverse(&mut self, operate: &mut dyn FnMut(&mut dyn Operation)) {
        operate(self);
    }

    fn scrollable(
        &mut self,
        id: Option<&Id>,
        bounds: Rectangle,
        _content: Rectangle,
        scrolled: Vector,
        _state: &mut dyn Scrollable,
    ) {
        if id == Some(&Id::new("scenes")) {
            (self.grid, self.scrolled) = (bounds, scrolled.y);
        }
    }

    fn container(&mut self, id: Option<&Id>, bounds: Rectangle) {
        if id.is_some() && id == self.target.as_ref() {
            self.card = bounds;
        }
    }
}

#[test]
fn a_wider_window_gives_its_room_to_the_scenes() {
    let mut renderer = renderer();
    let dirs = shipped_scenes();
    let mut settings = Vec::new();
    for width in [view::TWO_PAGES_BELOW_WIDTH, 1100.0, 1545.0, 1900.0, 3440.0] {
        let app = App::new(dirs.clone(), Disk::read(&dirs), Size::new(width, 1000.0));
        let mut place = PlaceInGrid::default();
        let mut ui = UserInterface::build(view::view(&app), app.size_px, Cache::new(), &mut renderer);
        ui.operate(&renderer, &mut place);
        assert!(place.grid.width > width / 2.0, "{width}: the scenes get only {}", place.grid.width);
        settings.push(width - place.grid.width);
    }
    assert!(settings.windows(2).all(|pair| pair[0] == pair[1]), "{settings:?}");
}

#[test]
fn the_first_frame_shows_the_chosen_scene() {
    let mut renderer = renderer();
    let dirs = shipped_scenes();
    let mut app = App::new(dirs.clone(), Disk::read(&dirs), Size::new(1100.0, 720.0));
    let real = Size::new(900.0, 400.0);
    let mut messages = Vec::new();
    let mut ui = UserInterface::build(view::view(&app), real, Cache::new(), &mut renderer);
    let redraw = Event::Window(window::Event::RedrawRequested(Instant::now()));
    let _ = ui.update(&[redraw], mouse::Cursor::Unavailable, &mut renderer, &mut clipboard::Null, &mut messages);
    let cache = ui.into_cache();
    let effects: Vec<_> = messages.into_iter().flat_map(|message| app.update(message, Instant::now())).collect();
    assert_eq!(effects, [Effect::RevealScene("terrain".into())]);
    assert_eq!(app.size_px, real);

    let mut ui = UserInterface::build(view::view(&app), real, cache, &mut renderer);
    let target = view::card_id("terrain");
    let mut next: Option<Box<dyn Operation>> = Some(Box::new(Reveal::new(target.clone())));
    while let Some(mut operation) = next.take() {
        ui.operate(&renderer, &mut operation);
        if let Outcome::Chain(chained) = operation.finish() {
            next = Some(chained);
        }
    }
    let mut place = PlaceInGrid { target: Some(target), ..Default::default() };
    ui.operate(&renderer, &mut place);
    let top = place.card.y - place.scrolled;
    assert!(place.scrolled > 0.0 && place.card.height > 0.0, "the scene is not in the first rows");
    assert!(top >= place.grid.y && top + place.card.height <= place.grid.y + place.grid.height);
}

#[test]
#[ignore = "writes pictures to look at"]
fn draws_the_window_in_many_states() {
    [Theme::Dark, Theme::Light].into_iter().for_each(draw_in);
}

fn draw_in(theme: Theme) {
    let mut renderer = renderer();
    let dirs = Dirs::from_env();
    let now = Instant::now();
    let running = Message::Daemon(Some(status(theme, &[("DP-1", "contours", "running", None)])));
    let mut pictures = Vec::new();
    let (sender, receiver) = mpsc::channel();
    sender.send(Wanted::Scenes(Disk::read(&dirs).scenes)).unwrap();
    drop(sender);
    pictures::draw_missing(&receiver, &pictures::cache_dir(), theme, |id, _, picture| pictures.push((id, picture)));
    let set = |app: &mut App, key: &str, value: &str| crate::app::apply(&mut app.config, key, Some(value)).unwrap();
    let open = |width: f32, height: f32| {
        let mut app = App::new(dirs.clone(), Disk::read(&dirs), Size::new(width, height));
        app.update(Message::Desktop(theme), now);
        for (id, picture) in &pictures {
            app.update(Message::Picture(id.clone(), theme, picture.clone()), now);
        }
        app.frame_gpu_ms = [("contours", 0.31), ("drift", 0.42), ("ink", 0.85)].map(|(id, ms)| (id.into(), ms)).into();
        app
    };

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
            app.grid_pictures
                .extend(app.grid_pictures.get(&app.scenes[i % 7].id).cloned().map(|handle| (scene.id.clone(), handle)));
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
            Message::Daemon(Some(status(
                theme,
                &[("DP-1", "drift", "running", None), ("HDMI-A-1", "contours", "covered", Some(error))],
            ))),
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
        app.update(Message::Daemon(Some(status(theme, &[("DP-1", "polyhedra", "running", None)]))), now);
        let mut disk = Disk::read(&dirs);
        let mut fingerprints = disk.fingerprints.clone();
        let mut write = |app: &mut App, id: &str, broken: Option<&str>| {
            fingerprints.insert(id.into(), fingerprints.len() as u64);
            disk.fingerprints = fingerprints.clone();
            disk.sequence += 1000;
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
        app.update(Message::Picture("tide-pool".into(), theme, Picture::Failed(error.into())), now);
        app.config = Disk::read(&dirs).config;
        set(&mut app, "scene", "polyhedra");
        save(&app, &mut renderer, &format!("{width}-agent"));
        app.scale = 1.5;
        app.update(Message::Window(window::Event::Resized(Size::new(width * 1.5, height * 1.5))), now);
        app.update(Message::AskToDelete("slow-rain".into()), now);
        save(&app, &mut renderer, &format!("{width}-delete-scale-1.5"));
    }
    let failed = pictures.iter().filter(|(_, picture)| matches!(picture, Picture::Failed(_)));
    println!("no picture of: {:?}", failed.map(|(id, _)| id).collect::<Vec<_>>());
}
