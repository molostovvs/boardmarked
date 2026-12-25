//! What the window shows.

use boardmarked::Scene;
use boardmarked::scenes::ParamValue;
use iced::advanced::text::{Paragraph as _, Text};
use iced::alignment::{Horizontal, Vertical};
use iced::widget::{
    Id, button, column, container, image, mouse_area, row, scrollable, slider, space, text, text_input,
};
use iced::{Color, Element, Fill, Length, Padding, Pixels, Shrink, Size, mouse};

use crate::app::{App, Control, Message, Notice, Page, decimal, is};
use crate::color::{Hsv, rgb};
use crate::crisp::{self, Crisp, pt, px};
use crate::pictures::Picture;
use crate::style::{self, ACCENT, BODY, EDGE, ERROR, FAINT, GRAY, LINE, PAPER, SMALL, TEXT, TITLE};

/// Below this width the scenes and the settings take turns.
pub const NARROW: f32 = 820.0;
/// From this width on, the settings of the scene and the general ones stand side by side.
const WIDE: f32 = 1500.0;
const PANEL: f32 = 380.0;
/// The width of a card, from and to.
const CARD: f32 = 200.0;
const WIDE_CARD: f32 = 300.0;
/// The height of a card without its picture, with the gap to the next one.
const CAPTION: f32 = 42.0;
/// The height of what is above and below the cards.
const AROUND_GRID: f32 = 140.0;
const GAP: f32 = 10.0;
const EDGES: f32 = 16.0;
/// The focus frame around a card.
const FRAME: f32 = 4.0;
const LABEL: f32 = 128.0;

type Piece<'a> = Element<'a, Message>;

pub fn view(app: &App) -> Piece<'_> {
    crisp::set_scale(app.scale);
    Crisp(page(app)).into()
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
    } else if app.width() < WIDE {
        let settings = column![scene_settings(app), line(), general(app)].into();
        row![scenes(app), upright(), panel("settings", settings, px(PANEL).into())].into()
    } else {
        let scene = panel("settings", scene_settings(app), px(PANEL).into());
        row![scenes(app), upright(), scene, upright(), panel("general", general(app), px(PANEL).into())].into()
    };
    page = page.push(container(body).height(Fill)).push(line()).push(shortcuts(app));
    container(page).style(style::fill(PAPER)).width(Fill).height(Fill).into()
}

// ---- pieces

fn pad(vertical: f32, horizontal: f32) -> Padding {
    Padding::from([px(vertical), px(horizontal)])
}

fn line<'a>() -> Piece<'a> {
    container(space().width(Fill).height(px(1.0))).style(style::fill(LINE)).into()
}

fn upright<'a>() -> Piece<'a> {
    container(space().width(px(1.0)).height(Fill)).style(style::fill(LINE)).into()
}

fn words<'a>(content: impl text::IntoFragment<'a>, size: f32, color: Color) -> iced::widget::Text<'a> {
    text(content).size(pt(size)).color(color)
}

/// One line that ends with "…" when it is longer than `width` pixels.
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
    // Measuring costs more than everything else in a view, and most texts are clearly short enough.
    if content.chars().count() as f32 * pt(size) * 0.75 <= width || measure(content) <= width {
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

fn action<'a>(app: &App, control: Control, label: &'a str, color: Color) -> Piece<'a> {
    let label = text(label).size(pt(BODY));
    let pressed = Message::Press(control.clone());
    focusable(app, &control, button(label).padding(pad(4.0, 9.0)).style(style::action(color)).on_press(pressed)).into()
}

/// One of several options: the chosen one is bright and underlined.
fn option<'a>(label: String, chosen: bool, message: Message) -> Piece<'a> {
    let under = container(space().width(Fill).height(px(1.0))).style(style::fill(if chosen { ACCENT } else { PAPER }));
    // As much above as below, so that it stays in line with the label beside it.
    let label = column![space().height(px(1.0)), text(label).size(pt(BODY)).wrapping(text::Wrapping::None), under]
        .spacing(px(2.0))
        .width(Shrink);
    button(label).padding(0).style(style::plain(if chosen { TEXT } else { FAINT })).on_press(message).into()
}

// ---- top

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

/// What the wallpaper does now.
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

/// What needs attention.
fn strips(app: &App) -> Vec<Piece<'_>> {
    let mut strips = Vec::new();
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

