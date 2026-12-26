use boardmarked::Theme;
use boardmarked::scenes::ParamValue;
use iced::advanced::text::{Paragraph as _, Text};
use iced::alignment::{Horizontal, Vertical};
use iced::widget::{
    Id, button, column, container, hover, image, mouse_area, row, scrollable, sensor, slider, space, stack, text,
    text_input,
};
use iced::{Color, Element, Fill, FillPortion, Length, Padding, Pixels, Shrink, Size, mouse};

use crate::app::{App, Card, Control, Message, Page, decimal, is_named, position_of_speed, web_source};
use crate::color::{Hsv, rgb};
use crate::crisp::{self, Crisp, pt, px};
use crate::glide::Glide;
use crate::pictures::Picture;
use crate::style::{
    self, ACCENT, BODY, EDGE, ERROR, FAINT, GRAY, HANDLE, LINE, MOUNT, PAPER, SMALL, TEXT, TITLE, Tone,
};

pub const TWO_PAGES_BELOW_WIDTH: f32 = 820.0;
const TWO_PANELS_FROM_WIDTH: f32 = 1500.0;
const PANEL_WIDTH: f32 = 380.0;
const MAX_PANEL_WIDTH: f32 = 620.0;
const WIDEST_LETTER_EM: f32 = 0.75;
const AVERAGE_LETTER_EM: f32 = 0.62;
const LETTER_OF_A_FIGURE_EM: f32 = 0.66;
const MIN_CARD_WIDTH: f32 = 200.0;
const MAX_CARD_WIDTH: f32 = 300.0;
const CARD_HEIGHT_BESIDE_PICTURE: f32 = 42.0;
const HEIGHT_AROUND_GRID: f32 = 170.0;
const GAP: f32 = 10.0;
const EDGES: f32 = 16.0;
const FOCUS_FRAME: f32 = 4.0;
const MOUNT_OF_A_PICTURE_ON_LIGHT_PAPER: f32 = 5.0;
const LABEL_WIDTH: f32 = 128.0;
const LINE_HEIGHT_EM: f32 = 1.3;

type Piece<'a> = Element<'a, Message>;

pub fn view(app: &App) -> Piece<'_> {
    crisp::set_scale(app.scale);
    sensor(Crisp(page(app))).on_show(Message::Shown).into()
}

fn page(app: &App) -> Piece<'_> {
    let mut page = column![top(app), line()];
    for strip in strips(app) {
        page = page.push(strip).push(line());
    }
    let body: Piece = if app.is_narrow() {
        match app.page {
            Page::Scenes => scenes(app),
            Page::Settings => panel("settings", column![scene_settings(app), line(), general(app)].into(), Fill),
        }
    } else if app.logical_width() < TWO_PANELS_FROM_WIDTH {
        let settings = column![scene_settings(app), line(), general(app)].into();
        row![scenes(app), upright(), panel("settings", settings, px(PANEL_WIDTH).into())].into()
    } else {
        let scene = panel("settings", scene_settings(app), px(PANEL_WIDTH).into());
        row![scenes(app), upright(), scene, upright(), panel("general", general(app), px(PANEL_WIDTH).into())].into()
    };
    page = page.push(container(body).height(Fill)).push(line()).push(shortcuts(app));
    container(page).width(Fill).height(Fill).into()
}

fn pad(vertical: f32, horizontal: f32) -> Padding {
    Padding::from([px(vertical), px(horizontal)])
}

fn line<'a>() -> Piece<'a> {
    container(space().width(Fill).height(px(1.0))).style(style::fill(LINE)).into()
}

fn upright<'a>() -> Piece<'a> {
    container(space().width(px(1.0)).height(Fill)).style(style::fill(LINE)).into()
}

fn words<'a>(content: impl text::IntoFragment<'a>, size: f32, tone: Tone) -> iced::widget::Text<'a> {
    text(content).size(pt(size)).style(style::ink(tone))
}

fn short<'a>(content: &str, size: f32, width: f32) -> iced::widget::Text<'a> {
    text(shorten(content, size, width)).size(pt(size)).wrapping(text::Wrapping::None)
}

