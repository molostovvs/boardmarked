use std::collections::HashMap;
use std::io::Cursor;
use std::path::{Path, PathBuf};
use std::sync::mpsc::Receiver;
use std::time::{Duration, Instant};
use std::{env, fs};

use boardmarked::render::{self, Preview};
use boardmarked::{Error, Result, Scene, Theme, files};
use iced::widget::image::Handle;

use crate::disk;

pub const SIZE: (u32, u32) = (384, 216);
const SUPERSAMPLING: u32 = 3;
const PREVIEW_SECONDS: f64 = 20.0;
const COSTLY_TO_TRY_AGAIN: Duration = Duration::from_secs(2);

#[derive(Debug, Clone)]
pub enum Picture {
    ReadyRgb(Vec<u8>),
    Failed(String),
}

pub fn scale(rgb: &[u8], (width, height): (u32, u32)) -> Handle {
    let (from, to) = ((SIZE.0 as usize, SIZE.1 as usize), (width as usize, height as usize));
    let columns = covered_pixels_and_weights(from.0, to.0);
    let mut narrow = vec![0f32; to.0 * from.1 * 3];
    for (row, target) in rgb.chunks_exact(from.0 * 3).zip(narrow.chunks_exact_mut(to.0 * 3)) {
        for ((first, weights), pixel) in columns.iter().zip(target.as_chunks_mut::<3>().0) {
            for (source, weight) in row[first * 3..].as_chunks::<3>().0.iter().zip(weights) {
                (0..3).for_each(|channel| pixel[channel] += f32::from(source[channel]) * weight);
            }
        }
    }
    let mut pixels = Vec::with_capacity(to.0 * to.1 * 4);
    let mut line = vec![0f32; to.0 * 3];
    for (first, weights) in covered_pixels_and_weights(from.1, to.1) {
        line.fill(0.0);
        for (row, weight) in narrow[first * to.0 * 3..].chunks_exact(to.0 * 3).zip(weights) {
            line.iter_mut().zip(row).for_each(|(sum, value)| *sum += value * weight);
        }
        pixels.extend(
            line.as_chunks::<3>()
                .0
                .iter()
                .flat_map(|p| [p[0].round() as u8, p[1].round() as u8, p[2].round() as u8, 255]),
        );
    }
    Handle::from_rgba(width, height, pixels)
}

fn covered_pixels_and_weights(from: usize, to: usize) -> Vec<(usize, Vec<f32>)> {
    let ratio = from as f32 / to as f32;
    let reach = ratio.max(1.0);
    let weigh = |new: usize| {
        let center = (new as f32 + 0.5) * ratio - 0.5;
        let first = (center - reach).ceil().max(0.0) as usize;
        let last = ((center + reach).floor() as usize).min(from - 1);
        let raw: Vec<f32> = (first..=last).map(|old| 1.0 - (old as f32 - center).abs() / reach).collect();
        let sum: f32 = raw.iter().sum();
        (first, raw.iter().map(|weight| weight / sum).collect())
    };
    (0..to).map(weigh).collect()
}

pub fn try_to_cache(file: &Path, content: &[u8]) {
    let _ = files::write(file, content);
}

pub fn cache_dir() -> PathBuf {
    base_dir("XDG_CACHE_HOME", ".cache").join("boardmarked")
}

pub fn base_dir(variable: &str, in_home: &str) -> PathBuf {
    let home = || PathBuf::from(env::var_os("HOME").unwrap_or_default()).join(in_home);
    env::var_os(variable).map(PathBuf::from).filter(|dir| dir.is_absolute()).unwrap_or_else(home)
}

pub enum Wanted {
    Scenes(Vec<Scene>),
    Theme(Theme),
}

