mod common;

use std::cell::RefCell;
use std::fs;

use boardmarked::shadertoy::{self, Imported};
use boardmarked::{Error, Result, scenes};
use common::Home;

fn sample(name: &str) -> String {
    fs::read_to_string(format!("{}/tests/shaders/{name}.json", env!("CARGO_MANIFEST_DIR"))).unwrap()
}

fn offline(_: &str) -> Result<Vec<u8>> {
    Err(Error::new("no network"))
}

fn import(home: &Home, text: &str) -> Imported {
    let shaders = shadertoy::parse(text, None).unwrap();
    shadertoy::import(&home.dirs, &shaders[0], offline).unwrap()
}

/// A PNG file of one column whose rows have these gray values, the first one at the top.
fn png(rows: &[u8]) -> Vec<u8> {
    let mut data = Vec::new();
    let mut encoder = png::Encoder::new(&mut data, 1, rows.len() as u32);
    encoder.set_color(png::ColorType::Grayscale);
    encoder.write_header().unwrap().write_image_data(rows).unwrap();
    data
}

fn pixels(data: &[u8]) -> Vec<u8> {
    let mut reader = png::Decoder::new(std::io::Cursor::new(data)).read_info().unwrap();
    let mut pixels = vec![0; reader.output_buffer_size().unwrap()];
    reader.next_frame(&mut pixels).unwrap();
    pixels
}

#[test]
fn one_pass_becomes_the_smallest_scene() {
    let home = Home::new("import_one_pass");
    let imported = import(&home, &sample("rings"));
    assert_eq!(
        (imported.id.as_str(), imported.license.as_deref(), imported.notes.len()),
        ("rings-things", Some("MIT"), 0)
    );
    assert_eq!(
        home.read("user/rings-things/scene.toml"),
        r#"name = "Rings & Things!"
description = "Five rings."
author = "boardmarked"
license = "MIT"
source = "https://www.shadertoy.com/view/tSt001"
tags = ["rings", "2d"]
frag = "image.frag"
"#
    );
    let code = home.read("user/rings-things/image.frag");
    assert!(code.starts_with("// Written for the tests") && !code.contains('\r'));
    assert!(scenes::find(&home.dirs, "rings-things").unwrap().user);
}

#[test]
fn buffers_keep_their_order_and_feedback() {
    let home = Home::new("import_buffers");
    let imported = import(&home, &sample("ink"));
    assert_eq!(imported.license.unwrap(), "CC BY-NC-SA 3.0");
    assert_eq!(
        home.read("user/ink/scene.toml"),
        r#"name = "Ink"
author = "boardmarked"
license = "CC BY-NC-SA 3.0"
source = "https://www.shadertoy.com/view/tSt002"
tags = ["feedback"]
common = "common.glsl"

[[pass]]
target = "a"
frag = "buffer-a.frag"
format = "rgba32f"
channels = ["b"]

[[pass]]
target = "b"
frag = "buffer-b.frag"
format = "rgba32f"
channels = ["a"]

[[pass]]
frag = "image.frag"
channels = ["a"]
"#
    );
    assert!(!home.root.join("user/ink/buffer-c.frag").exists());
    assert!(imported.notes.iter().any(|note| note.contains("never reads")));
    assert!(imported.notes.iter().any(|note| note.contains("feeds itself")));
}

#[test]
fn inputs_that_a_wallpaper_does_not_have_get_stand_ins_and_notes() {
    let home = Home::new("import_inputs");
    let imported = import(&home, &sample("inputs"));
    assert_eq!(imported.license.unwrap(), "CC BY 4.0");
    let scene = home.read("user/inputs/scene.toml");
    let passes = r#"
[[pass]]
target = "a"
frag = "buffer-a.frag"
channels = ["sound.png", { source = "keyboard.png", filter = "nearest" }]

[[pass]]
frag = "image.frag"
channels = [{ source = "noise-flipped.png", filter = "mipmap" }, "a", "", { source = "noise.png", filter = "mipmap" }]
"#;
    assert!(scene.ends_with(passes), "{scene}");
    for file in ["sound.png", "keyboard.png", "noise.png", "noise-flipped.png"] {
        assert!(home.root.join("user/inputs").join(file).exists(), "{file}");
    }
    for word in ["cube map", "3D texture", "no keys", "spectrum", "no network", "sound pass", "Cubemap A"] {
        assert!(imported.notes.iter().any(|note| note.contains(word)), "{word}: {:?}", imported.notes);
    }
    let common = home.read("user/inputs/common.glsl");
    assert!(common.contains("#define samplerCube sampler2D") && !common.contains("mainSound"));
}

#[test]
fn the_noise_continues_from_the_green_to_the_red_channel() {
    let home = Home::new("import_noise");
    import(&home, &sample("inputs"));
    let data = pixels(&fs::read(home.root.join("user/inputs/noise.png")).unwrap());
    let at = |x: usize, y: usize, channel: usize| data[((255 - y) * 256 + x) * 4 + channel];
    for (x, y) in [(0, 0), (100, 7), (200, 200)] {
        assert_eq!(at(x, y, 0), at((x + 37) % 256, (y + 239) % 256, 1));
    }
}