pub fn shorten(content: &str, size: f32, width: f32) -> String {
    let measure = |content: &str| {
        iced::advanced::graphics::text::Paragraph::with_text(Text {
            content,
            bounds: Size::INFINITE,
            size: Pixels(pt(size)),
            line_height: text::LineHeight::default(),
            font: style::REGULAR,
            align_x: text::Alignment::Left,
            align_y: Vertical::Top,
            shaping: text::Shaping::Advanced,
            wrapping: text::Wrapping::None,
        })
        .min_width()
    };
    let clearly_fits = content.chars().count() as f32 * pt(size) * WIDEST_LETTER_EM <= width;
    if clearly_fits || measure(content) <= width {
        return content.to_owned();
    }
    let ends: Vec<usize> = content.char_indices().map(|(at, _)| at).collect();
    let cut = |count: usize| format!("{}…", content[..ends[count]].trim_end());
    let fitting = (0..ends.len()).collect::<Vec<_>>().partition_point(|count| measure(&cut(*count)) <= width);
    cut(fitting.saturating_sub(1))
}

pub fn id(control: &Control) -> Id {
    Id::from(format!("{control:?}"))
}

pub fn card_id(scene: &str) -> Id {
    Id::from(format!("scene {scene}"))
}

fn focusable<'a>(app: &App, control: &Control, content: impl Into<Piece<'a>>) -> container::Container<'a, Message> {
    container(content).id(id(control)).style(style::focus(app.shows_focus(control))).padding(px(1.0))
}

fn action<'a>(app: &App, control: Control, label: &'a str, tone: Tone) -> Piece<'a> {
    let label = text(label).size(pt(BODY));
    let pressed = Message::Press(control.clone());
    focusable(app, &control, button(label).padding(pad(4.0, 9.0)).style(style::action(tone)).on_press(pressed)).into()
}

fn option<'a>(label: String, chosen: bool, message: Message) -> Piece<'a> {
    let under = container(space().width(Fill).height(px(1.0))).style(style::fill(if chosen { ACCENT } else { PAPER }));
    let balance = space().height(px(1.0));
    let label = column![balance, text(label).size(pt(BODY)).wrapping(text::Wrapping::None), under]
        .spacing(px(2.0))
        .width(Shrink);
    button(label).padding(0).style(style::plain(if chosen { TEXT } else { FAINT })).on_press(message).into()
}

fn top(app: &App) -> Piece<'_> {
    let mut left = row![].spacing(px(16.0)).align_y(Vertical::Center);
    let mut below = None;
    let mut monitors = row![].spacing(px(6.0)).align_y(Vertical::Center);
    if app.outputs().len() > 1 {
        let names = app.outputs().iter().map(|output| Some(output.name.clone()));
        for name in std::iter::once(None).chain(names) {
            let label = name.clone().unwrap_or_else(|| "All monitors".into());
            let control = Control::Monitor(name.clone());
            let tab = option(label, app.monitor == name, Message::Press(control.clone()));
            monitors = monitors.push(focusable(app, &control, tab).padding(pad(1.0, 4.0)));
        }
    }
    if !app.is_narrow() {
        left = left.push((app.outputs().len() > 1).then_some(monitors)).push(readout(app));
    } else {
        let mut pages = row![].spacing(px(6.0));
        for (page, label) in [(Page::Scenes, "Scenes"), (Page::Settings, "Settings")] {
            let control = Control::Page(page);
            let tab = option(label.into(), app.page == page, Message::Press(control.clone()));
            pages = pages.push(focusable(app, &control, tab).padding(pad(1.0, 4.0)));
        }
        left = left.push(pages);
        if app.outputs().len() > 1 || app.rotates() {
            below = Some(row![monitors, readout(app)].spacing(px(16.0)).align_y(Vertical::Center));
        } else {
            left = left.push(readout(app));
        }
    }
    let mut right = row![].spacing(px(4.0));
    if app.can_step() {
        right = right.push(action(app, Control::Previous, "Previous", GRAY));
        right = right.push(action(app, Control::Next, "Next", GRAY));
    }
    if app.daemon.is_none() && !app.starting {
        right = right.push(action(app, Control::Start, "Start", ACCENT));
    }
    if app.daemon.is_some() {
        let (label, color) = if app.paused() { ("Resume", ACCENT) } else { ("Pause", GRAY) };
        right = right.push(action(app, Control::Pause, label, color));
    }
    let bar = row![container(left).width(Fill).clip(true), right].spacing(px(12.0)).align_y(Vertical::Center);
    let below = below.map(|below| container(below).padding(Padding { bottom: px(10.0), ..pad(0.0, EDGES) }).clip(true));
    column![container(bar).padding(pad(0.0, EDGES)).center_y(px(44.0))].push(below).into()
}