pub fn draw_missing(
    wanted: &Receiver<Wanted>,
    cache: &Path,
    mut theme: Theme,
    mut done: impl FnMut(String, Theme, Picture),
) {
    let mut known: HashMap<String, u64> = HashMap::new();
    let mut scenes = Vec::new();
    let mut next = wanted.recv().ok();
    while let Some(change) = next.take() {
        match change {
            Wanted::Scenes(list) => scenes = list,
            Wanted::Theme(other) if other == theme => {}
            Wanted::Theme(other) => {
                theme = other;
                known.clear();
            }
        }
        known.retain(|id, _| scenes.iter().any(|scene| scene.id == *id));
        let mut missing = Vec::new();
        for scene in &scenes {
            let fingerprint = disk::fingerprint(&scene.dir);
            if known.get(&scene.id) == Some(&fingerprint) {
                continue;
            }
            let entry = CacheEntry::new(cache, scene, theme, fingerprint);
            match entry.read() {
                Some(picture) => {
                    known.insert(scene.id.clone(), fingerprint);
                    done(scene.id.clone(), theme, picture);
                }
                None => {
                    if let Some(old) = old_picture(cache, scene, theme) {
                        done(scene.id.clone(), theme, old);
                    }
                    missing.push((scene, fingerprint, entry));
                }
            }
        }
        for (scene, fingerprint, entry) in missing {
            if let Ok(newer) = wanted.try_recv() {
                next = Some(newer);
                break;
            }
            known.insert(scene.id.clone(), fingerprint);
            let begun = Instant::now();
            let picture = draw(scene, theme).unwrap_or_else(|error| Picture::Failed(error.to_string()));
            entry.write(&picture, begun.elapsed());
            done(scene.id.clone(), theme, picture);
        }
        if next.is_none() {
            next = wanted.recv().ok();
        }
    }
}

fn name_in_cache(scene: &Scene, theme: Theme) -> String {
    match theme {
        Theme::Dark => scene.id.clone(),
        Theme::Light => format!("{}.light", scene.id),
    }
}

fn files_of(cache: &Path, scene_in_theme: &str) -> Vec<PathBuf> {
    let ours = |entry: &fs::DirEntry| {
        let name = entry.file_name().to_string_lossy().into_owned();
        let is_picture = name.ends_with(".png") || name.ends_with(".failed");
        is_picture && name.rsplit_once('-').is_some_and(|(before, _)| before == scene_in_theme)
    };
    fs::read_dir(cache).into_iter().flatten().flatten().filter(ours).map(|entry| entry.path()).collect()
}

fn old_picture(cache: &Path, scene: &Scene, theme: Theme) -> Option<Picture> {
    let other = if theme == Theme::Dark { Theme::Light } else { Theme::Dark };
    let files = [theme, other].into_iter().flat_map(|theme| files_of(cache, &name_in_cache(scene, theme)));
    files.into_iter().find_map(|file| read_picture(&file))
}

fn read_picture(file: &Path) -> Option<Picture> {
    match decode(&fs::read(file).ok()?) {
        Ok((SIZE, pixels)) => Some(Picture::ReadyRgb(pixels)),
        _ => None,
    }
}

struct CacheEntry {
    scene_in_theme: String,
    picture: PathBuf,
    failure: PathBuf,
}

impl CacheEntry {
    fn new(cache: &Path, scene: &Scene, theme: Theme, fingerprint: u64) -> Self {
        let scene_in_theme = name_in_cache(scene, theme);
        let file = |end| cache.join(format!("{scene_in_theme}-{fingerprint:016x}.{end}"));
        CacheEntry { picture: file("png"), failure: file("failed"), scene_in_theme }
    }

    fn read(&self) -> Option<Picture> {
        read_picture(&self.picture).or_else(|| fs::read_to_string(&self.failure).ok().map(Picture::Failed))
    }

    fn write(&self, picture: &Picture, spent: Duration) {
        self.remove_older();
        match picture {
            Picture::ReadyRgb(pixels) => try_to_cache(&self.picture, &encode(pixels)),
            Picture::Failed(error) if spent > COSTLY_TO_TRY_AGAIN => try_to_cache(&self.failure, error.as_bytes()),
            Picture::Failed(_) => {}
        }
    }

    fn remove_older(&self) {
        let cache = self.picture.parent().unwrap_or(Path::new("."));
        for old in files_of(cache, &self.scene_in_theme) {
            let _ = fs::remove_file(old);
        }
    }
}