#[test]
fn textures_come_from_the_site_and_stand_as_the_shader_expects() {
    let home = Home::new("import_textures");
    let asked = RefCell::new(Vec::new());
    let shader = &shadertoy::parse(&sample("inputs"), None).unwrap()[0];
    let imported = shadertoy::import(&home.dirs, shader, |path| {
        asked.borrow_mut().push(path.to_owned());
        Ok(png(&[10, 20, 30]))
    });
    imported.unwrap();
    let path = "/media/a/f735bee5b64ef98879dc618b016ecf7939a5756040c2cde21ccb15e69a6e1cfb.png";
    assert_eq!(*asked.borrow(), [path]);
    let flipped = fs::read(home.root.join("user/inputs/f735bee5b64e-flipped.png")).unwrap();
    assert_eq!(pixels(&flipped), [30, 20, 10]);
}

#[test]
fn only_textures_of_the_site_are_downloaded() {
    for src in ["https://example.com/x.png", "/media/a/../../signin.png", "/media/a/abc.svg", "/media/a/abc.png?x"] {
        let home = Home::new("import_foreign");
        let text = sample("inputs")
            .replace("/media/a/f735bee5b64ef98879dc618b016ecf7939a5756040c2cde21ccb15e69a6e1cfb.png", src);
        let shader = &shadertoy::parse(&text, None).unwrap()[0];
        let imported = shadertoy::import(&home.dirs, shader, |path| panic!("asked for {path}")).unwrap();
        assert!(imported.notes.iter().any(|note| note.contains("not a texture of the site")));
    }
}

#[test]
fn the_same_shader_again_keeps_the_changes_of_the_user() {
    let home = Home::new("import_again");
    assert!(!import(&home, &sample("ink")).existing);
    let changed = home.read("user/ink/scene.toml").replace("CC BY-NC-SA 3.0", "asked the author");
    home.write("user/ink/scene.toml", &changed);
    home.write("user/ink/image.frag", "// mine");
    // The author may have renamed the shader since.
    let again = import(&home, &sample("ink").replace("\"Ink\"", "\"Ink II\""));
    assert_eq!((again.id.as_str(), again.existing, again.license.as_deref()), ("ink", true, Some("asked the author")));
    assert_eq!(home.read("user/ink/scene.toml"), changed);
    assert_eq!(home.read("user/ink/image.frag"), "// mine");
    assert_eq!(shadertoy::imported(&home.dirs, "tSt002").unwrap().id, "ink");
    assert!(shadertoy::imported(&home.dirs, "tSt003").is_none());

    let shaders = shadertoy::parse(&sample("ink"), None).unwrap();
    home.write("user/ink/old.png", "");
    let replaced = shadertoy::replace(&home.dirs, &shaders[0], offline).unwrap();
    assert_eq!((replaced.id.as_str(), replaced.existing), ("ink", false));
    assert!(home.read("user/ink/image.frag").contains("mainImage"));
    assert!(!home.root.join("user/ink/old.png").exists());
}

#[test]
fn another_shader_with_the_same_name_gets_a_scene_of_its_own() {
    let home = Home::new("import_names");
    assert_eq!(import(&home, &sample("ink")).id, "ink");
    assert_eq!(import(&home, &sample("ink").replace("tSt002", "tSt009")).id, "ink-2");
    let glsl = "void mainImage(out vec4 c, in vec2 p) { c = vec4(1); }";
    let named = |name| {
        let shaders = shadertoy::parse(glsl, Some(name)).unwrap();
        shadertoy::import(&home.dirs, &shaders[0], offline).unwrap().id
    };
    assert_eq!((named("Terrain"), named("../../x"), named("流体")), ("terrain-2".into(), "x".into(), "shader".into()));
}

#[test]
fn a_license_notice_in_a_comment_counts() {
    let license = |comment: &str| {
        let home = Home::new("import_license");
        import(&home, &format!("{comment}\nvoid mainImage(out vec4 c, in vec2 p) {{ float mit_license; }}")).license
    };
    let some = |text: &str| Some(text.to_owned());
    assert_eq!(license("// The MIT License"), some("MIT"));
    assert_eq!(
        license("/* License Creative Commons Attribution-NonCommercial-ShareAlike 3.0 Unported License. */"),
        some("CC BY-NC-SA 3.0")
    );
    assert_eq!(license("// License: CC BY-SA 4.0, see the site"), some("CC BY-SA 4.0"));
    assert_eq!(license("// license: CC0"), some("CC0-1.0"));
    assert_eq!(license("// My own license: ask me"), some("see the notice in the code"));
    assert_eq!(license("// hello"), None);
}

#[test]
fn text_from_a_shader_cannot_control_the_terminal() {
    let home = Home::new("import_escape");
    let text = sample("rings").replace("Five rings.", "Five \\u001b[31mrings.");
    import(&home, &text);
    let scene = scenes::find(&home.dirs, "rings-things").unwrap();
    assert_eq!(scene.description.unwrap(), "Five [31mrings.");
}

#[test]
fn links_ids_and_unusable_text() {
    for link in ["https://www.shadertoy.com/view/XsXXDn", "shadertoy.com/embed/XsXXDn?gui=true", " XsXXDn\n"] {
        assert_eq!(shadertoy::shader_id(link), Some("XsXXDn"));
    }
    assert_eq!(shadertoy::shader_id("https://www.shadertoy.com/browse"), None);
    assert_eq!(shadertoy::shader_id("shader.json"), None);
    let error = |text| shadertoy::parse(text, None).unwrap_err().to_string();
    assert!(error("hello").contains("mainImage"));
    assert!(error("[]").contains("sign in"));
    assert!(error(r#"{"Error": "Shader not found"}"#).contains("Public + API"));
    assert!(error(r#"{"info": {}}"#).contains("not a shader"));
}