fn readout(app: &App) -> Piece<'_> {
    let Some(output) = app.output() else {
        let (state, color) = match (&app.daemon, app.starting) {
            (Some(_), _) => ("No monitor", GRAY),
            (None, true) => ("Starting", GRAY),
            (None, false) if app.is_narrow() => ("Not running", TEXT),
            (None, false) => ("Not running. Changes are saved and show when the wallpaper starts.", TEXT),
        };
        return words(state, BODY, color).into();
    };
    let state = match output.state.as_str() {
        "running" => "Running",
        "covered" => "Covered by a window",
        "paused" => "Paused",
        "still" => "Still picture",
        "disabled" => "Off on this monitor",
        other => other,
    };
    let mut parts = row![words(state, BODY, if output.state == "paused" { ACCENT } else { GRAY })].spacing(px(16.0));
    let figure =
        |value: String, unit: &'static str| row![words(value, BODY, TEXT), words(unit, BODY, FAINT)].spacing(px(4.0));
    if output.state == "running" || output.state == "covered" {
        if let Some(fps) = output.fps {
            parts = parts.push(figure(decimal(fps, 0.1), "fps"));
        }
        if let Some(ms) = output.gpu_ms {
            parts = parts.push(figure(format!("{ms:.2}"), "ms GPU"));
        }
    }
    parts.wrap().into()
}

fn strips(app: &App) -> Vec<Piece<'_>> {
    let mut strips = Vec::new();
    if let Some((id, _)) = &app.deleting {
        let name = app.scenes.iter().find(|scene| scene.id == *id).map_or(id, |scene| &scene.name);
        let answers = row![
            action(app, Control::ConfirmDelete, "Move to the trash", ACCENT),
            action(app, Control::KeepScene, "Keep it", GRAY)
        ];
        strips.push(strip(format!("Delete {name}?"), TEXT, Some(answers.spacing(px(4.0)).into())));
    }
    if let Some(error) = app.config_error() {
        let open = action(app, Control::EditConfig, "Open the file", TEXT);
        strips.push(strip(format!("{error}. Until you correct it, the previous settings stay."), ERROR, Some(open)));
    }
    for output in app.outputs() {
        if let Some(error) = &output.error {
            strips.push(strip(format!("{}: {error}", output.name), ERROR, None));
        }
    }
    if let Some(problem) = &app.problem {
        strips.push(strip(problem.clone(), ERROR, None));
    }
    strips
}

fn strip<'a>(message: String, tone: Tone, act: Option<Piece<'a>>) -> Piece<'a> {
    let message = words(message, BODY, tone).width(Fill).wrapping(text::Wrapping::WordOrGlyph);
    container(row![message].push(act).spacing(px(12.0)).align_y(Vertical::Center)).padding(pad(7.0, EDGES)).into()
}

fn shortcuts(app: &App) -> Piece<'_> {
    let mut keys = vec![("/", "filter")];
    if app.daemon.is_some() {
        keys.push(("Space", if app.paused() { "resume" } else { "pause" }));
    }
    if app.can_step() {
        keys.push(("N P", "next, previous"));
    }
    keys.push(("Tab, arrows, Enter", "move, change, show"));
    keys.push(("Del", "reset"));
    if app.cards().iter().any(|card| app.is_own(card.dir)) {
        keys.push(("Shift+Del", "delete"));
    }
    keys.push(("Ctrl+Q", "quit"));
    let mut list = row![].spacing(px(18.0));
    let mut left = app.logical_width() - 2.0 * EDGES;
    for (key, meaning) in keys {
        left -= (key.len() + meaning.len()) as f32 * SMALL * AVERAGE_LETTER_EM + 24.0;
        if left < 0.0 {
            break;
        }
        list = list.push(row![words(key, SMALL, GRAY), words(meaning, SMALL, FAINT)].spacing(px(6.0)));
    }
    container(list).padding(pad(0.0, EDGES)).center_y(px(28.0)).into()
}