fn draw(scene: &Scene, theme: Theme) -> Result<Picture> {
    let size = (SIZE.0 * SUPERSAMPLING, SIZE.1 * SUPERSAMPLING);
    let image =
        render::frame(scene, &Preview { theme, speed: 1.0, size, seconds: PREVIEW_SECONDS, scale: 1.0, params: &[] })?;
    if (image.width, image.height) != size {
        return Err(Error::new("the picture has the wrong size"));
    }
    Ok(Picture::ReadyRgb(shrink(&image.pixels)))
}

fn shrink(pixels: &[u8]) -> Vec<u8> {
    let row = (SIZE.0 * SUPERSAMPLING * 3) as usize;
    let mut small = Vec::with_capacity((SIZE.0 * SIZE.1 * 3) as usize);
    for y in 0..SIZE.1 as usize {
        for x in 0..SIZE.0 as usize {
            for channel in 0..3 {
                let block =
                    (0..SUPERSAMPLING as usize).flat_map(|dy| (0..SUPERSAMPLING as usize).map(move |dx| (dx, dy)));
                let at = |(dx, dy)| {
                    (y * SUPERSAMPLING as usize + dy) * row + (x * SUPERSAMPLING as usize + dx) * 3 + channel
                };
                let sum: u32 = block.map(|offset| u32::from(pixels[at(offset)])).sum();
                small.push((sum / (SUPERSAMPLING * SUPERSAMPLING)) as u8);
            }
        }
    }
    small
}

fn decode(data: &[u8]) -> Result<((u32, u32), Vec<u8>)> {
    let bad = |error: png::DecodingError| Error::new(error.to_string());
    let mut reader = png::Decoder::new(Cursor::new(data)).read_info().map_err(bad)?;
    let mut pixels = vec![0; reader.output_buffer_size().unwrap_or(0)];
    let info = reader.next_frame(&mut pixels).map_err(bad)?;
    match (info.color_type, info.bit_depth) {
        (png::ColorType::Rgb, png::BitDepth::Eight) => Ok(((info.width, info.height), pixels)),
        _ => Err(Error::new("the picture has another format")),
    }
}

