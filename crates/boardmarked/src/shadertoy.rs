//! Turns a shader from Shadertoy into a scene.
//!
//! The daemon already accepts the GLSL dialect of Shadertoy, so the code stays as its author wrote it. What needs work
//! are the passes, the inputs and what a wallpaper does not have: sound, a keyboard, cube maps.

use std::collections::BTreeMap;
use std::fs;
use std::io::Write;
use std::path::{Path, PathBuf};
use std::process::{Command, Stdio};

use serde::{Deserialize, Serialize};
use serde_json::Value as Json;
use toml_edit::{Array, ArrayOfTables, DocumentMut, InlineTable, Item, Table, Value};

use crate::Dirs;
use crate::error::{Error, Result, err};
use crate::image::Image;
use crate::{files, scenes};

/// The license of a shader whose author says nothing: <https://www.shadertoy.com/terms>.
pub const DEFAULT_LICENSE: &str = "CC BY-NC-SA 3.0";

/// The address of a bookmark that copies the shader of the open page to the clipboard. It asks for the shader the way
/// the page itself does, because the page keeps its own copy out of reach. When the browser wants a click inside of
/// the page before it gives access to the clipboard, a button asks for one.
pub fn bookmarklet() -> String {
    let code: String = include_str!("bookmarklet.js").lines().map(|line| format!("{} ", line.trim())).collect();
    let code = code.trim_end().replace('%', "%25").replace(' ', "%20").replace('"', "%22").replace('#', "%23");
    format!("javascript:{code}")
}

#[derive(Debug, Clone, Deserialize)]
pub struct Shader {
    info: Info,
    renderpass: Vec<Pass>,
}

#[derive(Debug, Clone, Default, Deserialize)]
#[serde(default)]
struct Info {
    id: String,
    name: String,
    username: String,
    description: String,
    tags: Vec<String>,
    license: Option<String>,
}

#[derive(Debug, Clone, Deserialize)]
struct Pass {
    #[serde(default, deserialize_with = "nullable")]
    inputs: Vec<Input>,
    #[serde(default, deserialize_with = "nullable")]
    outputs: Vec<Output>,
    code: String,
    #[serde(default)]
    name: String,
    #[serde(default = "image", rename = "type")]
    kind: String,
}

/// The API and the site use different names for the same fields.
#[derive(Debug, Clone, Deserialize)]
struct Input {
    #[serde(default)]
    id: Json,
    #[serde(default, alias = "filepath")]
    src: String,
    #[serde(alias = "type")]
    ctype: String,
    channel: usize,
    #[serde(default)]
    sampler: Sampler,
}

#[derive(Debug, Clone, Deserialize)]
struct Output {
    id: Json,
}

#[derive(Debug, Clone, Default, Deserialize)]
#[serde(default)]
struct Sampler {
    filter: String,
    wrap: String,
    vflip: Json,
}

fn image() -> String {
    "image".into()
}

fn nullable<'de, D: serde::Deserializer<'de>, T: Deserialize<'de>>(from: D) -> std::result::Result<Vec<T>, D::Error> {
    Ok(Option::deserialize(from)?.unwrap_or_default())
}

/// The scene of a shader, and what the user should know about it.
#[derive(Debug, Clone, Serialize)]
pub struct Imported {
    pub id: String,
    pub name: String,
    pub dir: PathBuf,
    /// The scene was there before and nothing changed. The other fields describe it as it is now.
    pub existing: bool,
    /// `None` for GLSL code without a notice: the user may be its author.
    pub license: Option<String>,
    /// What was replaced or left out, and what may look different.
    pub notes: Vec<String>,
}

/// The id in a Shadertoy link, or the text itself when it looks like an id.
pub fn shader_id(text: &str) -> Option<&str> {
    let text = text.trim();
    let id = match text.split_once("shadertoy.com/") {
        Some((_, path)) => path.strip_prefix("view/").or(path.strip_prefix("embed/"))?.split(['?', '#', '/']).next()?,
        None => text,
    };
    (id.len() == 6 && id.bytes().all(|b| b.is_ascii_alphanumeric())).then_some(id)
}