pub fn columns(app: &App) -> usize {
    let width = grid_width(app.logical_width()) + GAP;
    let most = (width / (MIN_CARD_WIDTH + GAP)).floor().max(1.0) as usize;
    let least = (width / (MAX_CARD_WIDTH + GAP)).ceil() as usize;
    let fits = |columns: &usize| {
        let picture = (width / *columns as f32 - GAP) * 9.0 / 16.0;
        (app.scenes.len() + app.broken.len()).div_ceil(*columns) as f32 * (picture + CARD_HEIGHT_BESIDE_PICTURE)
            <= app.size_px.height / app.scale - HEIGHT_AROUND_GRID
    };
    (least..most).find(fits).unwrap_or(most)
}

fn grid_width(window: f32) -> f32 {
    let panels = if window < TWO_PAGES_BELOW_WIDTH {
        0.0
    } else if window < TWO_PANELS_FROM_WIDTH {
        PANEL_WIDTH + 1.0
    } else {
        2.0 * PANEL_WIDTH + 2.0
    };
    window - panels - 2.0 * (EDGES - FOCUS_FRAME)
}

fn card_width(app: &App) -> f32 {
    ((px(grid_width(app.logical_width())) + px(GAP)) / columns(app) as f32 - px(GAP)).floor()
}

fn mount(app: &App) -> f32 {
    match app.theme {
        Theme::Dark => 0.0,
        Theme::Light => px(MOUNT_OF_A_PICTURE_ON_LIGHT_PAPER),
    }
}

pub fn picture_size(app: &App) -> (u32, u32) {
    crisp::set_scale(app.scale);
    let width = (card_width(app) - 2.0 * (px(FOCUS_FRAME) + px(1.0) + mount(app))).max(16.0);
    (width as u32, (width * 9.0 / 16.0).round() as u32)
}

fn scenes(app: &App) -> Piece<'_> {
    let count = app.scenes.len() + app.broken.len();
    let cards = app.cards();
    let filter = text_input("Filter", &app.filter)
        .id(id(&Control::Filter))
        .on_input(|text| Message::Typed(Control::Filter, text))
        .on_submit(Message::Press(Control::Grid))
        .size(pt(BODY))
        .padding(pad(5.0, 8.0))
        .width(px(180.0))
        .style(style::field);
    let label = match (app.filter.trim().is_empty(), count) {
        (true, 1) => "1 scene".into(),
        (true, _) => format!("{count} scenes"),
        (false, _) => format!("{} of {count}", cards.len()),
    };
    let has_a_time = |card: &Card| app.frame_gpu_ms.contains_key(card.id);
    let explained = cards
        .iter()
        .any(has_a_time)
        .then(|| words("ms: last measured GPU time of a frame", SMALL, FAINT).width(Fill).align_x(Horizontal::Right));
    let head = row![filter, words(label, BODY, FAINT)].push(explained).spacing(px(12.0)).align_y(Vertical::Center);

    let columns = columns(app);
    let members = app.rotation();
    let mut grid = column![].spacing(px(GAP));
    for cards in cards.chunks(columns) {
        let cards = cards.iter().map(|one| card(app, *one, members));
        grid = grid.push(row(cards).spacing(px(GAP)));
    }
    if cards.is_empty() && count > 0 {
        let hint = "No scene has this name, author or tag.";
        grid = grid.push(container(words(hint, BODY, FAINT)).padding(px(FOCUS_FRAME)));
    }
    let more = row![
        words("For more scenes, ask your agent. It learns how from", SMALL, FAINT),
        words("boardmarked guide", SMALL, GRAY)
    ];
    grid = grid.push(container(more.spacing(px(5.0)).wrap()).padding(px(FOCUS_FRAME)));
    let content = column![container(head).padding(pad(0.0, FOCUS_FRAME)), grid].spacing(px(12.0));
    let area = container(content).padding(pad(12.0, EDGES - FOCUS_FRAME));
    Glide(scrollable(area).id("scenes").width(Fill).height(Fill).style(style::scroll).direction(bar()).into()).into()
}