fn encode(pixels: &[u8]) -> Vec<u8> {
    let mut data = Vec::new();
    let mut encoder = png::Encoder::new(&mut data, SIZE.0, SIZE.1);
    encoder.set_color(png::ColorType::Rgb);
    let mut writer = encoder.write_header().expect("writing to memory");
    writer.write_image_data(pixels).expect("the buffer has the size of the picture");
    writer.finish().expect("writing to memory");
    data
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_a_failure_that_took_long_is_remembered_until_the_scene_changes() {
        let root = env::temp_dir().join(format!("boardmarked-failures-{}", std::process::id()));
        let dirs = boardmarked::Dirs {
            config: root.join("config.toml"),
            user_scenes: root.join("scenes"),
            system_scenes: root.join("system"),
            socket: root.join("socket"),
        };
        let scene = boardmarked::scenes::create(&dirs, "slow-one", None).unwrap();
        let (entry, after_a_change) =
            (CacheEntry::new(&root, &scene, Theme::Dark, 1), CacheEntry::new(&root, &scene, Theme::Dark, 2));
        let failed = Picture::Failed("too slow".into());
        entry.write(&failed, Duration::from_millis(100));
        assert!(entry.read().is_none());
        entry.write(&failed, Duration::from_secs(30));
        assert!(matches!(entry.read(), Some(Picture::Failed(error)) if error == "too slow"));
        assert!(after_a_change.read().is_none());
        after_a_change.write(&Picture::ReadyRgb(vec![7; (SIZE.0 * SIZE.1 * 3) as usize]), Duration::ZERO);
        assert!(matches!(after_a_change.read(), Some(Picture::ReadyRgb(_))));
        assert!(entry.read().is_none());
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn scaling_keeps_a_flat_color_and_the_average() {
        let flat: Vec<u8> = [10, 200, 255].repeat((SIZE.0 * SIZE.1) as usize);
        for size in [(207, 116), SIZE, (501, 282)] {
            let Handle::Rgba { width, height, pixels, .. } = scale(&flat, size) else { panic!("pixels") };
            assert_eq!((width, height), size);
            assert!(pixels.as_chunks::<4>().0.iter().all(|pixel| *pixel == [10, 200, 255, 255]));
        }
        let halves: Vec<u8> =
            (0..SIZE.0 * SIZE.1).flat_map(|i| [if i % SIZE.0 < SIZE.0 / 2 { 0 } else { 255 }; 3]).collect();
        let Handle::Rgba { pixels, .. } = scale(&halves, (100, 56)) else { panic!("pixels") };
        let sum: u32 = pixels.as_chunks::<4>().0.iter().map(|pixel| u32::from(pixel[0])).sum();
        assert_eq!((sum as f32 / 5600.0).round(), 128.0);
    }

    #[test]
    fn each_theme_has_pictures_of_its_own_in_the_cache() {
        let root = env::temp_dir().join(format!("boardmarked-themes-{}", std::process::id()));
        let dirs = boardmarked::Dirs {
            config: root.join("config.toml"),
            user_scenes: root.join("scenes"),
            system_scenes: root.join("system"),
            socket: root.join("socket"),
        };
        let scene = boardmarked::scenes::create(&dirs, "glow", None).unwrap();
        let fingerprint = disk::fingerprint(&scene.dir);
        for (theme, value) in [(Theme::Dark, 1), (Theme::Light, 2)] {
            let pixels = vec![value; (SIZE.0 * SIZE.1 * 3) as usize];
            CacheEntry::new(&root, &scene, theme, fingerprint).write(&Picture::ReadyRgb(pixels), Duration::ZERO);
        }
        let (sender, wanted) = std::sync::mpsc::channel();
        sender.send(Wanted::Scenes(vec![scene])).unwrap();
        sender.send(Wanted::Theme(Theme::Light)).unwrap();
        sender.send(Wanted::Theme(Theme::Light)).unwrap();
        sender.send(Wanted::Theme(Theme::Dark)).unwrap();
        drop(sender);
        let mut seen = Vec::new();
        draw_missing(&wanted, &root, Theme::Dark, |_, theme, picture| match picture {
            Picture::ReadyRgb(pixels) => seen.push((theme, pixels[0])),
            Picture::Failed(error) => panic!("{error}"),
        });
        assert_eq!(seen, [(Theme::Dark, 1), (Theme::Light, 2), (Theme::Dark, 1)]);
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn an_old_picture_stands_in_until_the_new_one_is_drawn() {
        let root = env::temp_dir().join(format!("boardmarked-old-pictures-{}", std::process::id()));
        let dirs = boardmarked::Dirs {
            config: root.join("config.toml"),
            user_scenes: root.join("scenes"),
            system_scenes: root.join("system"),
            socket: root.join("socket"),
        };
        let scenes = ["glow", "glow-two"].map(|id| boardmarked::scenes::create(&dirs, id, None).unwrap());
        let before_the_update = 1;
        let write = |scene, theme, value| {
            let pixels = vec![value; (SIZE.0 * SIZE.1 * 3) as usize];
            CacheEntry::new(&root, scene, theme, before_the_update).write(&Picture::ReadyRgb(pixels), Duration::ZERO);
        };
        let shown = |scene, theme| match old_picture(&root, scene, theme) {
            Some(Picture::ReadyRgb(pixels)) => Some(pixels[0]),
            _ => None,
        };
        write(&scenes[1], Theme::Dark, 9);
        assert_eq!(shown(&scenes[0], Theme::Light), None, "the picture belongs to another scene");
        write(&scenes[0], Theme::Dark, 1);
        assert_eq!(shown(&scenes[0], Theme::Light), Some(1), "better than an empty card");
        write(&scenes[0], Theme::Light, 2);
        assert_eq!((shown(&scenes[0], Theme::Light), shown(&scenes[0], Theme::Dark)), (Some(2), Some(1)));
        fs::remove_dir_all(root).unwrap();
    }
}