/// Gets a shader through the Shadertoy.com API. It needs the user's key and a shader that is "Public + API".
pub fn fetch(dirs: &Dirs, id: &str) -> Result<Vec<Shader>> {
    let key = match std::env::var("SHADERTOY_KEY") {
        Ok(key) => key,
        Err(_) => fs::read_to_string(&dirs.shadertoy_key).unwrap_or_default(),
    };
    let key = key.trim();
    if key.is_empty() {
        return err!(
            "a Shadertoy link needs an API key (in $SHADERTOY_KEY or {}). Without one, use the bookmark: \
             `boardmarked import --bookmarklet`",
            dirs.shadertoy_key.display()
        );
    }
    if !key.bytes().all(|b| b.is_ascii_alphanumeric()) {
        return err!("the Shadertoy API key can only have letters and digits");
    }
    let answer = download(&format!("/api/v1/shaders/{id}?key={key}")).map_err(|error| {
        Error::new(format!("{error}. Use the bookmark instead: `boardmarked import --bookmarklet`"))
    })?;
    parse(&String::from_utf8_lossy(&answer), None)
}

/// Gets the shaders from what a user gives: a file, a link to a shader, its id, or the JSON or GLSL text itself.
pub fn load(dirs: &Dirs, text: &str, name: Option<&str>) -> Result<Vec<Shader>> {
    let path = Path::new(text.trim());
    if path.is_file() {
        let text = fs::read_to_string(path).map_err(|error| Error::new(format!("{}: {error}", path.display())))?;
        return parse(&text, name.or(path.file_stem().and_then(|stem| stem.to_str())));
    }
    match shader_id(text) {
        Some(id) => fetch(dirs, id),
        None => parse(text, name),
    }
}

/// Reads JSON as the API, the site, its export or the browser extension give it, or the GLSL code of one pass.
pub fn parse(text: &str, name: Option<&str>) -> Result<Vec<Shader>> {
    let text = text.trim_start_matches('\u{feff}').trim();
    if !text.starts_with(['{', '[']) {
        if !text.contains("mainImage") {
            return err!("this is neither a file, a Shadertoy link, JSON from Shadertoy nor GLSL code with mainImage");
        }
        let info = Info { name: name.unwrap_or("Imported shader").into(), ..Info::default() };
        let pass =
            Pass { inputs: Vec::new(), outputs: Vec::new(), code: text.into(), name: "Image".into(), kind: image() };
        return Ok(vec![Shader { info, renderpass: vec![pass] }]);
    }
    let unreadable = |error| Error::new(format!("this JSON is not a shader from Shadertoy: {error}"));
    let mut json: Json = serde_json::from_str(text).map_err(unreadable)?;
    if let Some(error) = json.get("Error").and_then(Json::as_str) {
        return err!("the Shadertoy API answers: {error}. Is the shader \"Public + API\"?");
    }
    for wrapper in ["Shader", "shaders"] {
        if let Some(inner) = json.get_mut(wrapper) {
            json = inner.take();
        }
    }
    let shaders: Vec<Shader> = match json {
        Json::Array(_) => serde_json::from_value(json),
        _ => serde_json::from_value(json).map(|shader| vec![shader]),
    }
    .map_err(unreadable)?;
    if shaders.is_empty() {
        return err!("there is no shader in this JSON; sign in to Shadertoy and copy it again");
    }
    Ok(shaders)
}