fn bar() -> scrollable::Direction {
    scrollable::Direction::Vertical(scrollable::Scrollbar::new().width(px(4.0)).scroller_width(px(4.0)).margin(px(3.0)))
}

fn card<'a>(app: &'a App, card: Card<'a>, members: Option<&[String]>) -> Piece<'a> {
    let Card { id, dir, scene, error } = card;
    let (inner, height) = picture_size(app);
    let (inner, height) = (inner as f32, height as f32);
    let fresh = app.fresh_word(id);
    let shown_on = scene.map(|scene| app.shown_on(scene)).unwrap_or_default();
    let chosen_without_daemon = app.daemon.is_none() && app.scene().is_some_and(|other| other.id == id);
    let chosen = !shown_on.is_empty() || chosen_without_daemon;
    let mut picture: Piece = match (app.grid_pictures.get(id), app.pictures.get(id), error) {
        (Some(handle), _, None) => image(handle.clone()).width(inner).height(height).into(),
        (_, picture, error) => {
            let (message, color) = match (error, picture) {
                (Some(error), _) => (error, ERROR),
                (_, Some(Picture::Failed(error))) => (error.as_str(), ERROR),
                _ => (if fresh.is_some() { "Drawing" } else { "" }, FAINT),
            };
            let place = dir.to_string_lossy();
            let message = message.replace(&format!("{place}/"), "").replace(&*place, id);
            let from_file_on = message.strip_prefix(&format!("{id}/")).unwrap_or(&message);
            let room = Size::new(inner, height) - Size::new(px(16.0), px(16.0));
            let lines = (room.height / (pt(SMALL) * LINE_HEIGHT_EM)).floor() - 1.0;
            let message = shorten(from_file_on.lines().next().unwrap_or_default(), SMALL, room.width * lines.max(1.0));
            container(words(message, SMALL, color).wrapping(text::Wrapping::WordOrGlyph))
                .padding(px(8.0))
                .width(inner)
                .height(height)
                .clip(true)
                .into()
        }
    };
    if app.is_own(dir) {
        let act = |label: &'static str, message| {
            button(text(label).size(pt(SMALL))).padding(pad(3.0, 6.0)).style(style::plain(GRAY)).on_press(message)
        };
        let acts = row![act("folder", Message::OpenFolder(id.into())), act("delete", Message::AskToDelete(id.into()))];
        let acts = container(acts).style(style::fill(PAPER));
        picture = hover(picture, container(acts).align_right(Fill).align_bottom(Fill));
    }
    let figure = match (app.frame_gpu_ms.get(id), shown_on.as_slice()) {
        (_, monitors) if app.outputs().len() > 1 && !monitors.is_empty() => monitors.join(", "),
        (Some(ms), _) => format!("{ms:.2} ms"),
        (None, _) => String::new(),
    };
    let mut caption = row![].spacing(px(7.0)).align_y(Vertical::Center);
    let right = figure.len() + fresh.map_or(0, |word| word.len() + 2);
    let mut room = inner + 2.0 * mount(app) - px(right as f32 * SMALL * LETTER_OF_A_FIGURE_EM + 10.0);
    if let (Some(members), Some(scene)) = (members, scene) {
        let member = members.iter().any(|name| is_named(scene, name));
        let mark =
            container(space().width(px(7.0)).height(px(7.0))).style(style::fill(if member { ACCENT } else { PAPER }));
        let mark = container(container(mark).padding(px(1.0)).style(style::fill(PAPER)))
            .padding(px(1.0))
            .style(style::fill(if member { ACCENT } else { EDGE }));
        caption = caption
            .push(mouse_area(mark).on_press(Message::ToggleMember(id.into())).interaction(mouse::Interaction::Pointer));
        room -= px(18.0);
    }
    let name = scene.map_or(id, |scene| &scene.name);
    caption = caption
        .push(short(name, BODY, room).width(Fill))
        .push(fresh.map(|word| words(word, SMALL, ACCENT)))
        .push((!figure.is_empty()).then(|| words(figure, SMALL, FAINT)));
    let caption = container(caption).padding(Padding { top: px(6.0), right: px(1.0), bottom: px(2.0), left: px(1.0) });
    let picture = container(picture).padding(mount(app)).style(style::fill(MOUNT));
    let content = column![container(picture).padding(px(1.0)), caption.style(style::fill(PAPER))];
    let in_grid = app.shows_focus(&Control::Grid) || app.shows_focus(&Control::Filter);
    let focused = in_grid && app.grid_cursor.as_deref() == Some(id);
    let card = button(content).padding(0).style(style::card(chosen));
    let card = card.on_press_maybe(scene.map(|_| Message::ShowScene(id.into())));
    container(card).id(card_id(id)).padding(px(FOCUS_FRAME)).width(card_width(app)).style(style::focus(focused)).into()
}

