use std::hash::{DefaultHasher, Hash, Hasher};
use std::time::Instant;

use iced::advanced::layout::{Limits, Node};
use iced::advanced::widget::operation::{Operation, Scrollable};
use iced::advanced::widget::{Id, Tree, tree};
use iced::advanced::{Clipboard, Layout, Renderer as _, Shell, Widget, overlay, renderer};
use iced::mouse::ScrollDelta;
use iced::{Element, Event, Length, Point, Rectangle, Renderer, Size, Theme, Vector, keyboard, mouse, window};

use crate::crisp::px;

const STEP_OF_A_WHEEL: f32 = 60.0;
const SECONDS_TO_SLOW_DOWN: f32 = 0.05;
const LONGEST_FRAME_SECONDS: f32 = 0.05;
const FIRST_FRAME_SECONDS: f32 = 1.0 / 60.0;

pub struct Glide<'a, Message>(pub Element<'a, Message>);

impl<'a, Message: 'a> From<Glide<'a, Message>> for Element<'a, Message> {
    fn from(glide: Glide<'a, Message>) -> Self {
        Element::new(glide)
    }
}

#[derive(Default)]
struct Motion {
    left: f32,
    last_frame: Option<Instant>,
    modified: bool,
    scrolled: f32,
}

impl Motion {
    fn push(&mut self, pixels: f32) {
        if self.left * pixels < 0.0 {
            self.left = 0.0;
        }
        self.left += pixels;
    }

    fn stop(&mut self) {
        self.left = 0.0;
        self.last_frame = None;
    }

    fn step(&mut self, now: Instant) -> f32 {
        let seconds = self.last_frame.map_or(FIRST_FRAME_SECONDS, |last| (now - last).as_secs_f32());
        let part = 1.0 - (-seconds.min(LONGEST_FRAME_SECONDS) / SECONDS_TO_SLOW_DOWN).exp();
        let step = (self.left * part).abs().round().max(1.0).min(self.left.abs()).copysign(self.left);
        self.left -= step;
        self.last_frame = (self.left != 0.0).then_some(now);
        step
    }
}

#[derive(Default)]
struct Scrolled(f32);

impl Operation for Scrolled {
    fn traverse(&mut self, _operate: &mut dyn FnMut(&mut dyn Operation)) {}

    fn scrollable(
        &mut self,
        _id: Option<&Id>,
        _bounds: Rectangle,
        _content: Rectangle,
        scrolled: Vector,
        _state: &mut dyn Scrollable,
    ) {
        self.0 = scrolled.y;
    }
}

fn hash_places(layout: Layout, hasher: &mut DefaultHasher) {
    let Rectangle { x, y, width, height } = layout.bounds();
    [x, y, width, height].map(f32::to_bits).hash(hasher);
    layout.children().for_each(|child| hash_places(child, hasher));
}

fn first_and_largest_damage(layout: Layout, scrolled: f32) -> Rectangle {
    let mut hasher = DefaultHasher::new();
    scrolled.to_bits().hash(&mut hasher);
    hash_places(layout, &mut hasher);
    let place = hasher.finish();
    let differs_when_something_moved = |bits: u64| (bits % 1000) as f32 / 100.0;
    let bounds = layout.bounds();
    let right = bounds.x + bounds.width + differs_when_something_moved(place);
    let below_the_window = 2.0 * (bounds.y + bounds.height);
    let bottom = below_the_window + differs_when_something_moved(place >> 32);
    Rectangle::new(Point::new(-right, -bottom), Size::new(2.0 * right, 2.0 * bottom))
}

