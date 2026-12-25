use std::collections::HashMap;
use std::io::Cursor;
use std::path::{Path, PathBuf};
use std::sync::mpsc::Receiver;
use std::{env, fs};

use boardmarked::render::{self, Preview};
use boardmarked::{Error, Result, Scene, files};
use iced::widget::image::Handle;

use crate::disk;

pub const SIZE: (u32, u32) = (384, 216);
const SUPERSAMPLING: u32 = 3;
const PREVIEW_SECONDS: f64 = 20.0;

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

pub fn draw_missing(scenes: &Receiver<Vec<Scene>>, cache: &Path, mut done: impl FnMut(String, Picture)) {
    let mut known: HashMap<String, u64> = HashMap::new();
    let mut next = scenes.recv().ok();
    while let Some(list) = next.take() {
        known.retain(|id, _| list.iter().any(|scene| scene.id == *id));
        let mut missing = Vec::new();
        for scene in list {
            let fingerprint = disk::fingerprint(&scene.dir);
            if known.get(&scene.id) == Some(&fingerprint) {
                continue;
            }
            let file = cache.join(format!("{}-{fingerprint:016x}.png", scene.id));
            match fs::read(&file).ok().and_then(|png| decode(&png).ok()) {
                Some((SIZE, pixels)) => {
                    known.insert(scene.id.clone(), fingerprint);
                    done(scene.id, Picture::ReadyRgb(pixels));
                }
                _ => missing.push((scene, fingerprint, file)),
            }
        }
        for (scene, fingerprint, file) in missing {
            if let Ok(newer) = scenes.try_recv() {
                next = Some(newer);
                break;
            }
            known.insert(scene.id.clone(), fingerprint);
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
    let size = (SIZE.0 * SUPERSAMPLING, SIZE.1 * SUPERSAMPLING);
    let png = render::preview(scene, &Preview { size, seconds: PREVIEW_SECONDS, scale: 1.0, params: &[] })?;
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
    try_to_cache(file, &encode(&pixels));
    Ok(Picture::ReadyRgb(pixels))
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
}