/// Downloads a path of shadertoy.com. `curl` does it, so that boardmarked needs no TLS library of its own.
pub fn download(path: &str) -> Result<Vec<u8>> {
    let mut curl = Command::new("curl")
        .args(["--silent", "--show-error", "--fail", "--max-time", "20", "--max-filesize", "50M", "--config", "-"])
        .args(["--user-agent", concat!("boardmarked/", env!("CARGO_PKG_VERSION"))])
        .stdin(Stdio::piped())
        .stdout(Stdio::piped())
        .stderr(Stdio::piped())
        .spawn()
        .map_err(|error| Error::new(format!("cannot start curl ({error}); install curl")))?;
    // Through stdin, because every user of the machine can read the arguments of a process, and the path has the key.
    let config = format!("url = \"https://www.shadertoy.com{path}\"\n");
    curl.stdin.take().expect("piped").write_all(config.as_bytes()).map_err(|error| Error::new(error.to_string()))?;
    let output = curl.wait_with_output().map_err(|error| Error::new(error.to_string()))?;
    let message = String::from_utf8_lossy(&output.stderr);
    match output.status.success() {
        true => Ok(output.stdout),
        false if message.contains("403") => err!("shadertoy.com does not answer programs at the moment (HTTP 403)"),
        false => err!("the download from shadertoy.com failed: {}", message.trim()),
    }
}

/// The scene of the user that an earlier import made from the shader with this id.
pub fn imported(dirs: &Dirs, id: &str) -> Option<Imported> {
    let source = Some(link(id));
    let scene = scenes::list(dirs).scenes.into_iter().find(|scene| scene.user && scene.source == source)?;
    let scenes::Scene { id, name, dir, license, .. } = scene;
    Some(Imported { id, name, dir, existing: true, license, notes: Vec::new() })
}

fn link(id: &str) -> String {
    format!("https://www.shadertoy.com/view/{id}")
}

/// Writes a shader as a scene of the user, unless an earlier import did: the user may have changed that scene.
/// `download` gets the files of the site by their path.
pub fn import(dirs: &Dirs, shader: &Shader, download: impl Fn(&str) -> Result<Vec<u8>>) -> Result<Imported> {
    match shader_id(&shader.info.id).and_then(|id| imported(dirs, id)) {
        Some(imported) => Ok(imported),
        None => replace(dirs, shader, download),
    }
}