impl<Message> Widget<Message, Theme, Renderer> for Glide<'_, Message> {
    fn tag(&self) -> tree::Tag {
        tree::Tag::of::<Motion>()
    }

    fn state(&self) -> tree::State {
        tree::State::new(Motion::default())
    }

    fn children(&self) -> Vec<Tree> {
        vec![Tree::new(&self.0)]
    }

    fn diff(&self, tree: &mut Tree) {
        tree.diff_children(std::slice::from_ref(&self.0));
    }

    fn size(&self) -> Size<Length> {
        self.0.as_widget().size()
    }

    fn layout(&mut self, tree: &mut Tree, renderer: &Renderer, limits: &Limits) -> Node {
        self.0.as_widget_mut().layout(&mut tree.children[0], renderer, limits)
    }

    fn operate(&mut self, tree: &mut Tree, layout: Layout, renderer: &Renderer, operation: &mut dyn Operation) {
        self.0.as_widget_mut().operate(&mut tree.children[0], layout, renderer, operation);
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
        let motion = tree.state.downcast_mut::<Motion>();
        let inner = self.0.as_widget_mut();
        let state = &mut tree.children[0];
        if let Event::Keyboard(keyboard::Event::ModifiersChanged(modifiers)) = event {
            motion.modified = modifiers.control() || modifiers.shift();
        }
        if let Event::Mouse(mouse::Event::WheelScrolled { delta: ScrollDelta::Lines { y, .. } }) = event
            && !motion.modified
            && cursor.is_over(layout.bounds())
        {
            motion.push(y * px(STEP_OF_A_WHEEL));
            shell.capture_event();
            shell.request_redraw();
            return;
        }
        let hand_is_elsewhere = matches!(
            event,
            Event::Mouse(mouse::Event::ButtonPressed(_)) | Event::Keyboard(keyboard::Event::KeyPressed { .. })
        );
        if hand_is_elsewhere {
            motion.stop();
        }
        inner.update(state, event, layout, cursor, renderer, clipboard, shell, viewport);
        let Event::Window(window::Event::RedrawRequested(now)) = event else { return };
        if motion.left != 0.0 {
            let delta = ScrollDelta::Pixels { x: 0.0, y: motion.step(*now) };
            let wheel = Event::Mouse(mouse::Event::WheelScrolled { delta });
            let over_the_area = mouse::Cursor::Available(layout.bounds().center());
            inner.update(state, &wheel, layout, over_the_area, renderer, clipboard, shell, viewport);
            shell.request_redraw();
        }
        let mut scrolled = Scrolled::default();
        inner.operate(state, layout, renderer, &mut scrolled);
        if scrolled.0 == motion.scrolled {
            motion.stop();
        }
        motion.scrolled = scrolled.0;
    }

    fn mouse_interaction(
        &self,
        tree: &Tree,
        layout: Layout,
        cursor: mouse::Cursor,
        viewport: &Rectangle,
        renderer: &Renderer,
    ) -> mouse::Interaction {
        self.0.as_widget().mouse_interaction(&tree.children[0], layout, cursor, viewport, renderer)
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
        let scrolled = tree.state.downcast_ref::<Motion>().scrolled;
        renderer.with_layer(first_and_largest_damage(layout, scrolled), |_| {});
        self.0.as_widget().draw(&tree.children[0], renderer, theme, style, layout, cursor, viewport);
    }

    fn overlay<'b>(
        &'b mut self,
        tree: &'b mut Tree,
        layout: Layout<'b>,
        renderer: &Renderer,
        viewport: &Rectangle,
        translation: Vector,
    ) -> Option<overlay::Element<'b, Message, Theme, Renderer>> {
        self.0.as_widget_mut().overlay(&mut tree.children[0], layout, renderer, viewport, translation)
    }
}

#[cfg(test)]
mod tests {
    use std::time::Duration;

    use iced::advanced::clipboard;
    use iced::advanced::graphics::damage;
    use iced::widget::{column, container, row, scrollable, text};
    use iced::window::RedrawRequest;
    use iced_runtime::user_interface::{Cache, State, UserInterface};
    use iced_tiny_skia::Layer;

    use super::*;
    use crate::snapshots;

    const FRAME: Duration = Duration::from_millis(6);
    const WINDOW: Size = Size::new(1900.0, 842.0);

    struct Window {
        renderer: Renderer,
        cache: Option<Cache>,
        now: Instant,
        rows: usize,
        layers: Vec<Layer>,
    }

    struct Frame {
        scrolled: f32,
        wants_another: bool,
        damaged: Vec<Rectangle>,
    }

    impl Window {
        fn new(rows: usize) -> Self {
            let renderer = snapshots::renderer();
            let mut window =
                Self { renderer, cache: Some(Cache::new()), now: Instant::now(), rows, layers: Vec::new() };
            window.frame(&[]);
            window
        }