fn panel<'a>(id: &'static str, content: Piece<'a>, width: Length) -> Piece<'a> {
    let content = container(content).max_width(px(MAX_PANEL_WIDTH));
    Glide(scrollable(content).id(id).width(width).height(Fill).style(style::scroll).direction(bar()).into()).into()
}

fn section<'a>() -> iced::widget::Column<'a, Message> {
    column![].spacing(px(2.0)).padding(pad(12.0, EDGES - 4.0)).width(Fill)
}

fn title<'a>(content: &str, width: f32) -> Piece<'a> {
    container(short(content, TITLE, width).font(style::BOLD).style(style::ink(TEXT))).padding(pad(0.0, 4.0)).into()
}

fn scene_settings(app: &App) -> Piece<'_> {
    let Some(scene) = app.scene() else {
        let problem = match app.scene_name() {
            Some(name) => format!("There is no scene \"{name}\", which the config names. Pick another one."),
            None => "Pick a scene.".into(),
        };
        let problem = words(problem, BODY, GRAY).wrapping(text::Wrapping::WordOrGlyph);
        return section().push(container(problem).padding(pad(0.0, 4.0))).into();
    };
    let mut head = column![title(&scene.name, px(PANEL_WIDTH - 2.0 * EDGES))].spacing(px(5.0));
    if let Some(description) = &scene.description {
        head = head.push(container(words(description, BODY, GRAY)).padding(pad(0.0, 4.0)));
    }
    let by = [scene.author.as_ref().map(|author| format!("by {author}")), scene.license.clone()];
    let by = by.into_iter().flatten().collect::<Vec<_>>().join(", ");
    if !by.is_empty() {
        head = head.push(container(words(by, SMALL, FAINT)).padding(pad(0.0, 4.0)));
    }
    let mut links = row![].spacing(px(6.0));
    let web_source = web_source(scene);
    if let Some(source) = web_source {
        let label = source.trim_start_matches("https://").trim_start_matches("www.");
        links = links.push(link(app, Control::Source, shorten(label, SMALL, px(260.0))));
    }
    if scene.user {
        links = links.push(link(app, Control::Folder, "folder".into()));
        links = links.push(link(app, Control::Delete, "delete".into()));
    }
    if web_source.is_some() || scene.user {
        head = head.push(links);
    }
    let mut list = section().push(head).push(space().height(px(8.0)));
    let params = app.config.scene_settings(None, scene).params_in(app.theme);
    for param in &scene.params {
        let control = Control::Param(param.name.clone());
        let label = param.label.clone().unwrap_or_else(|| param.name.replace('_', " "));
        match &params[&param.name] {
            ParamValue::Bool(on) => {
                list = list.push(choice(app, control, label, &["off", "on"].map(str::to_owned), usize::from(*on)));
            }
            ParamValue::Color(value) => list = list.push(color(app, control, &param.name, label, value)),
            ParamValue::Int(_) | ParamValue::Float(_) => list = list.push(dial(app, control, label, "")),
        }
    }
    list = list.push(dial(app, Control::Fps, "Frame rate".into(), "fps"));
    list = list.push(speed(app));
    list = list.push(dial(app, Control::Scale, "Resolution".into(), "%"));
    if app.is_scene_changed() {
        let reset = action(app, Control::ResetScene, "Reset the scene", GRAY);
        list = list.push(container(reset).padding(Padding { top: px(8.0), left: px(3.0), ..Padding::ZERO }));
    }
    list.into()
}

