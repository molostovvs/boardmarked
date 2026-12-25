//! Pictures in memory: 8 bits per channel, the first row at the top.

use std::io::Cursor;

use crate::error::{Error, Result, err};

pub struct Image {
    pub width: u32,
    pub height: u32,
    /// 1 to 4
    pub channels: usize,
    pub pixels: Vec<u8>,
}

impl Image {
    /// Calls `pixel` with x and y, where y = 0 is the bottom row as in a shader.
    pub fn draw(width: u32, height: u32, mut pixel: impl FnMut(u32, u32) -> [u8; 4]) -> Self {
        let pixels = (0..height).rev().flat_map(|y| (0..width).map(move |x| (x, y))).flat_map(|(x, y)| pixel(x, y));
        Image { width, height, channels: 4, pixels: pixels.collect() }
    }

    /// Reads a PNG or JPEG file.
    pub fn decode(data: &[u8]) -> Result<Self> {
        if data.starts_with(b"\x89PNG") {
            let bad = |error: png::DecodingError| Error::new(format!("cannot read the PNG file: {error}"));
            let mut decoder = png::Decoder::new(Cursor::new(data));
            decoder.set_transformations(png::Transformations::normalize_to_color8());
            let mut reader = decoder.read_info().map_err(bad)?;
            let mut pixels =
                vec![0; reader.output_buffer_size().ok_or_else(|| Error::new("the PNG file is too large"))?];
            let info = reader.next_frame(&mut pixels).map_err(bad)?;
            pixels.truncate(info.buffer_size());
            Ok(Image { width: info.width, height: info.height, channels: info.color_type.samples(), pixels })
        } else if data.starts_with(&[0xff, 0xd8]) {
            let mut decoder = zune_jpeg::JpegDecoder::new(Cursor::new(data));
            let pixels = decoder.decode().map_err(|error| Error::new(format!("cannot read the JPEG file: {error}")))?;
            let (width, height) = decoder.dimensions().expect("known after decoding");
            let channels = pixels.len() / (width * height);
            Ok(Image { width: width as u32, height: height as u32, channels, pixels })
        } else {
            err!("this is neither a PNG nor a JPEG file")
        }
    }

    pub fn flip(&mut self) {
        let row = self.width as usize * self.channels;
        let rows: Vec<u8> = self.pixels.chunks_exact(row).rev().flatten().copied().collect();
        self.pixels = rows;
    }

    pub fn to_png(&self) -> Vec<u8> {
        let mut data = Vec::new();
        let mut encoder = png::Encoder::new(&mut data, self.width, self.height);
        encoder.set_depth(png::BitDepth::Eight);
        encoder.set_color(match self.channels {
            1 => png::ColorType::Grayscale,
            2 => png::ColorType::GrayscaleAlpha,
            3 => png::ColorType::Rgb,
            _ => png::ColorType::Rgba,
        });
        let mut writer = encoder.write_header().expect("writing to memory");
        writer.write_image_data(&self.pixels).expect("the buffer has the size of the picture");
        writer.finish().expect("writing to memory");
        data
    }
}
