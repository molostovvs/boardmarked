mod common;

use std::os::unix::fs::symlink;

use boardmarked::scenes::{self, ParamKind, ParamValue};
use common::Home;

#[test]
fn a_scene_of_the_user_comes_before_a_built_in_one() {
    let home = Home::new("user_scene");
    home.write("user/orbits/scene.toml", "name = \"Mine\"\nfrag = \"image.frag\"\n");
    home.write("user/broken/scene.toml", "name = \"Broken\"\ntags = 3\n");
    home.write("user/Not-an-id/scene.toml", "name = \"x\"\n");
    let list = scenes::list(&home.dirs);
    let scenes: Vec<_> = list.scenes.iter().map(|s| (s.id.as_str(), s.name.as_str(), s.user)).collect();
    assert_eq!(scenes, [("orbits", "Mine", true), ("terrain", "Terrain", false)]);
    assert_eq!(list.broken.len(), 1);
    assert!(list.broken[0].error.contains("scene.toml, line 2: "), "{}", list.broken[0].error);
}

#[test]
fn parameters_keep_the_order_of_the_file() {
    let home = Home::new("parameters");
    let orbits = scenes::find(&home.dirs, "orbits").unwrap();
    let names: Vec<_> = orbits.params.iter().map(|p| p.name.as_str()).collect();
    assert_eq!(names, ["color", "count", "a"]);
    assert_eq!(orbits.params[0].label.as_deref(), Some("Line color"));
    assert_eq!((orbits.params[1].kind, orbits.params[1].max), (ParamKind::Int, Some(64.0)));
    assert_eq!(orbits.params[2].default, ParamValue::Float(0.5));
    let light = orbits.params.iter().map(|param| param.light.clone()).collect::<Vec<_>>();
    assert_eq!(light, [Some(ParamValue::Color("#2e4a8f".into())), None, None]);
    assert_eq!((orbits.fps, orbits.scale), (Some(24.0), 0.5));
}

#[test]
fn a_scene_can_be_named_by_its_directory() {
    let home = Home::new("by_path");
    home.write("elsewhere/pulse/scene.toml", "frag = \"image.frag\"\n");
    let path = home.root.join("elsewhere/pulse");
    let scene = scenes::find(&home.dirs, path.to_str().unwrap()).unwrap();
    assert_eq!((scene.id.as_str(), scene.name.as_str(), scene.user), ("pulse", "pulse", false));
    let error = scenes::find(&home.dirs, home.root.to_str().unwrap()).unwrap_err().to_string();
    assert!(error.contains("no scene.toml"), "{error}");
}

#[test]
fn a_name_cannot_leave_the_scene_directories() {
    let home = Home::new("traversal");
    for name in ["../system/orbits", "..", ".", "", "orbits/../orbits", "Orbits"] {
        let error = scenes::find(&home.dirs, name).unwrap_err().to_string();
        assert!(error.contains("not a scene id"), "{name:?}: {error}");
    }
}

#[test]
fn a_new_scene_is_the_smallest_one() {
    let home = Home::new("create");
    let scene = scenes::create(&home.dirs, "slow-pulse", None).unwrap();
    assert_eq!((scene.name.as_str(), scene.user), ("Slow pulse", true));
    assert!(home.read("user/slow-pulse/image.frag").contains("mainImage"));
    for taken in ["slow-pulse", "orbits"] {
        assert!(scenes::create(&home.dirs, taken, None).unwrap_err().to_string().contains("already"));
    }
    assert!(scenes::create(&home.dirs, "../x", None).unwrap_err().to_string().contains("not a scene id"));
}

#[test]
fn scene_files_stay_in_their_directory() {
    let home = Home::new("write_files");
    scenes::create(&home.dirs, "pulse", None).unwrap();
    let write = |id: &str, file: &str| scenes::write_files(&home.dirs, id, &[(file, "x")]).map_err(|e| e.to_string());
    for file in ["../x.frag", "/tmp/x.frag", "a/x.frag", "..", ".frag", ".hidden.frag", "x.sh", "x.frag\n", ""] {
        assert!(write("pulse", file).unwrap_err().contains("not a file of a scene"), "{file:?}");
    }
    for id in ["../pulse", "..", "/tmp", ""] {
        assert!(write(id, "x.frag").unwrap_err().contains("not a scene id"), "{id:?}");
    }
    assert!(write("other", "image.frag").unwrap_err().contains("needs a scene.toml"));
    assert!(write("orbits", "scene.toml").unwrap_err().contains("under a new id"));

    home.write("outside/x.frag", "old");
    symlink("../../outside/x.frag", home.root.join("user/pulse/x.frag")).unwrap();
    symlink("../outside", home.root.join("user/linked")).unwrap();
    assert!(write("pulse", "x.frag").unwrap_err().contains("is a link"));
    assert!(write("linked", "x.frag").unwrap_err().contains("is a link"));
    assert_eq!(home.read("outside/x.frag"), "old");

    write("pulse", "extra.glsl").unwrap();
    assert_eq!(home.read("user/pulse/extra.glsl"), "x");
}

