//! The window of boardmarked: scenes, their settings and import. It runs only while it is open.

mod app;
mod color;
mod crisp;
mod daemon;
mod disk;
mod import;
mod pictures;
#[cfg(test)]
mod snapshots;
mod style;
mod view;

use std::cell::RefCell;
use std::collections::HashMap;
use std::path::PathBuf;
use std::process::{Command, Stdio};
use std::time::Instant;
use std::{fs, thread};

use app::{App, Control, Effect, Message};
use boardmarked::{Dirs, files, ipc};
use disk::Disk;
use iced::futures::channel::mpsc::{UnboundedSender, unbounded};
use iced::futures::executor::ThreadPool;
use iced::widget::selector::{self, find};
use iced::widget::{Id, operation};
use iced::{Size, Subscription, Task, Theme, clipboard, keyboard, theme, window};

const SIZE: Size = Size::new(1100.0, 720.0);

fn main() -> iced::Result {
    let dirs = Dirs::from_env();
    let (sender, receiver) = unbounded();
    let mut app = App::new(dirs.clone(), Disk::read(&dirs), SIZE);
    app.costs = read_costs();
    let desk = Desk { dirs, sender };
    desk.start();
    // iced calls it once, but asks for a function that could run again.
    let first = RefCell::new(Some(((app, desk), Task::stream(receiver))));
    iced::application(move || first.take().expect("one window"), update, view)
        .title("boardmarked")
        .subscription(|_| {
            let events = window::events().filter_map(|(_, event)| {
                use window::Event::{CloseRequested, Opened, Rescaled, Resized};
                matches!(event, Opened { .. } | Rescaled(_) | Resized(_) | CloseRequested)
                    .then_some(Message::Window(event))
            });
            Subscription::batch([events, keyboard::listen().map(Message::Key)])
        })
        .theme(|_: &(App, Desk)| Theme::Dark)
        // One unit of iced is one pixel of the screen; see `crisp`.
        .scale_factor(|(app, _)| 1.0 / app.scale)
        .style(|_, _| theme::Style { background_color: style::PAPER, text_color: style::TEXT })
        .font(include_bytes!("../fonts/B612-Regular.ttf").as_slice())
        .font(include_bytes!("../fonts/B612-Bold.ttf").as_slice())
        .default_font(style::REGULAR)
        .executor::<OneThread>()
        .window(window::Settings {
            size: SIZE,
            min_size: Some(Size::new(360.0, 240.0)),
            decorations: false,
            exit_on_close_request: false,
            platform_specific: window::settings::PlatformSpecific {
                application_id: "boardmarked".into(),
                ..Default::default()
            },
            ..Default::default()
        })
        .run()
}

fn view((app, _): &(App, Desk)) -> iced::Element<'_, Message> {
    view::view(app)
}

fn update((app, desk): &mut (App, Desk), message: Message) -> Task<Message> {
    let effects = app.update(message, Instant::now());
    Task::batch(effects.into_iter().map(|effect| desk.run(app, effect)))
}

/// Does the work that waits: files, processes and the socket. Every result comes back as a message.
struct Desk {
    dirs: Dirs,
    sender: UnboundedSender<Message>,
}

impl Desk {
    /// The threads that sleep until something changes.
    fn start(&self) {
        let (scenes, to_draw) = std::sync::mpsc::channel();
        self.spawn(move |_, send| {
            pictures::work(&to_draw, &pictures::cache_dir(), |id, picture| {
                send(Message::Picture(id, picture));
            });
        });
        self.spawn(move |dirs, send| {
            let watched = disk::watch(&dirs, |disk| {
                let _ = scenes.send(disk.scenes.clone());
                send(Message::Disk(disk))
            });
            if let Err(error) = watched {
                send(Message::Failed(format!(
                    "Cannot watch the files: {error}. Open the window again to see changes."
                )));
            }
        });
        self.spawn(|dirs, send| {
            let followed = daemon::follow(&dirs, |status| {
                send(match status {
                    Ok(status) => Message::Daemon(status),
                    Err(error) => Message::Failed(error.to_string()),
                });
            });
            if let Err(error) = followed {
                send(Message::Failed(format!("Cannot watch for the daemon: {error}")));
            }
        });
    }

    fn spawn(&self, work: impl FnOnce(Dirs, &dyn Fn(Message) -> bool) + Send + 'static) {
        let (dirs, sender) = (self.dirs.clone(), self.sender.clone());
        thread::spawn(move || work(dirs, &|message| sender.unbounded_send(message).is_ok()));
    }