/// Like `import`, but writes the scene of an earlier import again and removes everything else in its directory.
pub fn replace(dirs: &Dirs, shader: &Shader, download: impl Fn(&str) -> Result<Vec<u8>>) -> Result<Imported> {
    let mut notes = Vec::new();
    let info = &shader.info;
    let shader_id = shader_id(&info.id);
    let source = shader_id.map(link);
    let common: Vec<_> =
        shader.renderpass.iter().filter(|pass| pass.kind == "common").map(|p| p.code.as_str()).collect();
    let common = common.join("\n");
    let passes = passes(shader, &common, &mut notes)?;

    let mut content = BTreeMap::new();
    let mut tables = ArrayOfTables::new();
    let (mut cubemap, mut volume) = (false, false);
    for (letter, pass) in &passes {
        let (target, file) = match letter {
            Some(letter) => (Some(letter.to_string()), format!("buffer-{letter}.frag")),
            None => (None, "image.frag".to_owned()),
        };
        let mut table = Table::new();
        if let Some(target) = target {
            table["target"] = target.into();
        }
        table["frag"] = file.clone().into();
        if letter.is_some_and(|letter| needs_full_floats(letter, &passes, &common)) {
            table["format"] = "rgba32f".into();
        }
        let mut channels: [Option<Value>; 4] = Default::default();
        for input in used_inputs(pass, &common) {
            cubemap |= input.ctype == "cubemap";
            volume |= input.ctype == "volume";
            let place = match letter {
                Some(letter) => format!("iChannel{} of buffer {letter}", input.channel),
                None => format!("iChannel{} of the image", input.channel),
            };
            let note = |text: String| notes.push(format!("{place}: {text}"));
            channels[input.channel] = channel(input, &passes, &download, &mut content, note);
        }
        if let Some(last) = channels.iter().rposition(Option::is_some) {
            let channels = channels.into_iter().take(last + 1).map(|channel| channel.unwrap_or_else(|| "".into()));
            table["channels"] = Array::from_iter(channels).into();
        }
        content.insert(file, unix_lines(&pass.code).into_bytes());
        tables.push(table);
    }
    let common = format!("{}{}", stand_ins(cubemap, volume), unix_lines(&common));
    if passes.iter().any(|(letter, pass)| letter.is_some_and(|letter| reads(pass, letter, &passes, &common))) {
        notes.push(
            "a buffer feeds itself and moves on once per frame: at 30 fps it runs at half the speed of the site".into(),
        );
    }

    let license = license(shader, &mut notes);
    let mut document = DocumentMut::new();
    let name = if info.name.trim().is_empty() { "Imported shader" } else { &info.name };
    document["name"] = shorten(name, 100).into();
    if let Some(description) = info.description.lines().find(|line| !line.trim().is_empty()) {
        document["description"] = shorten(description, 100).into();
    }
    if !info.username.is_empty() {
        document["author"] = shorten(&info.username, 100).into();
    }
    if let Some(license) = &license {
        document["license"] = license.as_str().into();
    }
    if let Some(source) = &source {
        document["source"] = source.as_str().into();
    }
    if !info.tags.is_empty() {
        document["tags"] = Array::from_iter(info.tags.iter().map(|tag| shorten(tag, 30))).into();
    }
    if !common.trim().is_empty() {
        document["common"] = "common.glsl".into();
        content.insert("common.glsl".into(), common.into_bytes());
    }
    let alone = tables.len() == 1 && !tables.get(0).is_some_and(|pass| pass.contains_key("channels"));
    if alone {
        document["frag"] = "image.frag".into();
    } else {
        document["pass"] = Item::ArrayOfTables(tables);
    }
    content.insert("scene.toml".into(), document.to_string().into_bytes());

    let (id, dir) = match shader_id.and_then(|id| imported(dirs, id)) {
        Some(earlier) => (earlier.id, earlier.dir),
        None => {
            let id = free_id(dirs, &info.name, shader_id);
            (id.clone(), dirs.user_scenes.join(id))
        }
    };
    // `scene.toml` comes last: the scene begins to exist with it, or begins to use the new files.
    let scene = content.remove("scene.toml").expect("written above");
    for (file, content) in &content {
        files::write(&dir.join(file), content)?;
    }
    files::write(&dir.join("scene.toml"), &scene)?;
    for entry in fs::read_dir(&dir).into_iter().flatten().flatten() {
        let name = entry.file_name().to_string_lossy().into_owned();
        if name != "scene.toml" && !content.contains_key(&name) {
            let _ = fs::remove_file(entry.path());
        }
    }
    Ok(Imported { id, name: shorten(name, 100), dir, existing: false, license, notes })
}

/// The passes that reach the screen, in the order in which Shadertoy runs them: the buffers a to d, then the image.
fn passes<'a>(shader: &'a Shader, common: &str, notes: &mut Vec<String>) -> Result<Vec<(Option<char>, &'a Pass)>> {
    let mut all = Vec::new();
    for pass in &shader.renderpass {
        match pass.kind.as_str() {
            "image" => all.push((None, pass)),
            "buffer" => match pass.name.trim().chars().last().map(|c| c.to_ascii_lowercase()) {
                Some(letter @ 'a'..='d') => all.push((Some(letter), pass)),
                _ => return err!("the buffer {:?} is not one of A to D", pass.name),
            },
            "common" => {}
            "sound" => notes.push("the sound pass was left out".into()),
            "cubemap" => notes.push("the pass \"Cubemap A\" was left out, because boardmarked has no cube maps".into()),
            other => notes.push(format!("the pass {:?} of the unknown type {other:?} was left out", pass.name)),
        }
    }
    all.sort_by_key(|(letter, _)| letter.unwrap_or('z'));
    let Some((None, _)) = all.last() else {
        return err!("the shader has no image pass");
    };
    let mut needed = vec![None];
    let mut next = 0;
    while next < needed.len() {
        let (_, pass) = all.iter().find(|(letter, _)| *letter == needed[next]).expect("only existing passes get in");
        for input in used_inputs(pass, common) {
            let buffer = buffer(input, &all);
            if buffer.is_some() && !needed.contains(&buffer) {
                needed.push(buffer);
            }
        }
        next += 1;
    }
    let before = all.len();
    all.retain(|(letter, _)| needed.contains(letter));
    if all.len() < before {
        notes.push("buffers that the image never reads were left out".into());
    }
    Ok(all)
}

