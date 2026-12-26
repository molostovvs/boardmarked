use iced::advanced::widget::operation::{self, Focusable, Operation, Outcome, Scrollable};
use iced::advanced::widget::{Id, operate};
use iced::widget::scrollable::AbsoluteOffset;
use iced::{Rectangle, Task, Vector};

const ROOM_AT_THE_EDGE: f32 = 8.0;

pub fn reveal<T: Send + 'static>(target: Id) -> Task<T> {
    operate(Reveal::new(target))
}

pub struct Reveal {
    target: Id,
    area: Option<Area>,
    scroll: Option<(Id, f32)>,
}

struct Area {
    id: Id,
    bounds: Rectangle,
    scrolled: f32,
}

impl Reveal {
    pub fn new(target: Id) -> Self {
        Self { target, area: None, scroll: None }
    }

    fn visit(&mut self, id: Option<&Id>, item: Rectangle) {
        if id == Some(&self.target)
            && let Some(area) = &self.area
        {
            self.scroll = Some((area.id.clone(), area.missing(item)));
        }
    }
}

impl Area {
    fn missing(&self, item: Rectangle) -> f32 {
        let top = item.y - self.scrolled;
        let above = self.bounds.y - top;
        let below = top + item.height - (self.bounds.y + self.bounds.height);
        if above > 0.0 {
            -above - ROOM_AT_THE_EDGE
        } else if below > 0.0 {
            below + ROOM_AT_THE_EDGE
        } else {
            0.0
        }
    }
}

impl<T: 'static> Operation<T> for Reveal {
    fn traverse(&mut self, operate: &mut dyn FnMut(&mut dyn Operation<T>)) {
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
        self.area = id.map(|id| Area { id: id.clone(), bounds, scrolled: scrolled.y });
    }

    fn container(&mut self, id: Option<&Id>, bounds: Rectangle) {
        self.visit(id, bounds);
    }

    fn focusable(&mut self, id: Option<&Id>, bounds: Rectangle, _state: &mut dyn Focusable) {
        self.visit(id, bounds);
    }

    fn finish(&self) -> Outcome<T> {
        match &self.scroll {
            Some((area, by)) if *by != 0.0 => {
                let by = AbsoluteOffset { x: 0.0, y: *by };
                Outcome::Chain(Box::new(operation::scrollable::scroll_by(area.clone(), by)))
            }
            _ => Outcome::None,
        }
    }
}
