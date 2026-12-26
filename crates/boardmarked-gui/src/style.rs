use iced::border::Radius;
use iced::widget::{button, container, scrollable, slider, text, text_input};
use iced::{Background, Border, Color, Font, Shadow, Theme, Vector, color, font};

use crate::crisp::px;

#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Tone {
    dark: Color,
    light: Color,
}

impl Tone {
    pub fn on(self, theme: &Theme) -> Color {
        if *theme == Theme::Light { self.light } else { self.dark }
    }
}

pub const PAPER: Tone = Tone { dark: color!(0x060707), light: color!(0xf4f3ee) };
pub const FIELD: Tone = Tone { dark: color!(0x0c0e0e), light: color!(0xfbfaf7) };
pub const MOUNT: Tone = Tone { dark: PAPER.dark, light: FIELD.light };
pub const LINE: Tone = Tone { dark: color!(0x1f2423), light: color!(0xd9d7ce) };
pub const EDGE: Tone = Tone { dark: color!(0x3b4341), light: color!(0xaaa89d) };
pub const FAINT: Tone = Tone { dark: color!(0x737c79), light: color!(0x6a6961) };
pub const GRAY: Tone = Tone { dark: color!(0x98a19d), light: color!(0x4d4d47) };
pub const TEXT: Tone = Tone { dark: color!(0xdfe4e1), light: color!(0x171816) };
pub const ACCENT: Tone = Tone { dark: color!(0xe3b061), light: color!(0xb14a00) };
pub const ERROR: Tone = Tone { dark: color!(0xf0806c), light: color!(0xa81230) };

pub fn iced_theme(theme: boardmarked::Theme) -> Theme {
    match theme {
        boardmarked::Theme::Dark => Theme::Dark,
        boardmarked::Theme::Light => Theme::Light,
    }
}

pub const REGULAR: Font = Font::with_name("B612");
pub const BOLD: Font = Font { weight: font::Weight::Bold, ..REGULAR };

pub const SMALL: f32 = 11.0;
pub const BODY: f32 = 12.0;
pub const TITLE: f32 = 15.0;
pub const HANDLE: f32 = 3.0;

fn line(color: Color) -> Border {
    Border { color, width: px(1.0), radius: Radius::new(0) }
}

pub fn focus(focused: bool) -> impl Fn(&Theme) -> container::Style {
    move |theme| container::Style {
        border: line(if focused { TEXT.on(theme) } else { Color::TRANSPARENT }),
        ..Default::default()
    }
}

pub fn fill(tone: Tone) -> impl Fn(&Theme) -> container::Style {
    move |theme| container::Style { background: Some(tone.on(theme).into()), ..Default::default() }
}

pub fn swatch(color: Color) -> impl Fn(&Theme) -> container::Style {
    move |theme| container::Style { background: Some(color.into()), border: line(EDGE.on(theme)), ..Default::default() }
}

pub fn ink(tone: Tone) -> impl Fn(&Theme) -> text::Style {
    move |theme| text::Style { color: Some(tone.on(theme)) }
}

fn bare(text_color: Color) -> button::Style {
    button::Style { background: None, text_color, border: Border::default(), shadow: Shadow::default(), snap: true }
}

pub fn plain(rest: Tone) -> impl Fn(&Theme, button::Status) -> button::Style {
    move |theme, status| match status {
        button::Status::Active | button::Status::Disabled => bare(rest.on(theme)),
        button::Status::Hovered | button::Status::Pressed => bare(TEXT.on(theme)),
    }
}

pub fn action(tone: Tone) -> impl Fn(&Theme, button::Status) -> button::Style {
    move |theme, status| {
        let (background, border) = match status {
            button::Status::Active | button::Status::Disabled => (None, EDGE),
            button::Status::Hovered => (Some(FIELD), FAINT),
            button::Status::Pressed => (Some(LINE), FAINT),
        };
        let background = background.map(|tone| tone.on(theme).into());
        button::Style { background, border: line(border.on(theme)), ..bare(tone.on(theme)) }
    }
}

pub fn card(on_screen: bool) -> impl Fn(&Theme, button::Status) -> button::Style {
    move |theme, status| {
        let hovered = matches!(status, button::Status::Hovered | button::Status::Pressed);
        let frame = if on_screen {
            ACCENT
        } else if hovered {
            FAINT
        } else {
            LINE
        };
        let text = if on_screen || hovered { TEXT } else { GRAY };
        button::Style { background: Some(frame.on(theme).into()), ..bare(text.on(theme)) }
    }
}

pub fn dial(theme: &Theme, status: slider::Status) -> slider::Style {
    let handle = if status == slider::Status::Active { GRAY } else { TEXT };
    slider::Style {
        rail: slider::Rail {
            backgrounds: (ACCENT.on(theme).into(), EDGE.on(theme).into()),
            width: px(1.0),
            border: Border::default(),
        },
        handle: slider::Handle {
            shape: slider::HandleShape::Rectangle { width: px(HANDLE) as u16, border_radius: Radius::new(0) },
            background: Background::Color(handle.on(theme)),
            border_width: 0.0,
            border_color: Color::TRANSPARENT,
        },
    }
}

pub fn field(theme: &Theme, status: text_input::Status) -> text_input::Style {
    let border = match status {
        text_input::Status::Focused { .. } => TEXT,
        text_input::Status::Hovered => EDGE,
        _ => LINE,
    };
    text_input::Style {
        background: FIELD.on(theme).into(),
        border: line(border.on(theme)),
        icon: FAINT.on(theme),
        placeholder: FAINT.on(theme),
        value: TEXT.on(theme),
        selection: Color { a: 0.35, ..ACCENT.on(theme) },
    }
}

pub fn scroll(theme: &Theme, status: scrollable::Status) -> scrollable::Style {
    let tone = match status {
        scrollable::Status::Active { .. } => LINE,
        scrollable::Status::Hovered { is_vertical_scrollbar_hovered: true, .. } => FAINT,
        scrollable::Status::Hovered { .. } => EDGE,
        scrollable::Status::Dragged { .. } => GRAY,
    };
    let rail = scrollable::Rail {
        background: None,
        border: Border::default(),
        scroller: scrollable::Scroller { background: tone.on(theme).into(), border: Border::default() },
    };
    scrollable::Style {
        container: container::Style::default(),
        vertical_rail: rail,
        horizontal_rail: rail,
        gap: None,
        auto_scroll: scrollable::AutoScroll {
            background: FIELD.on(theme).into(),
            border: line(EDGE.on(theme)),
            shadow: Shadow { color: Color::TRANSPARENT, offset: Vector::ZERO, blur_radius: 0.0 },
            icon: GRAY.on(theme),
        },
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn small_text_is_readable_in_both_themes() {
        const LEAST_CONTRAST_FOR_SMALL_TEXT: f32 = 4.5;
        for theme in [Theme::Dark, Theme::Light] {
            for (name, text) in [("faint", FAINT), ("gray", GRAY), ("text", TEXT), ("accent", ACCENT), ("error", ERROR)]
            {
                for paper in [PAPER, FIELD] {
                    let contrast = text.on(&theme).relative_contrast(paper.on(&theme));
                    println!("{theme} {name} {contrast:.1}");
                    assert!(contrast >= LEAST_CONTRAST_FOR_SMALL_TEXT, "{name} in {theme}: {contrast:.2}");
                }
            }
        }
    }
}