fn used_inputs<'a>(pass: &'a Pass, common: &'a str) -> impl Iterator<Item = &'a Input> {
    pass.inputs.iter().filter(move |input| {
        let name = format!("iChannel{}", input.channel);
        input.channel < 4 && [&pass.code, common].iter().any(|code| code.contains(&name))
    })
}

/// The buffer that an input reads.
fn buffer(input: &Input, passes: &[(Option<char>, &Pass)]) -> Option<char> {
    if input.ctype != "buffer" {
        return None;
    }
    let same_id = |pass: &Pass| pass.outputs.iter().any(|output| output.id == input.id);
    let by_id = passes.iter().find(|(letter, pass)| letter.is_some() && same_id(pass)).and_then(|(letter, _)| *letter);
    by_id.or_else(|| {
        let number = input.src.strip_prefix("/media/previz/buffer0")?.chars().next()?;
        let letter = char::from(b'a' + number.to_digit(4)? as u8);
        passes.iter().any(|(other, _)| *other == Some(letter)).then_some(letter)
    })
}

/// Whether `pass` depends on `letter`, directly or through other buffers.
fn reads(pass: &Pass, letter: char, passes: &[(Option<char>, &Pass)], common: &str) -> bool {
    let mut seen = Vec::new();
    let mut open = vec![pass];
    while let Some(pass) = open.pop() {
        for next in used_inputs(pass, common).filter_map(|input| buffer(input, passes)) {
            if next == letter {
                return true;
            }
            if !seen.contains(&next) {
                seen.push(next);
                open.extend(passes.iter().filter(|(other, _)| *other == Some(next)).map(|(_, pass)| *pass));
            }
        }
    }
    false
}

/// Shadertoy always stores 32-bit floats. 16 bits need half the memory and are enough for a picture, but not for
/// numbers that build up over many frames or carry packed bits.
fn needs_full_floats(letter: char, passes: &[(Option<char>, &Pass)], common: &str) -> bool {
    let bits = |code: &str| ["BitsTo", "packSnorm", "packUnorm", "packHalf"].iter().any(|word| code.contains(word));
    let own = passes.iter().find(|(other, _)| *other == Some(letter)).expect("a pass of this shader").1;
    bits(common) || passes.iter().any(|(_, pass)| bits(&pass.code)) || reads(own, letter, passes, common)
}

