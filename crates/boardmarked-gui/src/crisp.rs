//! Thin lines need whole pixels, and the software renderer blurs a line that lies between two of them.
//!
//! So the window measures in pixels of the screen, not in logical ones, and every widget starts and ends at a pixel.

use std::cell::Cell;

use iced::advanced::layout::{Limits, Node};
use iced::advanced::widget::{Operation, Tree, tree};
use iced::advanced::{Clipboard, Layout, Shell, Widget, overlay, renderer};
use iced::{Element, Event, Length, Point, Rectangle, Renderer, Size, Theme, Vector, mouse};

thread_local! {
    static SCALE: Cell<f32> = const { Cell::new(1.0) };
}

/// Pixels of the screen for one unit, in this view.
pub fn set_scale(scale: f32) {
    SCALE.set(scale);
}

/// A length in whole pixels.
pub fn px(units: f32) -> f32 {
    let pixels = (units * SCALE.get()).round();
    if units > 0.0 { pixels.max(1.0) } else { pixels }
}

/// The size of a font, which has no reason to be whole.
pub fn pt(units: f32) -> f32 {
    units * SCALE.get()
}

/// Moves every widget inside to whole pixels.
pub struct Crisp<'a, Message>(pub Element<'a, Message>);

fn snap(node: &Node) -> Node {
    let bounds = node.bounds();
    let size = Size::new(bounds.width.round(), bounds.height.round());
    let children = node.children().iter().map(snap).collect();
    Node::with_children(size, children).move_to(Point::new(bounds.x.round(), bounds.y.round()))
}

impl<'a, Message: 'a> From<Crisp<'a, Message>> for Element<'a, Message> {
    fn from(crisp: Crisp<'a, Message>) -> Self {
        Element::new(crisp)
    }
}

impl<Message> Widget<Message, Theme, Renderer> for Crisp<'_, Message> {
    fn layout(&mut self, tree: &mut Tree, renderer: &Renderer, limits: &Limits) -> Node {
        snap(&self.0.as_widget_mut().layout(tree, renderer, limits))
    }

    fn tag(&self) -> tree::Tag {
        self.0.as_widget().tag()
    }

    fn state(&self) -> tree::State {
        self.0.as_widget().state()
    }

    fn children(&self) -> Vec<Tree> {
        self.0.as_widget().children()
    }

    fn diff(&self, tree: &mut Tree) {
        self.0.as_widget().diff(tree);
    }

    fn size(&self) -> Size<Length> {
        self.0.as_widget().size()
    }

    fn operate(&mut self, tree: &mut Tree, layout: Layout, renderer: &Renderer, operation: &mut dyn Operation) {
        self.0.as_widget_mut().operate(tree, layout, renderer, operation);
    }

    fn update(
        &mut self,
        tree: &mut Tree,
        event: &Event,
        layout: Layout,
        cursor: mouse::Cursor,
        renderer: &Renderer,
        clipboard: &mut dyn Clipboard,
        shell: &mut Shell<Message>,
        viewport: &Rectangle,
    ) {
        self.0.as_widget_mut().update(tree, event, layout, cursor, renderer, clipboard, shell, viewport);
    }

    fn mouse_interaction(
        &self,
        tree: &Tree,
        layout: Layout,
        cursor: mouse::Cursor,
        viewport: &Rectangle,
        renderer: &Renderer,
    ) -> mouse::Interaction {
        self.0.as_widget().mouse_interaction(tree, layout, cursor, viewport, renderer)
    }

    fn draw(
        &self,
        tree: &Tree,
        renderer: &mut Renderer,
        theme: &Theme,
        style: &renderer::Style,
        layout: Layout,
        cursor: mouse::Cursor,
        viewport: &Rectangle,
    ) {
        self.0.as_widget().draw(tree, renderer, theme, style, layout, cursor, viewport);
    }

    fn overlay<'b>(
        &'b mut self,
        tree: &'b mut Tree,
        layout: Layout<'b>,
        renderer: &Renderer,
        viewport: &Rectangle,
        translation: Vector,
    ) -> Option<overlay::Element<'b, Message, Theme, Renderer>> {
        self.0.as_widget_mut().overlay(tree, layout, renderer, viewport, translation)
    }
}