fn strip<'a>(message: String, color: Color, act: Option<Piece<'a>>) -> Piece<'a> {
    let message = words(message, BODY, color).width(Fill).wrapping(text::Wrapping::WordOrGlyph);
    container(row![message].push(act).spacing(px(12.0)).align_y(Vertical::Center)).padding(pad(7.0, EDGES)).into()
}

fn shortcuts(app: &App) -> Piece<'_> {
    let mut keys = vec![("Ctrl+V", "import"), ("/", "filter")];
    if app.daemon.is_some() {
        keys.push(("Space", if app.paused() { "resume" } else { "pause" }));
    }
    if app.can_step() {
        keys.push(("N P", "next, previous"));
    }
    keys.push(("Tab, arrows, Enter", "move, change, show"));
    keys.push(("Del", "reset"));
    keys.push(("Ctrl+Q", "quit"));
    let mut list = row![].spacing(px(18.0));
    let mut left = app.width() - 2.0 * EDGES;
    for (key, meaning) in keys {
        // About the width of the text; the list ends before the window does.
        left -= (key.len() + meaning.len()) as f32 * SMALL * 0.62 + 24.0;
        if left < 0.0 {
            break;
        }
        list = list.push(row![words(key, SMALL, GRAY), words(meaning, SMALL, FAINT)].spacing(px(6.0)));
    }
    container(list).padding(pad(0.0, EDGES)).center_y(px(28.0)).into()
}

// ---- scenes

/// Columns of the grid: as many as fit, but fewer while all scenes are in the window with larger pictures.
pub fn columns(app: &App) -> usize {
    let width = grid_width(app.width()) + GAP;
    let most = (width / (CARD + GAP)).floor().max(1.0) as usize;
    let least = (width / (WIDE_CARD + GAP)).ceil() as usize;
    let fits = |columns: &usize| {
        let picture = (width / *columns as f32 - GAP) * 9.0 / 16.0;
        app.scenes.len().div_ceil(*columns) as f32 * (picture + CAPTION) <= app.size.height / app.scale - AROUND_GRID
    };
    (least..most).find(fits).unwrap_or(most)
}

fn grid_width(window: f32) -> f32 {
    let panels = if window < NARROW {
        0.0
    } else if window < WIDE {
        PANEL + 1.0
    } else {
        2.0 * PANEL + 2.0
    };
    window - panels - 2.0 * (EDGES - FRAME)
}

fn card_width(app: &App) -> f32 {
    ((px(grid_width(app.width())) + px(GAP)) / columns(app) as f32 - px(GAP)).floor()
}

/// Pixels of a picture in the grid.
pub fn picture_size(app: &App) -> (u32, u32) {
    crisp::set_scale(app.scale);
    let width = (card_width(app) - 2.0 * (px(FRAME) + px(1.0))).max(16.0);
    (width as u32, (width * 9.0 / 16.0).round() as u32)
}

fn scenes(app: &App) -> Piece<'_> {
    let count = app.scenes.len();
    let filter = text_input("Filter", &app.filter)
        .id(id(&Control::Filter))
        .on_input(|text| Message::Typed(Control::Filter, text))
        .on_paste(|text| {
            // A shader is not a filter. The field has already joined its lines, so it has to be read again.
            let shader =
                text.len() > 80 || ["shadertoy.com/", "mainImage", "file://"].iter().any(|part| text.contains(part));
            if shader { Message::Paste } else { Message::Typed(Control::Filter, text) }
        })
        .on_submit(Message::Press(Control::Grid))
        .size(pt(BODY))
        .padding(pad(5.0, 8.0))
        .width(px(180.0))
        .style(style::field);
    let found = app.found().count();
    let label = match (app.filter.trim().is_empty(), count) {
        (true, 1) => "1 scene".into(),
        (true, _) => format!("{count} scenes"),
        (false, _) => format!("{found} of {count}"),
    };
    let head = row![
        filter,
        words(label, BODY, FAINT),
        space().width(Fill),
        action(app, Control::Import, "Import a shader", GRAY)
    ]
    .spacing(px(12.0))
    .align_y(Vertical::Center);

    let columns = columns(app);
    let members = app.members();
    let mut grid = column![].spacing(px(GAP));
    let list: Vec<&Scene> = app.found().collect();
    for scenes in list.chunks(columns) {
        let cards = scenes.iter().map(|scene| card(app, scene, members));
        grid = grid.push(row(cards).spacing(px(GAP)));
    }
    if list.is_empty() && count > 0 {
        let hint = "No scene has this name, author or tag.";
        grid = grid.push(container(words(hint, BODY, FAINT)).padding(px(FRAME)));
    }
    for broken in &app.broken {
        let message = format!("{}: {}", broken.id, broken.error);
        grid =
            grid.push(container(words(message, SMALL, ERROR).wrapping(text::Wrapping::WordOrGlyph)).padding(px(FRAME)));
    }
    let mut content = column![container(head).padding(pad(0.0, FRAME))].spacing(px(12.0));
    if let Some(notice) = notice(app) {
        content = content.push(container(notice).padding(pad(0.0, FRAME)));
    }
    let area = container(content.push(grid)).padding(pad(12.0, EDGES - FRAME));
    scrollable(area).id("scenes").width(Fill).height(Fill).style(style::scroll).direction(bar()).into()
}