/// What `channels` in `scene.toml` says about an input. Adds the image file that it needs.
fn channel(
    input: &Input,
    passes: &[(Option<char>, &Pass)],
    download: &impl Fn(&str) -> Result<Vec<u8>>,
    content: &mut BTreeMap<String, Vec<u8>>,
    mut note: impl FnMut(String),
) -> Option<Value> {
    let upright = !matches!(&input.sampler.vflip, Json::Bool(false)) && input.sampler.vflip != "false";
    let (source, default_wrap) = match input.ctype.as_str() {
        "buffer" => (buffer(input, passes)?.to_string(), "clamp"),
        "texture" => match texture(&input.src, upright, download) {
            Ok((file, data)) => {
                content.insert(file.clone(), data);
                (file, "repeat")
            }
            Err(error) => {
                note(format!("noise replaces the texture {} ({error})", input.src));
                (noise(upright, content), "repeat")
            }
        },
        "volume" => {
            note("2D noise replaces the 3D texture; the noise looks alike, but is not the same".into());
            (noise(true, content), "repeat")
        }
        "cubemap" => {
            note("a plain sky replaces the cube map, so reflections look simpler".into());
            return None;
        }
        "keyboard" => {
            note("a wallpaper gets no keys, so no key is ever down".into());
            content.insert("keyboard.png".into(), Image::draw(256, 3, |_, _| [0; 4]).to_png());
            ("keyboard.png".into(), "clamp")
        }
        "music" | "musicstream" | "mic" => {
            note("a still spectrum replaces the sound, so nothing moves with music".into());
            content.insert("sound.png".into(), sound().to_png());
            ("sound.png".into(), "clamp")
        }
        kind => {
            note(format!("a still picture replaces the {kind}"));
            content.insert("picture.png".into(), picture().to_png());
            ("picture.png".into(), "clamp")
        }
    };
    let filter = match input.sampler.filter.as_str() {
        filter @ ("nearest" | "mipmap") => Some(filter),
        _ => None,
    };
    let wrap = match input.sampler.wrap.as_str() {
        wrap @ ("clamp" | "repeat") if wrap != default_wrap => Some(wrap),
        _ => None,
    };
    if filter.is_none() && wrap.is_none() {
        return Some(source.into());
    }
    let mut table = InlineTable::new();
    table.insert("source", source.into());
    for (key, value) in [("filter", filter), ("wrap", wrap)] {
        if let Some(value) = value {
            table.insert(key, value.into());
        }
    }
    Some(table.into())
}

/// Gets a stock texture of the site, turned so that it stands as the shader expects it.
fn texture(src: &str, upright: bool, download: &impl Fn(&str) -> Result<Vec<u8>>) -> Result<(String, Vec<u8>)> {
    let name = src.strip_prefix("/media/a/").unwrap_or_default();
    let (hash, extension) = name.split_once('.').unwrap_or_default();
    // The JSON may come from anywhere, so only what the site itself has for textures gets downloaded.
    if hash.is_empty() || !hash.bytes().all(|b| b.is_ascii_hexdigit()) || !["png", "jpg"].contains(&extension) {
        return err!("not a texture of the site");
    }
    let data = download(src)?;
    let mut image = Image::decode(&data)?;
    let short = &hash[..hash.len().min(12)];
    if upright {
        return Ok((format!("{short}.{extension}"), data));
    }
    image.flip();
    Ok((format!("{short}-flipped.png"), image.to_png()))
}

/// Random colors, built like the noise textures of the site: the green value of a pixel is the red one 37 pixels to
/// the left and 17 above. Many shaders read two slices of 3D noise at once this way.
fn noise(upright: bool, content: &mut BTreeMap<String, Vec<u8>>) -> String {
    let hash = |x: u32, y: u32, seed: u32| {
        let mut n = (x & 255) | (y & 255) << 8 | seed << 16;
        for _ in 0..3 {
            n = (n ^ (n >> 15)).wrapping_mul(0x2c1b_3c6d).wrapping_add(0x9e37_79b9);
        }
        (n >> 24) as u8
    };
    let mut image = Image::draw(256, 256, |x, y| {
        let (back_x, back_y) = (x.wrapping_sub(37), y + 17);
        [hash(x, y, 1), hash(back_x, back_y, 1), hash(x, y, 2), hash(back_x, back_y, 2)]
    });
    let file = if upright { "noise.png" } else { "noise-flipped.png" };
    if !upright {
        image.flip();
    }
    content.insert(file.into(), image.to_png());
    file.into()
}

/// The two rows that Shadertoy gives for sound: loudness by frequency, and the wave.
fn sound() -> Image {
    Image::draw(512, 2, |x, y| {
        let x = x as f32 / 512.0;
        let value = match y {
            0 => 0.85 * (-3.0 * x).exp() * (0.8 + 0.2 * (x * 90.0).sin()),
            _ => 0.5 + 0.12 * (x * 40.0).sin() * (x * 7.0).cos(),
        };
        [(value * 255.0) as u8, 0, 0, 255]
    })
}

