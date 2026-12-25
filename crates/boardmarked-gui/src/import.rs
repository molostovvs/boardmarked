//! From a link, a file or a text to a scene that is measured.

use std::env;

use boardmarked::{Dirs, Error, Result, ipc, render, scenes, shadertoy};

use crate::app::Import;
use crate::disk::Disk;

pub fn import(dirs: &Dirs, text: &str, mut step: impl FnMut(&'static str)) -> Result<(Import, Disk)> {
    let copied = copied_file(text);
    let text = copied.as_deref().unwrap_or(text);
    let is_link = shadertoy::shader_id(text).is_some();
    if is_link && env::var_os("SHADERTOY_KEY").is_none() && !dirs.shadertoy_key.exists() {
        return Err(Error::new(format!(
            "Shadertoy gives a shader for a link only with an API key, in {}. Without a key, use the bookmark: see Import.",
            dirs.shadertoy_key.display()
        )));
    }
    if is_link {
        step("Getting the shader from shadertoy.com");
    }
    let shaders = shadertoy::load(dirs, text, None)?;
    step("Getting its images");
    let mut imported = Vec::new();
    for shader in &shaders {
        imported.push(shadertoy::import(dirs, shader, shadertoy::download)?);
    }
    let first = imported.first().ok_or_else(|| Error::new("There is no shader in this text."))?;
    step("Compiling and measuring");
    let status = ipc::request(dirs, "status").ok();
    let screen = status.and_then(|status| status.outputs.first().map(|output| (output.width, output.height)));
    let scene = scenes::find(dirs, &first.id)?;
    let mut notes = first.notes.clone();
    if imported.len() > 1 {
        notes.insert(0, format!("{} more shaders came with it.", imported.len() - 1));
    }
    let (errors, gpu_ms) = match render::tune(&scene, screen) {
        Ok(check) => {
            notes.extend(check.warnings);
            (check.errors.iter().map(ToString::to_string).collect(), check.gpu_ms)
        }
        Err(error) => {
            notes.push(format!("Not measured: {error}"));
            (Vec::new(), None)
        }
    };
    let import = Import {
        id: first.id.clone(),
        name: first.name.clone(),
        license: first.license.clone(),
        notes,
        errors,
        gpu_ms,
    };
    Ok((import, Disk::read(dirs)))
}

/// The path of a file that was copied in a file manager, which gives it as a `file://` address.
fn copied_file(text: &str) -> Option<String> {
    let encoded = text.trim().lines().next()?.strip_prefix("file://")?.as_bytes();
    let mut path = Vec::new();
    let mut at = 0;
    while at < encoded.len() {
        let code = encoded.get(at + 1..at + 3).and_then(|code| u8::from_str_radix(str::from_utf8(code).ok()?, 16).ok());
        match code {
            Some(byte) if encoded[at] == b'%' => {
                path.push(byte);
                at += 3;
            }
            _ => {
                path.push(encoded[at]);
                at += 1;
            }
        }
    }
    String::from_utf8(path).ok()
}

#[cfg(test)]
mod tests {
    use super::copied_file;

    #[test]
    fn a_file_copied_in_a_file_manager_is_a_path() {
        assert_eq!(copied_file("file:///tmp/my%20%D1%88.glsl\r\n").as_deref(), Some("/tmp/my ш.glsl"));
        assert_eq!(copied_file("file:///tmp/100%").as_deref(), Some("/tmp/100%"));
        assert_eq!(copied_file("void mainImage"), None);
    }
}