fn link<'a>(app: &App, control: Control, label: String) -> Piece<'a> {
    let button = button(text(label).size(pt(SMALL))).padding(pad(1.0, 3.0)).style(style::plain(GRAY));
    focusable(app, &control, button.on_press(Message::Press(control.clone()))).padding(0).into()
}

fn setting<'a>(app: &App, control: &Control, label: String, content: Piece<'a>, value: Piece<'a>) -> Piece<'a> {
    let reset: Piece = if app.is_changed(control) && !matches!(control, Control::HsvChannel(_)) {
        button(text("reset").size(pt(SMALL)))
            .padding(0)
            .style(style::plain(FAINT))
            .on_press(Message::Reset(control.clone()))
            .into()
    } else {
        space().into()
    };
    let own_value_for = app.has_two_values(control).then(|| match app.theme {
        Theme::Dark => words("in the dark theme", SMALL, FAINT),
        Theme::Light => words("in the light theme", SMALL, FAINT),
    });
    let label = column![words(label, BODY, GRAY).wrapping(text::Wrapping::WordOrGlyph)].push(own_value_for);
    let line = row![
        label.width(px(LABEL_WIDTH)),
        container(content).width(Fill),
        container(value).width(px(48.0)).align_x(Horizontal::Right),
        container(reset).width(px(32.0)).align_x(Horizontal::Right),
    ];
    focusable(app, control, line.spacing(px(8.0)).align_y(Vertical::Center)).padding(pad(4.0, 3.0)).into()
}

fn dial<'a>(app: &App, control: Control, label: String, unit: &'static str) -> Piece<'a> {
    let Some(dial) = app.dial(&control) else { return space().into() };
    let value = match unit {
        "%" => format!("{:.0} %", dial.value * 100.0),
        "fps" => format!("{} fps", decimal(dial.value, dial.step)),
        _ => format!("{}{unit}", decimal(dial.value, dial.step)),
    };
    let color = if app.is_changed(&control) { TEXT } else { GRAY };
    setting(app, &control, label, bare_dial(app, control.clone()), words(value, BODY, color).into())
}

fn speed<'a>(app: &App) -> Piece<'a> {
    const NORMAL_SPEED: f64 = 1.0;
    let (Some(speed), Some(dial)) = (app.speed(), app.dial(&Control::Speed)) else { return space().into() };
    let tone = if app.is_changed(&Control::Speed) { TEXT } else { GRAY };
    let value = words(format!("{}×", decimal(speed, 0.01)), BODY, tone);
    let left = position_of_speed(NORMAL_SPEED) as u16;
    let mark = container(space().width(px(1.0)).height(px(7.0))).style(style::fill(EDGE));
    let mark = row![space().width(FillPortion(left)), mark, space().width(FillPortion(dial.max as u16 - left))];
    let mark = container(mark).padding(Padding::from([0.0, px(HANDLE) / 2.0 - px(1.0) / 2.0])).center_y(Fill);
    let slider = stack![bare_dial(app, Control::Speed)].push_under(mark);
    setting(app, &Control::Speed, "Speed".into(), slider.into(), value.into())
}

fn bare_dial<'a>(app: &App, control: Control) -> Piece<'a> {
    let Some(dial) = app.dial(&control) else { return space().into() };
    let changed = control.clone();
    slider(dial.min..=dial.max, dial.value, move |value| Message::Slide(changed.clone(), value))
        .step(dial.step)
        .height(height_with_a_rail_on_whole_pixels(px(13.0), px(1.0)))
        .style(style::dial)
        .into()
}

fn height_with_a_rail_on_whole_pixels(height: f32, rail: f32) -> f32 {
    height + (height - rail) % 2.0
}

fn options<'a>(control: &Control, labels: &[String], chosen: usize) -> Piece<'a> {
    let option = |(index, label): (usize, &String)| {
        option(label.clone(), index == chosen, Message::Slide(control.clone(), index as f64))
    };
    row(labels.iter().enumerate().map(option)).spacing(px(14.0)).into()
}

fn choice<'a>(app: &App, control: Control, label: String, labels: &[String], chosen: usize) -> Piece<'a> {
    let options = options(&control, labels, chosen);
    setting(app, &control, label, options, space().into())
}