fn picture() -> Image {
    Image::draw(256, 144, |x, y| {
        let (x, y) = (x as f32 / 256.0, y as f32 / 144.0);
        let wave = |phase: f32| 128.0 + 90.0 * (5.0 * x + 3.0 * (4.0 * y + phase).sin() + phase).sin();
        [wave(0.0) as u8, wave(1.0) as u8, wave(2.0) as u8, 255]
    })
}

/// GLSL that answers a lookup with a 3D coordinate, which the daemon has no textures for.
fn stand_ins(cubemap: bool, volume: bool) -> String {
    let lookup = match (cubemap, volume) {
        (false, false) => return String::new(),
        (true, false) => "standin_sky(p)",
        (false, true) => "standin_volume(s, p)",
        // Only the noise texture of a volume has this size: a cube map has no image at all.
        (true, true) => "textureSize(s, 0).x == 256 ? standin_volume(s, p) : standin_sky(p)",
    };
    format!(
        r#"// Added by the import: replacements for cube maps and 3D textures.
vec4 standin_sky(vec3 d) {{
    d = normalize(d);
    vec3 c = mix(vec3(0.10, 0.11, 0.14), vec3(0.45, 0.55, 0.70), smoothstep(-0.4, 0.8, d.y));
    return vec4(c + vec3(1.0, 0.9, 0.7) * pow(max(dot(d, vec3(0.5, 0.6, 0.62)), 0.0), 24.0), 1.0);
}}
vec4 standin_volume(sampler2D s, vec3 p) {{
    p = 32.0 * p - 0.5;
    float slice = floor(p.z);
    vec2 at = p.xy + 0.5 + vec2(37.0, 239.0) * slice;
    return mix(textureLod(s, at / 256.0, 0.0), textureLod(s, (at + vec2(37.0, 239.0)) / 256.0, 0.0), p.z - slice);
}}
vec4 standin_texture(sampler2D s, vec2 p) {{ return texture(s, p); }}
vec4 standin_texture(sampler2D s, vec2 p, float bias) {{ return texture(s, p, bias); }}
vec4 standin_texture(sampler2D s, vec3 p) {{ return {lookup}; }}
vec4 standin_texture(sampler2D s, vec3 p, float bias) {{ return {lookup}; }}
vec4 standin_lod(sampler2D s, vec2 p, float lod) {{ return textureLod(s, p, lod); }}
vec4 standin_lod(sampler2D s, vec3 p, float lod) {{ return {lookup}; }}
#define texture standin_texture
#define textureLod standin_lod
#define samplerCube sampler2D
#define sampler3D sampler2D

"#
    )
}

fn unix_lines(code: &str) -> String {
    let mut code = code.replace("\r\n", "\n").replace('\r', "\n").replace('\u{a0}', " ");
    if !code.is_empty() && !code.ends_with('\n') {
        code.push('\n');
    }
    code
}

/// The license that the site or a comment in the code names.
fn license(shader: &Shader, notes: &mut Vec<String>) -> Option<String> {
    if let Some(license) = shader.info.license.as_deref().map(str::trim).filter(|license| !license.is_empty()) {
        return Some(shorten(license, 100));
    }
    let comments: String = shader.renderpass.iter().map(|pass| comments(&pass.code)).collect();
    let words = comments.to_lowercase().split_whitespace().collect::<Vec<_>>().join(" ");
    let known = [
        ("mit license", "MIT"),
        ("license: mit", "MIT"),
        ("licensed under mit", "MIT"),
        ("spdx-license-identifier: mit", "MIT"),
        ("permission is hereby granted, free of charge", "MIT"),
        ("cc0", "CC0-1.0"),
        ("creative commons zero", "CC0-1.0"),
        ("public domain", "public domain"),
        ("unlicense", "Unlicense"),
        ("wtfpl", "WTFPL"),
        ("apache license", "Apache-2.0"),
        ("bsd 3-clause", "BSD-3-Clause"),
        ("bsd 2-clause", "BSD-2-Clause"),
    ];
    if let Some((_, license)) = known.iter().find(|(notice, _)| words.contains(notice)) {
        return Some((*license).to_owned());
    }
    if let Some(license) = creative_commons(&words) {
        return Some(license);
    }
    if ["license", "licence", "all rights reserved"].iter().any(|word| words.contains(word)) {
        notes.push(
            "the code has a license notice that the import does not know; read it before you share the scene".into(),
        );
        return Some("see the notice in the code".into());
    }
    // Only a shader of the site has an id, and only there the terms of the site apply.
    (!shader.info.id.is_empty()).then(|| DEFAULT_LICENSE.into())
}

