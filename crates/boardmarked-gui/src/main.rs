mod app;
mod color;
mod crisp;
mod daemon;
mod desktop;
mod disk;
mod pictures;
#[cfg(test)]
mod snapshots;
mod style;
mod trash;
mod view;

use std::cell::RefCell;
use std::collections::HashMap;
use std::hash::{DefaultHasher, Hash, Hasher};
use std::path::PathBuf;
use std::process::{self, Command, Stdio};
use std::sync::mpsc::{self, Sender};
use std::time::{Duration, Instant};
use std::{env, fs, thread};

use app::{App, Control, Effect, Message};
use boardmarked::{Dirs, Theme, ipc};
use disk::Disk;
use iced::futures::channel::mpsc::{UnboundedSender, unbounded};
use iced::futures::executor::ThreadPool;
use iced::widget::selector::{self, find};
use iced::widget::{Id, operation};
use iced::{Size, Subscription, Task, keyboard, theme, window};
use pictures::Wanted;

const SIZE: Size = Size::new(1100.0, 720.0);
const LONGEST_WAIT_FOR_THE_THEME: Duration = Duration::from_millis(100);

fn main() -> iced::Result {
    if ["WAYLAND_DISPLAY", "WAYLAND_SOCKET", "DISPLAY"]
        .iter()
        .all(|name| env::var_os(name).is_none_or(|it| it.is_empty()))
    {
        eprintln!("error: boardmarked-gui needs a desktop, but WAYLAND_DISPLAY is not set");
        process::exit(1);
    }
    let dirs = Dirs::from_env();
    let (sender, receiver) = unbounded();
    let (pictures, wanted) = mpsc::channel();
    let desk = Desk { dirs: dirs.clone(), sender, pictures };
    let theme_of_the_desktop = desk.follow_the_desktop();
    let mut app = App::new(dirs.clone(), Disk::read(&dirs), SIZE);
    app.frame_gpu_ms = read_costs();
    if app.config.theme().is_none()
        && let Ok(theme) = theme_of_the_desktop.recv_timeout(LONGEST_WAIT_FOR_THE_THEME)
    {
        app.update(Message::Desktop(theme), Instant::now());
    }
    desk.start(wanted, app.theme);
    let started_once = RefCell::new(Some(((app, desk), Task::stream(receiver))));
    iced::application(move || started_once.take().expect("one window"), update, view)
        .title("boardmarked")
        .subscription(|_| {
            let events = window::events().filter_map(|(_, event)| {
                use window::Event::{CloseRequested, Opened, Rescaled, Resized};
                matches!(event, Opened { .. } | Rescaled(_) | Resized(_) | CloseRequested)
                    .then_some(Message::Window(event))
            });
            Subscription::batch([events, keyboard::listen().map(Message::Key)])
        })
        .theme(|(app, _): &(App, Desk)| style::iced_theme(app.theme))
        .scale_factor(|(app, _)| 1.0 / app.scale)
        .style(|_, theme| theme::Style { background_color: style::PAPER.on(theme), text_color: style::TEXT.on(theme) })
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

struct Desk {
    dirs: Dirs,
    sender: UnboundedSender<Message>,
    pictures: Sender<Wanted>,
}

impl Desk {
    fn follow_the_desktop(&self) -> mpsc::Receiver<Theme> {
        let (first, answer) = mpsc::channel();
        self.spawn(move |_, send| {
            let Ok(bus) = desktop::session_bus() else { return };
            let _ = desktop::follow(bus, |theme| {
                let _ = first.send(theme);
                send(Message::Desktop(theme));
            });
        });
        answer
    }

    fn start(&self, wanted: mpsc::Receiver<Wanted>, theme: Theme) {
        self.spawn(move |_, send| {
            pictures::draw_missing(&wanted, &pictures::cache_dir(), theme, |id, theme, picture| {
                send(Message::Picture(id, theme, picture));
            });
        });
        let scenes = self.pictures.clone();
        self.spawn(move |dirs, send| {
            let watched = disk::watch(&dirs, |disk| {
                let _ = scenes.send(Wanted::Scenes(disk.scenes.clone()));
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
                let (disk, failure) = disk::write(&dirs, &edits);
                send(Message::Written { disk, failure });
            }),
            Effect::WakeAfter(time) => self.spawn(move |_, send| {
                thread::sleep(time);
                send(Message::Wake);
            }),
            Effect::DrawPictures(theme) => {
                let _ = self.pictures.send(Wanted::Theme(theme));
            }
            Effect::Request(line) => self.spawn(move |dirs, send| {
                send(Message::Answer(ipc::request(&dirs, &line)));
            }),
            Effect::StartDaemon => self.spawn(|dirs, send| {
                if let Err(error) = daemon::start(&dirs) {
                    send(Message::Failed(error.to_string()));
                }
            }),
            Effect::Trash(id, dir) => self.spawn(move |dirs, send| {
                let trash = pictures::base_dir("XDG_DATA_HOME", ".local/share").join("Trash");
                send(match trash::put(&dir, &trash) {
                    Ok(()) => Message::Trashed(id, Disk::read(&dirs)),
                    Err(error) => Message::Failed(format!("Cannot move {} to the trash: {error}", dir.display())),
                });
            }),
            Effect::Open(target) => self.spawn(move |_, send| {
                let opened = Command::new("xdg-open").arg(&target).stdin(Stdio::null()).status();
                if !opened.is_ok_and(|status| status.success()) {
                    send(Message::Failed(format!("No program opens {target}")));
                }
            }),
            Effect::FocusAndReveal(control) => return focus(app, &control),
            Effect::Blur => return operation::focus(Id::new("nothing")),
            Effect::MeasureWindow => {
                let size = window::latest().and_then(window::size);
                return size.map(|size| Message::Window(window::Event::Resized(size)));
            }
            Effect::Exit => {
                write_costs(&app.frame_gpu_ms);
                return iced::exit();
            }
        }
        Task::none()
    }
}

fn focus(app: &App, control: &Control) -> Task<Message> {
    let target = match (control, &app.grid_cursor) {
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

fn graphics_cards() -> u64 {
    let entries = fs::read_dir("/sys/class/drm").into_iter().flatten().flatten().map(|entry| entry.path());
    let mut cards: Vec<_> = entries.filter_map(|entry| fs::read(entry.join("device/uevent")).ok()).collect();
    cards.sort();
    let mut hasher = DefaultHasher::new();
    cards.hash(&mut hasher);
    hasher.finish()
}

fn read_costs() -> HashMap<String, f64> {
    let text = fs::read_to_string(costs_file()).unwrap_or_default();
    let Some(text) = text.strip_prefix(&format!("{:x}\n", graphics_cards())) else { return HashMap::new() };
    let line = |line: &str| line.split_once(' ').and_then(|(scene, ms)| Some((scene.to_owned(), ms.parse().ok()?)));
    text.lines().filter_map(line).collect()
}

fn write_costs(costs: &HashMap<String, f64>) {
    let text: String = costs.iter().map(|(scene, ms)| format!("{scene} {ms}\n")).collect();
    pictures::try_to_cache(&costs_file(), format!("{:x}\n{text}", graphics_cards()).as_bytes());
}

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
