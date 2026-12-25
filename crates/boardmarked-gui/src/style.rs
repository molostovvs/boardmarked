//! Near black, thin lines and one color: a chosen thing is bright, what can be chosen is gray.

use iced::border::Radius;
use iced::widget::{button, container, scrollable, slider, text_input};
use iced::{Background, Border, Color, Font, Shadow, Theme, Vector, color, font};

use crate::crisp::px;

pub const PAPER: Color = color!(0x060707);
pub const FIELD: Color = color!(0x0c0e0e);
pub const LINE: Color = color!(0x1f2423);
pub const EDGE: Color = color!(0x3b4341);
pub const FAINT: Color = color!(0x6d7673);
pub const GRAY: Color = color!(0x98a19d);
pub const TEXT: Color = color!(0xdfe4e1);
pub const ACCENT: Color = color!(0xe3b061);
pub const ERROR: Color = color!(0xf0806c);

pub const REGULAR: Font = Font::with_name("B612");
pub const BOLD: Font = Font { weight: font::Weight::Bold, ..REGULAR };

pub const SMALL: f32 = 11.0;
pub const BODY: f32 = 12.0;
pub const TITLE: f32 = 15.0;

fn line(color: Color) -> Border {
    Border { color, width: px(1.0), radius: Radius::new(0) }
}

/// The frame that shows where the keyboard is: white, because the color means a choice. It always takes its place, so nothing moves.
pub fn focus(focused: bool) -> impl Fn(&Theme) -> container::Style {
    move |_| container::Style { border: line(if focused { TEXT } else { Color::TRANSPARENT }), ..Default::default() }
}

pub fn fill(color: Color) -> impl Fn(&Theme) -> container::Style {
    move |_| container::Style { background: Some(color.into()), ..Default::default() }
}

fn bare(text_color: Color) -> button::Style {
    button::Style { background: None, text_color, border: Border::default(), shadow: Shadow::default(), snap: true }
}

pub fn plain(rest: Color) -> impl Fn(&Theme, button::Status) -> button::Style {
    move |_, status| match status {
        button::Status::Active | button::Status::Disabled => bare(rest),
        button::Status::Hovered | button::Status::Pressed => bare(TEXT),
    }
}

pub fn action(color: Color) -> impl Fn(&Theme, button::Status) -> button::Style {
    move |_, status| {
        let (background, border) = match status {
            button::Status::Active | button::Status::Disabled => (None, EDGE),
            button::Status::Hovered => (Some(FIELD.into()), FAINT),
            button::Status::Pressed => (Some(LINE.into()), FAINT),
        };
        button::Style { background, border: line(border), ..bare(color) }
    }
}

/// The background shows only around the picture, as its frame.
pub fn card(on_screen: bool) -> impl Fn(&Theme, button::Status) -> button::Style {
    move |_, status| {
        let hovered = matches!(status, button::Status::Hovered | button::Status::Pressed);
        let frame = if on_screen {
            ACCENT
        } else if hovered {
            FAINT
        } else {
            LINE
        };
        let text = if on_screen || hovered { TEXT } else { GRAY };
        button::Style { background: Some(frame.into()), ..bare(text) }
    }
}

pub fn dial(_: &Theme, status: slider::Status) -> slider::Style {
    let handle = if status == slider::Status::Active { GRAY } else { TEXT };
    slider::Style {
        rail: slider::Rail { backgrounds: (ACCENT.into(), EDGE.into()), width: px(1.0), border: Border::default() },
        handle: slider::Handle {
            shape: slider::HandleShape::Rectangle { width: px(3.0) as u16, border_radius: Radius::new(0) },
            background: Background::Color(handle),
            border_width: 0.0,
            border_color: Color::TRANSPARENT,
        },
    }
}

pub fn field(_: &Theme, status: text_input::Status) -> text_input::Style {
    let border = match status {
        text_input::Status::Focused { .. } => TEXT,
        text_input::Status::Hovered => EDGE,
        _ => LINE,
    };
    text_input::Style {
        background: FIELD.into(),
        border: line(border),
        icon: FAINT,
        placeholder: FAINT,
        value: TEXT,
        selection: Color { a: 0.35, ..ACCENT },
    }
}

pub fn scroll(_: &Theme, status: scrollable::Status) -> scrollable::Style {
    let color = match status {
        scrollable::Status::Active { .. } => LINE,
        scrollable::Status::Hovered { is_vertical_scrollbar_hovered: true, .. } => FAINT,
        scrollable::Status::Hovered { .. } => EDGE,
        scrollable::Status::Dragged { .. } => GRAY,
    };
    let rail = scrollable::Rail {
        background: None,
        border: Border::default(),
        scroller: scrollable::Scroller { background: color.into(), border: Border::default() },
    };
    scrollable::Style {
        container: container::Style::default(),
        vertical_rail: rail,
        horizontal_rail: rail,
        gap: None,
        auto_scroll: scrollable::AutoScroll {
            background: FIELD.into(),
            border: line(EDGE),
            shadow: Shadow { color: Color::TRANSPARENT, offset: Vector::ZERO, blur_radius: 0.0 },
            icon: GRAY,
        },
    }
}