/// `CC BY-NC-SA 4.0` from "creative commons attribution-noncommercial-sharealike 4.0 international" and the like.
fn creative_commons(words: &str) -> Option<String> {
    let start = ["creative commons", "cc by", "cc-by"].iter().filter_map(|name| words.find(name)).min()?;
    let notice: String = words[start..].chars().take(120).collect();
    let short = notice.starts_with("cc");
    let has = |long: &str, abbreviation: &str| match short {
        true => notice.split([' ', ',', ';', '(', ')']).take(3).any(|word| word.split('-').any(|p| p == abbreviation)),
        false => notice.replace(['-', ' '], "").contains(long),
    };
    let mut license = "CC BY".to_owned();
    for (long, abbreviation, suffix) in
        [("noncommercial", "nc", "-NC"), ("sharealike", "sa", "-SA"), ("noderiv", "nd", "-ND")]
    {
        if has(long, abbreviation) {
            license.push_str(suffix);
        }
    }
    let version = ["4.0", "3.0", "2.5", "2.0"].into_iter().filter_map(|v| Some((notice.find(v)?, v))).min();
    Some(version.map(|(_, version)| format!("{license} {version}")).unwrap_or(license))
}

fn comments(code: &str) -> String {
    let mut found = String::new();
    let mut rest = code;
    while let Some(start) = rest.find("//").into_iter().chain(rest.find("/*")).min() {
        let end = if rest[start..].starts_with("//") { "\n" } else { "*/" };
        let body = &rest[start + 2..];
        let length = body.find(end).unwrap_or(body.len());
        found.push_str(body[..length].trim_start_matches(['/', '*']));
        found.push('\n');
        rest = body.get(length + end.len()..).unwrap_or_default();
    }
    found
}

/// One line of text for `scene.toml`. It gets printed later, so it may not control a terminal.
fn shorten(text: &str, max: usize) -> String {
    let text: String = text.trim().chars().filter(|c| !c.is_control()).collect();
    match text.char_indices().nth(max) {
        Some((end, _)) => format!("{}…", text[..end].trim_end()),
        None => text,
    }
}

/// An id from the name. An earlier import of the same shader is replaced, another scene is not.
fn free_id(dirs: &Dirs, name: &str, shader_id: Option<&str>) -> String {
    let id = scene_id(name).or_else(|| scene_id(shader_id?)).unwrap_or_else(|| "shader".into());
    let taken = |id: &str| [&dirs.user_scenes, &dirs.system_scenes].iter().any(|root| root.join(id).exists());
    let numbered = (2..).map(|n| format!("{id}-{n}"));
    std::iter::once(id.clone()).chain(numbered).find(|id| !taken(id)).expect("numbers do not end")
}

/// Makes `creation-by-silexars` from `Creation by Silexars`.
pub fn scene_id(name: &str) -> Option<String> {
    let words = name.split(|c: char| !c.is_ascii_alphanumeric()).filter(|word| !word.is_empty());
    let mut id = words.collect::<Vec<_>>().join("-").to_ascii_lowercase();
    id.truncate(40);
    let id = id.trim_end_matches('-').to_owned();
    (!id.is_empty()).then_some(id)
}