fn bar() -> scrollable::Direction {
    scrollable::Direction::Vertical(scrollable::Scrollbar::new().width(px(4.0)).scroller_width(px(4.0)).margin(px(3.0)))
}

fn card<'a>(app: &'a App, scene: &'a Scene, members: Option<&[String]>) -> Piece<'a> {
    let (inner, height) = picture_size(app);
    let (inner, height) = (inner as f32, height as f32);
    let shown_on = app.shown_on(scene);
    // Without a daemon nothing is on screen, but the choice is still one.
    let chosen =
        !shown_on.is_empty() || (app.daemon.is_none() && app.scene().is_some_and(|other| other.id == scene.id));
    let picture: Piece = match (app.scaled.get(&scene.id), app.pictures.get(&scene.id)) {
        (Some(handle), _) => image(handle.clone()).width(inner).height(height).into(),
        (_, Some(Picture::Failed(error))) => {
            let error = shorten(error.lines().next().unwrap_or_default(), SMALL, inner * 2.0);
            container(words(error, SMALL, ERROR))
                .padding(px(8.0))
                .width(inner)
                .height(height)
                .style(style::fill(PAPER))
                .into()
        }
        _ => container(space()).width(inner).height(height).style(style::fill(PAPER)).into(),
    };
    let figure = match (app.costs.get(&scene.id), shown_on.as_slice()) {
        (_, monitors) if app.outputs().len() > 1 && !monitors.is_empty() => monitors.join(", "),
        (Some(ms), _) => format!("{ms:.2} ms"),
        (None, _) => String::new(),
    };
    let mut caption = row![].spacing(px(7.0)).align_y(Vertical::Center);
    let mut room = inner - px(figure.len() as f32 * SMALL * 0.66 + 10.0);
    if let Some(members) = members {
        let member = members.iter().any(|name| is(scene, name));
        let mark =
            container(space().width(px(7.0)).height(px(7.0))).style(style::fill(if member { ACCENT } else { PAPER }));
        let mark = container(container(mark).padding(px(1.0)).style(style::fill(PAPER)))
            .padding(px(1.0))
            .style(style::fill(if member { ACCENT } else { EDGE }));
        caption = caption.push(
            mouse_area(mark).on_press(Message::Member(scene.id.clone())).interaction(mouse::Interaction::Pointer),
        );
        room -= px(18.0);
    }
    caption = caption.push(short(&scene.name, BODY, room).width(Fill)).push(words(figure, SMALL, FAINT));
    let caption = container(caption).padding(Padding { top: px(6.0), right: px(1.0), bottom: px(2.0), left: px(1.0) });
    let content = column![container(picture).padding(px(1.0)), caption.style(style::fill(PAPER))];
    let in_grid = app.shows_focus(&Control::Grid) || app.shows_focus(&Control::Filter);
    let focused = in_grid && app.cursor.as_ref() == Some(&scene.id);
    let card = button(content).padding(0).style(style::card(chosen)).on_press(Message::Pick(scene.id.clone()));
    container(card).id(card_id(&scene.id)).padding(px(FRAME)).width(card_width(app)).style(style::focus(focused)).into()
}

// ---- import