#[test]
fn a_new_scene_never_replaces_files_of_the_user() {
    let home = Home::new("create_over_broken");
    home.write("user/half/scene.toml", "name = \n");
    home.write("user/bare/image.frag", "work of hours");
    symlink("/nonexistent", home.root.join("user/dangling")).unwrap();
    for id in ["half", "bare", "dangling"] {
        let error = scenes::create(&home.dirs, id, None).unwrap_err().to_string();
        assert!(error.contains("already"), "{id}: {error}");
    }
    assert_eq!(home.read("user/half/scene.toml"), "name = \n");
    assert_eq!(home.read("user/bare/image.frag"), "work of hours");
}

#[test]
fn a_new_scene_can_start_as_a_copy_of_another() {
    let home = Home::new("create_from");
    home.write("system/orbits/image.frag", "old");
    home.write("system/orbits/parts/noise.glsl", "deep");
    home.write("system/orbits/shaders.bin", "compiled");
    let orbits = scenes::find(&home.dirs, "orbits").unwrap();
    let copy = scenes::create(&home.dirs, "my-orbits", Some(&orbits)).unwrap();
    assert_eq!((copy.name.as_str(), copy.user, copy.params.len()), ("My orbits", true, orbits.params.len()));
    let original = home.read("system/orbits/scene.toml");
    assert_eq!(home.read("user/my-orbits/scene.toml"), original.replace("\"Orbits\"", "\"My orbits\""));
    assert_eq!(home.read("user/my-orbits/parts/noise.glsl"), "deep");
    assert!(!copy.dir.join("shaders.bin").exists());
}

#[test]
fn a_copy_of_a_scene_takes_no_file_from_outside_of_it() {
    let home = Home::new("create_from_links");
    home.write("secret", "key");
    home.write("user/unpacked/scene.toml", "frag = \"image.frag\"\n");
    home.write("user/unpacked/image.frag", "shader");
    symlink("image.frag", home.root.join("user/unpacked/same.frag")).unwrap();
    let unpacked = scenes::find(&home.dirs, "unpacked").unwrap();
    scenes::create(&home.dirs, "good-copy", Some(&unpacked)).unwrap();
    assert_eq!(home.read("user/good-copy/same.frag"), "shader");

    symlink("../../secret", home.root.join("user/unpacked/notes.txt")).unwrap();
    let error = scenes::create(&home.dirs, "bad-copy", Some(&unpacked)).unwrap_err().to_string();
    assert!(error.contains("notes.txt is a link to a file outside of the scene"), "{error}");
    assert!(!home.root.join("user/bad-copy").exists());
}

#[test]
fn a_scene_toml_that_never_ends_is_an_error() {
    let home = Home::new("special_files");
    for (id, target) in [("endless", "/dev/zero"), ("terminal", "/dev/tty")] {
        std::fs::create_dir_all(home.root.join("user").join(id)).unwrap();
        symlink(target, home.root.join("user").join(id).join("scene.toml")).unwrap();
    }
    home.write("user/huge/scene.toml", &"#".repeat((1 << 20) + 1));
    let broken = scenes::list(&home.dirs).broken;
    let errors: Vec<_> = broken.iter().map(|broken| broken.error.rsplit(": ").next().unwrap()).collect();
    assert_eq!(errors, ["not a regular file", "the file is larger than 1 MiB", "not a regular file"]);
}

#[test]
fn a_description_outside_of_the_limits_of_the_document_is_an_error() {
    let home = Home::new("limits");
    let many: String = (0..17).map(|i| format!("[params.p{i}]\ntype = \"bool\"\ndefault = true\n")).collect();
    let name = "a".repeat(32);
    for (toml, word) in [
        ("fps = 241", "fps: use a number from 0 to 240"),
        ("scale = 0.05", "scale: use a number from 0.1 to 1"),
        (&many, "more than 16 parameters"),
        (&format!("[params.{name}]\ntype = \"bool\"\ndefault = true"), "at most 31"),
        ("[params.Tone]\ntype = \"bool\"\ndefault = true", "lowercase"),
        ("[params.a]\ntype = \"color\"\ndefault = \"#ffffff\"\nmin = 1", "only a number has min and max"),
        ("[params.a]\ntype = \"int\"\ndefault = 1\nmin = 3\nmax = 2", "max is not below min"),
        ("[params.a]\ntype = \"int\"\ndefault = 1\nmax = 16777217", "from -16777216 to 16777216"),
        ("[params.a]\ntype = \"int\"\ndefault = 1\nmax = 9\nlight = 10", "a.light: use a whole number"),
        ("[params.a]\ntype = \"bool\"\ndefault = true\nlihgt = false", "lihgt"),
    ] {
        home.write("user/wrong/scene.toml", &format!("frag = \"image.frag\"\n{toml}\n"));
        let error = scenes::find(&home.dirs, "wrong").unwrap_err().to_string();
        assert!(error.contains(word), "{toml}: {error}");
    }
}