    fn run(&self, app: &App, effect: Effect) -> Task<Message> {
        match effect {
            Effect::Write(edits) => self.spawn(move |dirs, send| {
                let (disk, error) = disk::write(&dirs, &edits);
                send(Message::Written(disk, error));
            }),
            Effect::WakeAfter(time) => self.spawn(move |_, send| {
                thread::sleep(time);
                send(Message::Wake);
            }),
            Effect::Request(line) => self.spawn(move |dirs, send| {
                send(Message::Answer(ipc::request(&dirs, &line)));
            }),
            Effect::StartDaemon => self.spawn(|dirs, send| {
                if let Err(error) = daemon::start(&dirs) {
                    send(Message::Failed(error.to_string()));
                }
            }),
            Effect::Import(number, text) => self.spawn(move |dirs, send| {
                let result = import::import(&dirs, &text, |step| {
                    send(Message::ImportStep(number, step));
                });
                send(Message::Imported(number, result));
            }),
            Effect::Open(target) => self.spawn(move |_, send| {
                let opened = Command::new("xdg-open").arg(&target).stdin(Stdio::null()).status();
                if !opened.is_ok_and(|status| status.success()) {
                    send(Message::Failed(format!("No program opens {target}")));
                }
            }),
            Effect::ReadClipboard => return clipboard::read().map(Message::Pasted),
            Effect::Copy(text) => return clipboard::write(text),
            Effect::Focus(control) => return focus(app, &control),
            Effect::Blur => return operation::focus(Id::new("nothing")),
            Effect::Measure => {
                let size = window::latest().and_then(window::size);
                return size.map(|size| Message::Window(window::Event::Resized(size)));
            }
            Effect::Exit => {
                write_costs(&app.costs);
                return iced::exit();
            }
        }
        Task::none()
    }
}

/// Gives the keys to a text field, or takes them from it, and scrolls until the control is in sight.
fn focus(app: &App, control: &Control) -> Task<Message> {
    let target = match (control, &app.cursor) {
        (Control::Grid, Some(scene)) => view::card_id(scene),
        _ => view::id(control),
    };
    let reveal = ["scenes", "settings", "general"].map(|area| {
        let target = target.clone();
        find(selector::id(area)).and_then(move |area_found| {
            let selector::Target::Scrollable { bounds: area_bounds, translation, .. } = area_found else {
                return Task::none();
            };
            find(selector::id(target.clone())).and_then(move |item| {
                let item = item.bounds();
                let inside = (area_bounds.x..area_bounds.x + area_bounds.width).contains(&item.center_x());
                let above = area_bounds.y - (item.y - translation.y);
                let below = (item.y - translation.y + item.height) - (area_bounds.y + area_bounds.height);
                let by = if above > 0.0 {
                    -above - 8.0
                } else if below > 0.0 {
                    below + 8.0
                } else {
                    0.0
                };
                match inside && by != 0.0 {
                    true => operation::scroll_by(area, operation::AbsoluteOffset { x: 0.0, y: by }),
                    false => Task::none(),
                }
            })
        })
    });
    Task::batch([operation::focus(view::id(control))].into_iter().chain(reveal))
}

fn costs_file() -> PathBuf {
    pictures::cache_dir().join("gpu-ms")
}

/// Lines of a scene and its milliseconds.
fn read_costs() -> HashMap<String, f64> {
    let text = fs::read_to_string(costs_file()).unwrap_or_default();
    let line = |line: &str| line.split_once(' ').and_then(|(scene, ms)| Some((scene.to_owned(), ms.parse().ok()?)));
    text.lines().filter_map(line).collect()
}

fn write_costs(costs: &HashMap<String, f64>) {
    let text: String = costs.iter().map(|(scene, ms)| format!("{scene} {ms}\n")).collect();
    // Only a cache: the next measurement is a better one anyway.
    let _ = files::write(&costs_file(), text.as_bytes());
}

/// iced's own pool has one thread for each core, and only ever has our streams to run.
struct OneThread(ThreadPool);

impl iced::Executor for OneThread {
    fn new() -> std::io::Result<Self> {
        ThreadPool::builder().pool_size(1).create().map(OneThread)
    }

    fn spawn(&self, future: impl Future<Output = ()> + Send + 'static) {
        self.0.spawn_ok(future);
    }

    fn block_on<T>(&self, future: impl Future<Output = T>) -> T {
        iced::futures::executor::block_on(future)
    }
}
