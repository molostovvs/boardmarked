use std::collections::BTreeMap;
use std::fs;
use std::hash::{DefaultHasher, Hash, Hasher};
use std::mem::MaybeUninit;
use std::path::{Path, PathBuf};
use std::sync::atomic::{AtomicU64, Ordering};
use std::thread;
use std::time::Duration;

use boardmarked::scenes::{self, Broken};
use boardmarked::{Config, Dirs, Error, Scene, files};
use rustix::fs::inotify::{self, CreateFlags, WatchFlags};

use crate::app::{Edits, apply};

const TIME_TO_FINISH_SAVING: Duration = Duration::from_millis(20);

#[derive(Debug, Clone)]
pub struct Disk {
    pub sequence: u64,
    pub config: Config,
    pub config_error: Option<String>,
    pub scenes: Vec<Scene>,
    pub broken: Vec<Broken>,
    pub fingerprints: BTreeMap<String, u64>,
}

impl Disk {
    pub fn read(dirs: &Dirs) -> Self {
        static NEXT: AtomicU64 = AtomicU64::new(1);
        let sequence = NEXT.fetch_add(1, Ordering::SeqCst);
        let (config, config_error) = match Config::load(dirs) {
            Ok(config) => (config, None),
            Err(error) => (config_without_file(dirs), Some(error.to_string())),
        };
        let mut list = scenes::list(dirs);
        if let Ok(Some(name)) = config.get("scene")
            && let Some(outside) = name.as_str().filter(|name| Path::new(name).is_absolute())
            && !list.scenes.iter().any(|scene| scene.dir == Path::new(outside))
        {
            list.scenes.extend(scenes::find(dirs, outside));
        }
        let scenes = list.scenes.iter().map(|scene| (&scene.id, &scene.dir));
        let dirs = scenes.chain(list.broken.iter().map(|broken| (&broken.id, &broken.dir)));
        let fingerprints = dirs.map(|(id, dir)| (id.clone(), fingerprint(dir))).collect();
        Disk { sequence, config, config_error, scenes: list.scenes, broken: list.broken, fingerprints }
    }
}

pub fn fingerprint(dir: &Path) -> u64 {
    let mut hasher = DefaultHasher::new();
    for file in files::visible_tree(dir).files {
        if let Ok(data) = fs::metadata(&file) {
            (file.strip_prefix(dir).ok(), data.len(), data.modified().ok()).hash(&mut hasher);
        }
    }
    hasher.finish()
}

fn config_without_file(dirs: &Dirs) -> Config {
    let nowhere = Dirs { config: PathBuf::from("/nonexistent"), ..dirs.clone() };
    Config::load(&nowhere).expect("a missing file is an empty one")
}

pub fn write(dirs: &Dirs, edits: &Edits) -> (Disk, Option<Error>) {
    let save = || {
        Config::change(dirs, |config| edits.iter().try_for_each(|(key, value)| apply(config, key, value.as_deref())))
    };
    let save_again = |_| save();
    let result = save().or_else(save_again);
    (Disk::read(dirs), result.err())
}

pub fn watch(dirs: &Dirs, mut changed: impl FnMut(Disk) -> bool) -> std::io::Result<()> {
    for dir in [dirs.config.parent(), Some(&dirs.user_scenes)].into_iter().flatten() {
        fs::create_dir_all(dir)?;
    }
    let inotify = inotify::init(CreateFlags::CLOEXEC)?;
    let watch_if_it_exists = |dir: &Path| {
        let events = WatchFlags::CLOSE_WRITE | WatchFlags::MOVE | WatchFlags::DELETE | WatchFlags::CREATE;
        let _ = inotify::add_watch(&inotify, dir, events | WatchFlags::ONLYDIR);
    };
    let watch_tree = |dir: &Path| files::visible_tree(dir).directories.iter().for_each(|dir| watch_if_it_exists(dir));
    let mut buffer = [MaybeUninit::uninit(); 4096];
    loop {
        for file in [Some(dirs.config.clone()), fs::canonicalize(&dirs.config).ok()].into_iter().flatten() {
            file.parent().map(watch_if_it_exists);
        }
        for root in [&dirs.system_scenes, &dirs.user_scenes] {
            watch_if_it_exists(root);
            let scenes = fs::read_dir(root).into_iter().flatten().flatten();
            scenes.for_each(|entry| watch_tree(&entry.path()));
        }
        let disk = Disk::read(dirs);
        disk.scenes.iter().for_each(|scene| watch_tree(&scene.dir));
        if !changed(disk) {
            return Ok(());
        }
        let mut reader = inotify::Reader::new(&inotify, &mut buffer);
        let mut ours = false;
        while !ours || !reader.is_buffer_empty() {
            ours |= !reader.next()?.file_name().is_some_and(|name| name.to_bytes().starts_with(b"."));
        }
        thread::sleep(TIME_TO_FINISH_SAVING);
    }
}
