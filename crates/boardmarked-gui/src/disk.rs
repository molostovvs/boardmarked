//! The files that the window shows: the config and the scenes. A thread reads them again when they change.

use std::fs;
use std::mem::MaybeUninit;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::thread;
use std::time::Duration;

use boardmarked::scenes::{self, Broken};
use boardmarked::{Config, Dirs, Error, Result, Scene};
use rustix::fs::inotify::{self, CreateFlags, WatchFlags};

use crate::app::{Edits, apply};

/// A program that saves a file makes several changes.
const SETTLE: Duration = Duration::from_millis(20);

#[derive(Debug, Clone)]
pub struct Disk {
    /// Later content has a higher number, whichever thread has read it.
    pub at: u64,
    pub config: Config,
    pub config_error: Option<String>,
    pub scenes: Vec<Scene>,
    pub broken: Vec<Broken>,
}

impl Disk {
    pub fn read(dirs: &Dirs) -> Self {
        static CLOCK: AtomicU64 = AtomicU64::new(1);
        let at = CLOCK.fetch_add(1, Ordering::SeqCst);
        let (config, config_error) = match Config::load(dirs) {
            Ok(config) => (config, None),
            Err(error) => (empty(dirs), Some(error.to_string())),
        };
        let mut list = scenes::list(dirs);
        // A scene directory of the user somewhere else.
        if let Ok(Some(name)) = config.get("scene")
            && let Some(path) = name.as_str().filter(|name| Path::new(name).is_absolute())
            && !list.scenes.iter().any(|scene| scene.dir == Path::new(path))
        {
            list.scenes.extend(scenes::find(dirs, path));
        }
        Disk { at, config, config_error, scenes: list.scenes, broken: list.broken }
    }
}

/// What applies while the file cannot be read.
fn empty(dirs: &Dirs) -> Config {
    let nowhere = Dirs { config: PathBuf::from("/nonexistent"), ..dirs.clone() };
    Config::load(&nowhere).expect("a missing file is an empty one")
}

/// Writes the edits and returns what is in the files after it.
pub fn write(dirs: &Dirs, edits: &Edits) -> std::result::Result<Disk, (Disk, Error)> {
    let save = || {
        let mut config = Config::load(dirs)?;
        for (key, value) in edits {
            apply(&mut config, key, value.as_deref())?;
        }
        config.save()
    };
    // Another program may have saved the file between our reading and writing.
    let result: Result<()> = save().or_else(|_| save());
    let disk = Disk::read(dirs);
    result.map(|()| disk.clone()).map_err(|error| (disk, error))
}

/// Calls `changed` after every change of the files, until it returns false.
pub fn watch(dirs: &Dirs, mut changed: impl FnMut(Disk) -> bool) -> std::io::Result<()> {
    // Without them there is nothing to watch, and a change of the parents wakes us up for every other program.
    for dir in [dirs.config.parent(), Some(&dirs.user_scenes)].into_iter().flatten() {
        fs::create_dir_all(dir)?;
    }
    let inotify = inotify::init(CreateFlags::CLOEXEC)?;
    let add = |dir: &Path| {
        let events = WatchFlags::CLOSE_WRITE | WatchFlags::MOVE | WatchFlags::DELETE | WatchFlags::CREATE;
        // A scene can disappear in this moment; its parent reports that.
        let _ = inotify::add_watch(&inotify, dir, events | WatchFlags::ONLYDIR);
    };
    let mut buffer = [MaybeUninit::uninit(); 4096];
    loop {
        for file in [Some(dirs.config.clone()), fs::canonicalize(&dirs.config).ok()].into_iter().flatten() {
            file.parent().map(add);
        }
        for dir in [&dirs.system_scenes, &dirs.user_scenes] {
            add(dir);
        }
        let disk = Disk::read(dirs);
        disk.scenes
            .iter()
            .map(|scene| &scene.dir)
            .chain(disk.broken.iter().map(|broken| &broken.dir))
            .for_each(|dir| add(dir));
        if !changed(disk) {
            return Ok(());
        }
        let mut reader = inotify::Reader::new(&inotify, &mut buffer);
        let mut ours = false;
        while !ours || !reader.is_buffer_empty() {
            // Hidden files are the unfinished ones of editors and of our own library.
            ours |= !reader.next()?.file_name().is_some_and(|name| name.to_bytes().starts_with(b"."));
        }
        thread::sleep(SETTLE);
    }
}
