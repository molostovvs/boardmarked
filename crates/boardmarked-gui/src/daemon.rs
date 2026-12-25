//! The connection to `boardmarkedd`.

use std::fs::{self, File};
use std::mem::MaybeUninit;
use std::os::unix::process::CommandExt;
use std::path::PathBuf;
use std::process::{Command, Stdio};
use std::time::{Duration, Instant};
use std::{env, thread};

use boardmarked::ipc::{self, Status};
use boardmarked::{Dirs, Error};
use rustix::fs::inotify::{self, CreateFlags, WatchFlags};

use crate::pictures;

/// From the program to its socket: Vulkan and the first scene take a moment.
const PATIENCE: Duration = Duration::from_secs(5);

/// Calls `changed` with every new status, and with `None` when the daemon is gone. Never returns by itself: without a
/// daemon it sleeps until a new socket appears.
pub fn follow(dirs: &Dirs, mut changed: impl FnMut(Result<Option<Status>, Error>)) -> std::io::Result<()> {
    let runtime = dirs.socket.parent().map(PathBuf::from).unwrap_or_default();
    let inotify = inotify::init(CreateFlags::CLOEXEC)?;
    inotify::add_watch(&inotify, &runtime, WatchFlags::CREATE | WatchFlags::ONLYDIR)?;
    let mut buffer = [MaybeUninit::uninit(); 4096];
    let mut reader = inotify::Reader::new(&inotify, &mut buffer);
    loop {
        // The socket is there a moment before it answers.
        for _ in 0..20 {
            match ipc::watch(dirs) {
                Ok(answers) => {
                    answers.for_each(|answer| changed(answer.map(Some)));
                    break;
                }
                Err(Error::NotRunning) if dirs.socket.exists() => thread::sleep(Duration::from_millis(25)),
                Err(_) => break,
            }
        }
        changed(Ok(None));
        while reader.next()?.file_name().map(|name| name.to_bytes()) != Some(b"boardmarked.sock") {}
    }
}

/// Starts the systemd unit, or the program itself where the unit is not installed. Returns what went wrong.
pub fn start(dirs: &Dirs) -> Result<(), Error> {
    let unit = Command::new("systemctl")
        .args(["--user", "start", "boardmarked.service"])
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(Stdio::null())
        .status();
    let begun = Instant::now();
    if unit.is_ok_and(|status| status.success()) {
        while begun.elapsed() < PATIENCE {
            if ipc::request(dirs, "status").is_ok() {
                return Ok(());
            }
            thread::sleep(Duration::from_millis(100));
        }
        return Err(Error::new("boardmarked.service does not run. See `systemctl --user status boardmarked`."));
    }
    // Not a pipe: nobody reads it after the start, and a full one would stop the daemon.
    let log = pictures::cache_dir().join("boardmarkedd.log");
    let _ = fs::create_dir_all(pictures::cache_dir());
    let output = File::create(&log).map_or_else(|_| Stdio::null(), Stdio::from);
    let sibling = env::current_exe().ok().map(|exe| exe.with_file_name("boardmarkedd")).filter(|path| path.exists());
    let mut child = Command::new(sibling.unwrap_or_else(|| "boardmarkedd".into()))
        .stdin(Stdio::null())
        .stdout(Stdio::null())
        .stderr(output)
        // It outlives the window, also when that was started in a terminal.
        .process_group(0)
        .spawn()
        .map_err(|error| {
            Error::new(format!("Cannot start boardmarkedd: {error}. Is boardmarked installed completely?"))
        })?;
    while begun.elapsed() < PATIENCE {
        if ipc::request(dirs, "status").is_ok() {
            // Reaps it, should it end before the window does.
            thread::spawn(move || child.wait());
            return Ok(());
        }
        if child.try_wait().ok().flatten().is_some() {
            let message = fs::read_to_string(&log).unwrap_or_default();
            return Err(Error::new(format!("boardmarkedd ended: {}", message.trim())));
        }
        thread::sleep(Duration::from_millis(50));
    }
    Err(Error::new("boardmarkedd has started but does not answer. Run it in a terminal to see why."))
}
