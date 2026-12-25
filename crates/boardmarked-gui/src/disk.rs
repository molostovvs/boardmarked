//! The files that the window shows: the config and the scenes. A thread reads them again when they change.

use std::collections::BTreeMap;
use std::fs;
use std::hash::{DefaultHasher, Hash, Hasher};
use std::mem::MaybeUninit;
use std::os::unix::ffi::OsStrExt;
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
    /// Of every scene directory, by id: another number after every change of its files.
    pub versions: BTreeMap<String, u64>,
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
        let scenes = list.scenes.iter().map(|scene| (&scene.id, &scene.dir));
        let dirs = scenes.chain(list.broken.iter().map(|broken| (&broken.id, &broken.dir)));
        let versions = dirs.map(|(id, dir)| (id.clone(), version(dir))).collect();
        Disk { at, config, config_error, scenes: list.scenes, broken: list.broken, versions }
    }
}

pub fn version(dir: &Path) -> u64 {
    let mut files: Vec<_> = fs::read_dir(dir).into_iter().flatten().flatten().collect();
    files.retain(|file| !is_hidden(file.file_name().as_bytes()));
    files.sort_by_key(|file| file.file_name());
    let mut hasher = DefaultHasher::new();
    for file in files {
        if let Ok(data) = fs::metadata(file.path()) {
            (file.file_name(), data.len(), data.modified().ok()).hash(&mut hasher);
        }
    }
    hasher.finish()
}

/// Hidden files are the unfinished ones of editors and of our own library.
fn is_hidden(name: &[u8]) -> bool {
    name.starts_with(b".")
}

/// What applies while the file cannot be read.
fn empty(dirs: &Dirs) -> Config {
    let nowhere = Dirs { config: PathBuf::from("/nonexistent"), ..dirs.clone() };
    Config::load(&nowhere).expect("a missing file is an empty one")
}

/// Writes the edits and returns what is in the files after it, and why the edits are not.
pub fn write(dirs: &Dirs, edits: &Edits) -> (Disk, Option<Error>) {
    let save = || {
        let mut config = Config::load(dirs)?;
        for (key, value) in edits {
            apply(&mut config, key, value.as_deref())?;
        }
        config.save()
    };
    // Another program may have saved the file between our reading and writing.
    let result: Result<()> = save().or_else(|_| save());
    (Disk::read(dirs), result.err())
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
        // Before reading: a file that comes in between would be missed.
        for root in [&dirs.system_scenes, &dirs.user_scenes] {
            add(root);
            fs::read_dir(root).into_iter().flatten().flatten().for_each(|entry| add(&entry.path()));
        }
        let disk = Disk::read(dirs);
        disk.scenes.iter().for_each(|scene| add(&scene.dir));
        if !changed(disk) {
            return Ok(());
        }
        let mut reader = inotify::Reader::new(&inotify, &mut buffer);
        let mut ours = false;
        while !ours || !reader.is_buffer_empty() {
            ours |= !reader.next()?.file_name().is_some_and(|name| is_hidden(name.to_bytes()));
        }
        thread::sleep(SETTLE);
    }
}
