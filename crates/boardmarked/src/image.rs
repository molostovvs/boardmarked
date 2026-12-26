use std::fmt;
use std::str::FromStr;

use crate::error::{Error, Result, err};

pub struct Image {
    pub width: u32,
    pub height: u32,
    pub pixels: Vec<u8>,
}

impl Image {
    pub fn grid(columns: usize, pictures: &[Image]) -> Image {
        const LINE: usize = 4;
        const GRAY: u8 = 128;
        let (width, height) = (pictures[0].width as usize, pictures[0].height as usize);
        let rows = pictures.len().div_ceil(columns);
        let (all_width, all_height) = (columns * (width + LINE) - LINE, rows * (height + LINE) - LINE);
        let mut pixels = vec![GRAY; all_width * all_height * 3];
        for (i, picture) in pictures.iter().enumerate() {
            let (left, top) = (i % columns * (width + LINE), i / columns * (height + LINE));
            for (y, row) in picture.pixels.chunks_exact(width * 3).enumerate() {
                let start = ((top + y) * all_width + left) * 3;
                pixels[start..start + row.len()].copy_from_slice(row);
            }
        }
        Image { width: all_width as u32, height: all_height as u32, pixels }
    }

    pub fn crop(&self, part: Part) -> Result<Image> {
        let Part { width, height, left, top } = part;
        if width == 0 || height == 0 || left + width > self.width || top + height > self.height {
            return err!("the part {part} is not inside the picture of {}x{}", self.width, self.height);
        }
        let row = |y: u32| {
            let start = (y * self.width + left) as usize * 3;
            &self.pixels[start..start + width as usize * 3]
        };
        Ok(Image { width, height, pixels: (top..top + height).flat_map(row).copied().collect() })
    }

    pub fn to_png(&self) -> Vec<u8> {
        let mut data = Vec::new();
        let mut encoder = png::Encoder::new(&mut data, self.width, self.height);
        encoder.set_color(png::ColorType::Rgb);
        encoder.set_depth(png::BitDepth::Eight);
        let mut writer = encoder.write_header().expect("writing to memory");
        writer.write_image_data(&self.pixels).expect("the buffer has the size of the picture");
        writer.finish().expect("writing to memory");
        data
    }
}

#[derive(Debug, Clone, Copy, PartialEq)]
pub struct Part {
    pub width: u32,
    pub height: u32,
    pub left: u32,
    pub top: u32,
}

impl FromStr for Part {
    type Err = Error;

    fn from_str(text: &str) -> Result<Part> {
        let numbers: Option<Vec<u32>> =
            text.split(['x', '+']).map(|n| n.parse().ok().filter(|n| *n <= 16384)).collect();
        match numbers.as_deref() {
            Some(&[width, height, left, top]) => Ok(Part { width, height, left, top }),
            _ => err!("write a part as WIDTHxHEIGHT+LEFT+TOP in pixels, for example 960x540+1200+300"),
        }
    }
}

impl fmt::Display for Part {
    fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result {
        write!(f, "{}x{}+{}+{}", self.width, self.height, self.left, self.top)
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_part_keeps_its_pixels() {
        let pixels = (0..4 * 3 * 3).collect();
        let image = Image { width: 4, height: 3, pixels };
        let part = image.crop("2x2+1+1".parse().unwrap()).unwrap();
        assert_eq!((part.width, part.height), (2, 2));
        assert_eq!(part.pixels, [15, 16, 17, 18, 19, 20, 27, 28, 29, 30, 31, 32]);
        assert!(image.crop("2x2+3+0".parse().unwrap()).is_err_and(|error| error.to_string().contains("4x3")));
        assert!("2x2".parse::<Part>().is_err());
    }
}
