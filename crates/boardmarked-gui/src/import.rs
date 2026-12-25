//! From a link, a file or a text to a scene that is measured.

use std::env;

use boardmarked::{Dirs, Error, Result, ipc, render, scenes, shadertoy};

use crate::app::Import;
use crate::disk::Disk;

pub fn import(dirs: &Dirs, text: &str, mut step: impl FnMut(&'static str)) -> Result<Import> {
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
    Ok(Import {
        id: first.id.clone(),
        name: first.name.clone(),
        license: first.license.clone(),
        notes,
        errors,
        gpu_ms,
        disk: Disk::read(dirs),
    })
}