fn notice(app: &App) -> Option<Piece<'_>> {
    let mut lines = column![].spacing(px(6.0));
    let mut color = EDGE;
    match &app.notice {
        Notice::None => return None,
        Notice::Help { copied } => {
            let copy = if *copied { "Copied" } else { "Copy the bookmark" };
            lines = lines
                .push(words(
                    "Press Ctrl+V here to import a shader: its JSON, its GLSL code, a link, or a file that you copied.",
                    BODY,
                    TEXT,
                ))
                .push(words("From shadertoy.com it takes one click:", BODY, GRAY))
                .push(
                    row![
                        words("1", BODY, FAINT),
                        action(app, Control::Bookmark, copy, TEXT),
                        words("and save it as the address of a new bookmark in your browser.", BODY, GRAY).width(Fill)
                    ]
                    .spacing(px(8.0))
                    .align_y(Vertical::Center),
                )
                .push(
                    row![
                        words("2", BODY, FAINT),
                        words("Open a shader there and click the bookmark. It copies the shader.", BODY, GRAY)
                            .width(Fill)
                    ]
                    .spacing(px(8.0)),
                )
                .push(row![words("3", BODY, FAINT), words("Come back and press Ctrl+V.", BODY, GRAY)].spacing(px(8.0)));
        }
        Notice::Working(step) => lines = lines.push(words(*step, BODY, TEXT)),
        Notice::Failed(error) => {
            color = ERROR;
            lines = lines.push(words(error, BODY, ERROR).wrapping(text::Wrapping::WordOrGlyph));
        }
        Notice::Done(import) => {
            color = if import.errors.is_empty() { ACCENT } else { ERROR };
            let cost = import.gpu_ms.map(|ms| format!(", {ms:.2} ms of GPU time per frame")).unwrap_or_default();
            let name = &import.name;
            let license = import.license.as_deref().unwrap_or("unknown");
            let result = match import.errors.is_empty() {
                true if import.existing => format!("{name} was already here. License: {license}."),
                true => format!("{name} is imported. License: {license}{cost}."),
                false => format!("{name} is saved, but it does not work yet."),
            };
            lines = lines.push(words(result, BODY, TEXT));
            for error in &import.errors {
                lines = lines.push(words(error, SMALL, ERROR).wrapping(text::Wrapping::WordOrGlyph));
            }
            for note in &import.notes {
                lines = lines.push(words(note, SMALL, GRAY));
            }
        }
    }
    let mark = container(space().width(px(1.0)).height(Fill)).style(style::fill(color));
    Some(row![mark, container(lines).padding(Padding { left: px(12.0), ..pad(2.0, 0.0) })].height(Shrink).into())
}

// ---- settings

fn panel<'a>(id: &'static str, content: Piece<'a>, width: Length) -> Piece<'a> {
    // In a narrow window, a slider over the whole width would only be longer, not better.
    let content = container(content).max_width(px(620.0));
    scrollable(content).id(id).width(width).height(Fill).style(style::scroll).direction(bar()).into()
}

fn section<'a>() -> iced::widget::Column<'a, Message> {
    column![].spacing(px(2.0)).padding(pad(12.0, EDGES - 4.0)).width(Fill)
}