fn color<'a>(app: &'a App, control: Control, name: &str, label: String, value: &str) -> Piece<'a> {
    let [r, g, b] = rgb(value).unwrap_or_default();
    let swatch = container(space().width(px(28.0)).height(px(13.0))).style(style::swatch(Color::from_rgb8(r, g, b)));
    let typed = app.unfinished_color.as_ref().filter(|(typing, _)| typing == name).map(|(_, text)| text.as_str());
    let input = control.clone();
    let field = text_input("#rrggbb", typed.unwrap_or(value))
        .id(id(&control))
        .on_input(move |text| Message::Typed(input.clone(), text))
        .on_submit(Message::Press(control.clone()))
        .size(pt(BODY))
        .padding(pad(2.0, 6.0))
        .width(px(80.0))
        .style(style::field);
    let swatch = mouse_area(swatch).on_press(Message::Press(control.clone())).interaction(mouse::Interaction::Pointer);
    let content = row![swatch, field].spacing(px(8.0)).align_y(Vertical::Center);
    let mut lines = column![setting(app, &control, label, content.into(), space().into())];
    if let Some((open, hsv)) = &app.open_color
        && open == name
    {
        for (channel, label) in Hsv::NAMES.iter().enumerate() {
            let control = Control::HsvChannel(channel);
            let value = words(format!("{:.0}", hsv.0[channel]), BODY, TEXT).into();
            lines = lines.push(setting(app, &control, format!("  {label}"), bare_dial(app, control.clone()), value));
        }
    }
    lines.into()
}

fn general(app: &App) -> Piece<'_> {
    let settings = app.settings();
    let name = match &app.monitor {
        Some(name) => name.clone(),
        None if app.outputs().len() > 1 => "All monitors".into(),
        None => "General".into(),
    };
    let mut list = section().push(title(&name, px(PANEL_WIDTH - 2.0 * EDGES))).push(space().height(px(8.0)));
    let chosen = |control: &Control| app.dial(control).map_or(0, |dial| dial.value as usize);
    if app.monitor.is_some() {
        let chosen = chosen(&Control::Enabled);
        list = list.push(wide(app, Control::Enabled, "Wallpaper", &["off", "on"], chosen));
    }
    list = list.push(wide(app, Control::Show, "Show", &["one scene", "several", "all"], chosen(&Control::Show)));
    if app.rotates() {
        if app.rotation().is_some() {
            let hint = "The square below a picture adds its scene.";
            list = list.push(container(words(hint, SMALL, FAINT)).padding(pad(2.0, 4.0)));
        }
        let every = Control::Every;
        list = list.push(setting(
            app,
            &every,
            "Next one after".into(),
            bare_dial(app, Control::Every),
            words(period(settings.every), BODY, GRAY).into(),
        ));
        list = list.push(wide(app, Control::Order, "Order", &["as listed", "random"], chosen(&Control::Order)));
    }
    let when = ["any window", "fullscreen", "never"];
    list = list.push(wide(app, Control::PauseWhen, "Pause under", &when, chosen(&Control::PauseWhen)));
    if app.monitor.is_none() {
        let themes = ["as the desktop", "dark", "light"];
        list = list.push(wide(app, Control::Theme, "Theme", &themes, chosen(&Control::Theme)));
    }
    if app.is_monitor_changed() {
        let follow = action(app, Control::Follow, "Use the settings of all monitors", GRAY);
        list = list.push(container(follow).padding(Padding { top: px(8.0), left: px(3.0), ..Padding::ZERO }));
    }
    list.into()
}

fn wide<'a>(app: &App, control: Control, label: &'a str, labels: &[&str], chosen: usize) -> Piece<'a> {
    let labels: Vec<String> = labels.iter().map(|label| (*label).to_owned()).collect();
    let line = row![words(label, BODY, GRAY).width(px(LABEL_WIDTH)), options(&control, &labels, chosen)];
    focusable(app, &control, line.spacing(px(8.0)).align_y(Vertical::Center)).padding(pad(4.0, 3.0)).width(Fill).into()
}

fn period(every: u64) -> String {
    match every {
        0 => "never".into(),
        s if s % 3600 == 0 => format!("{} h", s / 3600),
        s if s % 60 == 0 => format!("{} min", s / 60),
        s => format!("{s} s"),
    }
}