        fn frame(&mut self, events: &[Event]) -> Frame {
            let area = || {
                let lines = (0..self.rows)
                    .map(|n| container(text(n)).width(Length::Fill).style(container::bordered_box).into());
                Element::<()>::from(Glide(
                    scrollable(column(lines).spacing(20)).width(Length::Fill).height(Length::Fill).into(),
                ))
            };
            let areas = row![area(), area(), area()];
            let mut ui = UserInterface::build(areas, WINDOW, self.cache.take().unwrap(), &mut self.renderer);
            self.now += FRAME;
            let mut events = events.to_vec();
            events.push(Event::Window(window::Event::RedrawRequested(self.now)));
            let cursor = mouse::Cursor::Available(Point::new(5.0, 300.0));
            let (state, _) = ui.update(&events, cursor, &mut self.renderer, &mut clipboard::Null, &mut Vec::new());
            let wants_another = matches!(state, State::Updated { redraw_request: RedrawRequest::NextFrame, .. });
            let mut scrolled = FirstScrolled(None);
            ui.operate(&self.renderer, &mut scrolled);
            ui.draw(&mut self.renderer, &Theme::Light, &renderer::Style::default(), cursor);
            self.cache = Some(ui.into_cache());
            let layers = self.renderer.layers().to_vec();
            let damaged = damage::diff(&self.layers, &layers, |layer| vec![layer.bounds], Layer::damage);
            self.layers = layers;
            let damaged = damage::group(damaged, Rectangle::with_size(WINDOW));
            Frame { scrolled: scrolled.0.unwrap(), wants_another, damaged }
        }

        fn frames_until_rest(&mut self, event: Event) -> Vec<Frame> {
            let mut frames = vec![self.frame(&[event])];
            while frames.last().unwrap().wants_another {
                assert!(frames.len() < 1000, "the motion never ends");
                frames.push(self.frame(&[]));
            }
            frames
        }
    }

    struct FirstScrolled(Option<f32>);

    impl Operation for FirstScrolled {
        fn traverse(&mut self, operate: &mut dyn FnMut(&mut dyn Operation)) {
            operate(self);
        }

        fn scrollable(
            &mut self,
            _id: Option<&Id>,
            _bounds: Rectangle,
            _content: Rectangle,
            scrolled: Vector,
            _state: &mut dyn Scrollable,
        ) {
            self.0.get_or_insert(scrolled.y);
        }
    }

    fn wheel(notches: f32) -> Event {
        Event::Mouse(mouse::Event::WheelScrolled { delta: ScrollDelta::Lines { x: 0.0, y: notches } })
    }

    #[test]
    fn a_notch_of_the_wheel_moves_the_content_over_many_small_steps() {
        let frames = Window::new(100).frames_until_rest(wheel(-1.0));
        let places: Vec<f32> = frames.iter().map(|frame| frame.scrolled).collect();
        assert_eq!(*places.last().unwrap(), px(STEP_OF_A_WHEEL));
        assert!(places[0] > 0.0, "the first frame answers");
        assert!(places.len() > 10, "{places:?}");
        assert!(places.windows(2).all(|pair| pair[0] <= pair[1] && pair[1] - pair[0] < px(STEP_OF_A_WHEEL) / 3.0));
    }

    #[test]
    fn a_step_repaints_one_part_of_the_window_and_not_many_that_overlap() {
        let mut window = Window::new(100);
        assert!(window.frame(&[]).damaged.is_empty());
        let frames = window.frames_until_rest(wheel(-3.0));
        let moved = |pair: &&[Frame]| pair[0].scrolled != pair[1].scrolled;
        assert!(frames.windows(2).filter(moved).all(|pair| pair[1].damaged.len() == 1));
        assert!(window.frame(&[]).damaged.is_empty());
    }

    #[test]
    fn nothing_is_drawn_at_the_end_of_the_content() {
        assert!(Window::new(100).frames_until_rest(wheel(1.0)).len() <= 2);
        assert!(Window::new(3).frames_until_rest(wheel(-5.0)).len() <= 2);
    }

    #[test]
    fn a_turn_back_and_a_click_end_the_motion() {
        let mut window = Window::new(100);
        window.frame(&[wheel(-5.0)]);
        let place = window.frame(&[]).scrolled;
        assert!(window.frame(&[wheel(1.0)]).scrolled < place);
        window.frame(&[wheel(-5.0)]);
        let click = Event::Mouse(mouse::Event::ButtonPressed(mouse::Button::Left));
        let place = window.frame(&[click]).scrolled;
        assert_eq!(window.frame(&[]).scrolled, place);
    }

    #[test]
    fn a_touchpad_moves_the_content_at_once() {
        let mut window = Window::new(100);
        let delta = ScrollDelta::Pixels { x: 0.0, y: -7.0 };
        assert_eq!(window.frame(&[Event::Mouse(mouse::Event::WheelScrolled { delta })]).scrolled, 7.0);
    }
}