fn title<'a>(content: &str, width: f32) -> Piece<'a> {
    container(short(content, TITLE, width).font(style::BOLD).color(TEXT)).padding(pad(0.0, 4.0)).into()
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
    let mut head = column![title(&scene.name, px(PANEL - 2.0 * EDGES))].spacing(px(5.0));
    if let Some(description) = &scene.description {
        head = head.push(container(words(description, BODY, GRAY)).padding(pad(0.0, 4.0)));
    }
    let by = [scene.author.as_ref().map(|author| format!("by {author}")), scene.license.clone()];
    let by = by.into_iter().flatten().collect::<Vec<_>>().join(", ");
    if !by.is_empty() {
        head = head.push(container(words(by, SMALL, FAINT)).padding(pad(0.0, 4.0)));
    }
    let mut links = row![].spacing(px(6.0));
    if let Some(source) = &scene.source {
        let label = source.trim_start_matches("https://").trim_start_matches("www.");
        links = links.push(link(app, Control::Source, shorten(label, SMALL, px(260.0))));
    }
    if scene.user {
        links = links.push(link(app, Control::Files, "files".into()));
    }
    if scene.source.is_some() || scene.user {
        head = head.push(links);
    }
    let mut list = section().push(head).push(space().height(px(8.0)));
    let settings = app.config.scene_settings(None, scene);
    for param in &scene.params {
        let control = Control::Param(param.name.clone());
        let label = param.label.clone().unwrap_or_else(|| param.name.replace('_', " "));
        match &settings.params[&param.name] {
            ParamValue::Bool(on) => {
                list = list.push(choice(app, control, label, &["off", "on"].map(str::to_owned), usize::from(*on)));
            }
            ParamValue::Color(value) => list = list.push(color(app, control, &param.name, label, value)),
            ParamValue::Int(_) | ParamValue::Float(_) => list = list.push(dial(app, control, label, "")),
        }
    }
    list = list
        .push(dial(app, Control::Fps, "Frame rate".into(), "fps"))
        .push(dial(app, Control::Speed, "Speed".into(), "×"))
        .push(dial(app, Control::Scale, "Resolution".into(), "%"));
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

/// A line of the settings: label, control, value, and "reset" when the value is not the author's.
fn setting<'a>(app: &App, control: &Control, label: String, content: Piece<'a>, value: Piece<'a>) -> Piece<'a> {
    let reset: Piece = if app.is_changed(control) && !matches!(control, Control::Channel(_)) {
        button(text("reset").size(pt(SMALL)))
            .padding(0)
            .style(style::plain(FAINT))
            .on_press(Message::Reset(control.clone()))
            .into()
    } else {
        space().into()
    };
    let line = row![
        words(label, BODY, GRAY).wrapping(text::Wrapping::WordOrGlyph).width(px(LABEL)),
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

fn bare_dial<'a>(app: &App, control: Control) -> Piece<'a> {
    let Some(dial) = app.dial(&control) else { return space().into() };
    let changed = control.clone();
    slider(dial.min..=dial.max, dial.value, move |value| Message::Slide(changed.clone(), value))
        .step(dial.step)
        // The rail lies on a pixel when both are even or both are odd.
        .height(px(13.0) + (px(13.0) - px(1.0)) % 2.0)
        .style(style::dial)
        .into()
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
    let swatch = container(space().width(px(28.0)).height(px(13.0))).style(style::fill(Color::from_rgb8(r, g, b)));
    let typed = app.typing.as_ref().filter(|(typing, _)| typing == name).map(|(_, text)| text.as_str());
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
    if let Some((open, hsv)) = &app.color
        && open == name
    {
        for (channel, label) in Hsv::NAMES.iter().enumerate() {
            let control = Control::Channel(channel);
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
    let mut list = section().push(title(&name, px(PANEL - 2.0 * EDGES))).push(space().height(px(8.0)));
    let chosen = |control: &Control| app.dial(control).map_or(0, |dial| dial.value as usize);
    if app.monitor.is_some() {
        let chosen = chosen(&Control::Enabled);
        list = list.push(wide(app, Control::Enabled, "Wallpaper", &["off", "on"], chosen));
    }
    list = list.push(wide(app, Control::Show, "Show", &["one scene", "several", "all"], chosen(&Control::Show)));
    if app.rotates() {
        if app.members().is_some() {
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
    if app.is_monitor_changed() {
        let follow = action(app, Control::Follow, "Use the settings of all monitors", GRAY);
        list = list.push(container(follow).padding(Padding { top: px(8.0), left: px(3.0), ..Padding::ZERO }));
    }
    list.into()
}

/// A choice that needs the place of the value, too.
fn wide<'a>(app: &App, control: Control, label: &'a str, labels: &[&str], chosen: usize) -> Piece<'a> {
    let labels: Vec<String> = labels.iter().map(|label| (*label).to_owned()).collect();
    let line = row![words(label, BODY, GRAY).width(px(LABEL)), options(&control, &labels, chosen)];
    focusable(app, &control, line.spacing(px(8.0)).align_y(Vertical::Center)).padding(pad(4.0, 3.0)).width(Fill).into()
}

/// `every` in words that fit beside the slider.
fn period(every: u32) -> String {
    match every {
        0 => "never".into(),
        s if s % 3600 == 0 => format!("{} h", s / 3600),
        s if s % 60 == 0 => format!("{} min", s / 60),
        s => format!("{s} s"),
    }
}
