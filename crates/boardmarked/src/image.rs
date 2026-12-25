/// A picture in memory: red, green and blue with 8 bits each, the first row at the top.
pub struct Image {
    pub width: u32,
    pub height: u32,
    pub pixels: Vec<u8>,
}

impl Image {
    /// Puts pictures of the same size into rows, with a line between them.
    pub fn grid(columns: usize, pictures: &[Image]) -> Image {
        const LINE: usize = 4;
        let (width, height) = (pictures[0].width as usize, pictures[0].height as usize);
        let rows = pictures.len().div_ceil(columns);
        let (all_width, all_height) = (columns * (width + LINE) - LINE, rows * (height + LINE) - LINE);
        let mut pixels = vec![128; all_width * all_height * 3];
        for (i, picture) in pictures.iter().enumerate() {
            let (left, top) = (i % columns * (width + LINE), i / columns * (height + LINE));
            for (y, row) in picture.pixels.chunks_exact(width * 3).enumerate() {
                let start = ((top + y) * all_width + left) * 3;
                pixels[start..start + row.len()].copy_from_slice(row);
            }
        }
        Image { width: all_width as u32, height: all_height as u32, pixels }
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
