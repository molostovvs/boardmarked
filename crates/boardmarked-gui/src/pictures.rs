//! A small picture of every scene, drawn once by the daemon's program and kept in the cache directory.

use std::collections::HashMap;
use std::hash::{DefaultHasher, Hash, Hasher};
use std::io::Cursor;
use std::path::{Path, PathBuf};
use std::sync::mpsc::Receiver;
use std::{env, fs};

use boardmarked::render::{self, Preview};
use boardmarked::{Error, Result, Scene, files};
use iced::widget::image::Handle;

pub const SIZE: (u32, u32) = (384, 216);
/// Drawn larger and averaged: a line of one pixel would be too heavy in a picture this small.
const FINER: u32 = 3;
/// The animation time of the picture. At 0 many shaders have not begun yet.
const MOMENT: f64 = 20.0;

#[derive(Debug, Clone)]
pub enum Picture {
    /// RGB pixels in [`SIZE`].
    Ready(Vec<u8>),
    Failed(String),
}

/// The picture in the size in which the window shows it. The software renderer would place a picture that it has to
/// scale up to a pixel beside its frame, and draw it slower and rougher.
pub fn scale(rgb: &[u8], (width, height): (u32, u32)) -> Handle {
    let (from, to) = ((SIZE.0 as usize, SIZE.1 as usize), (width as usize, height as usize));
    let columns = weights(from.0, to.0);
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
    for (first, weights) in weights(from.1, to.1) {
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

/// For every new pixel, the first old one that it covers and the part that each of them has.
fn weights(from: usize, to: usize) -> Vec<(usize, Vec<f32>)> {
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

pub fn cache_dir() -> PathBuf {
    let home = || PathBuf::from(env::var_os("HOME").unwrap_or_default()).join(".cache");
    let cache = env::var_os("XDG_CACHE_HOME").map(PathBuf::from).filter(|dir| dir.is_absolute()).unwrap_or_else(home);
    cache.join("boardmarked")
}

/// Makes the pictures of every list of scenes that comes in. What is in the cache comes first.
pub fn work(scenes: &Receiver<Vec<Scene>>, cache: &Path, mut done: impl FnMut(String, Picture)) {
    let mut known: HashMap<String, u64> = HashMap::new();
    let mut next = scenes.recv().ok();
    while let Some(list) = next.take() {
        let mut missing = Vec::new();
        for scene in list {
            let version = version(&scene.dir);
            if known.get(&scene.id) == Some(&version) {
                continue;
            }
            let file = cache.join(format!("{}-{version:016x}.png", scene.id));
            match fs::read(&file).ok().and_then(|png| decode(&png).ok()) {
                Some((SIZE, pixels)) => {
                    known.insert(scene.id.clone(), version);
                    done(scene.id, Picture::Ready(pixels));
                }
                _ => missing.push((scene, version, file)),
            }
        }
        for (scene, version, file) in missing {
            if let Ok(newer) = scenes.try_recv() {
                next = Some(newer);
                break;
            }
            known.insert(scene.id.clone(), version);
            done(
                scene.id.clone(),
                draw(&scene, cache, &file).unwrap_or_else(|error| Picture::Failed(error.to_string())),
            );
        }
        if next.is_none() {
            next = scenes.recv().ok();
        }
    }
}

fn draw(scene: &Scene, cache: &Path, file: &Path) -> Result<Picture> {
    let size = (SIZE.0 * FINER, SIZE.1 * FINER);
    let png = render::preview(scene, &Preview { size, seconds: MOMENT, scale: 1.0, params: &[] })?;
    let ((width, height), pixels) = decode(&png)?;
    if (width, height) != size {
        return Err(Error::new("the picture has the wrong size"));
    }
    let pixels = shrink(&pixels);
    for old in fs::read_dir(cache).into_iter().flatten().flatten() {
        let name = old.file_name().to_string_lossy().into_owned();
        if name.rsplit_once('-').is_some_and(|(id, end)| id == scene.id && end.ends_with(".png")) {
            let _ = fs::remove_file(old.path());
        }
    }
    // Without a cache the window still has its picture.
    let _ = files::write(file, &encode(&pixels));
    Ok(Picture::Ready(pixels))
}

/// Changes with every file of the scene.
fn version(dir: &Path) -> u64 {
    let mut files: Vec<_> = fs::read_dir(dir).into_iter().flatten().flatten().collect();
    files.sort_by_key(|file| file.file_name());
    let mut hasher = DefaultHasher::new();
    for file in files {
        if let Ok(data) = fs::metadata(file.path()) {
            (file.file_name(), data.len(), data.modified().ok()).hash(&mut hasher);
        }
    }
    hasher.finish()
}

fn shrink(pixels: &[u8]) -> Vec<u8> {
    let row = (SIZE.0 * FINER * 3) as usize;
    let mut small = Vec::with_capacity((SIZE.0 * SIZE.1 * 3) as usize);
    for y in 0..SIZE.1 as usize {
        for x in 0..SIZE.0 as usize {
            for channel in 0..3 {
                let block = (0..FINER as usize).flat_map(|dy| (0..FINER as usize).map(move |dx| (dx, dy)));
                let at = |(dx, dy)| (y * FINER as usize + dy) * row + (x * FINER as usize + dx) * 3 + channel;
                let sum: u32 = block.map(|offset| u32::from(pixels[at(offset)])).sum();
                small.push((sum / (FINER * FINER)) as u8);
            }
        }
    }
    small
}

/// Size and RGB pixels.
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
    fn scaling_keeps_a_flat_color_and_the_average() {
        let flat: Vec<u8> = [10, 200, 255].repeat((SIZE.0 * SIZE.1) as usize);
        for size in [(207, 116), SIZE, (501, 282)] {
            let Handle::Rgba { width, height, pixels, .. } = scale(&flat, size) else { panic!("pixels") };
            assert_eq!((width, height), size);
            assert!(pixels.as_chunks::<4>().0.iter().all(|pixel| *pixel == [10, 200, 255, 255]));
        }
        // Left half black, right half white.
        let halves: Vec<u8> =
            (0..SIZE.0 * SIZE.1).flat_map(|i| [if i % SIZE.0 < SIZE.0 / 2 { 0 } else { 255 }; 3]).collect();
        let Handle::Rgba { pixels, .. } = scale(&halves, (100, 56)) else { panic!("pixels") };
        let sum: u32 = pixels.as_chunks::<4>().0.iter().map(|pixel| u32::from(pixel[0])).sum();
        assert_eq!((sum as f32 / 5600.0).round(), 128.0);
    }
}
