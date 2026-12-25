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
    let scene = scenes::create(&home.dirs, "slow-pulse").unwrap();
    assert_eq!((scene.name.as_str(), scene.user), ("Slow pulse", true));
    assert!(home.read("user/slow-pulse/image.frag").contains("mainImage"));
    for taken in ["slow-pulse", "orbits"] {
        assert!(scenes::create(&home.dirs, taken).unwrap_err().to_string().contains("already"));
    }
    assert!(scenes::create(&home.dirs, "../x").unwrap_err().to_string().contains("not a scene id"));
}

#[test]
fn scene_files_stay_in_their_directory() {
    let home = Home::new("write_files");
    scenes::create(&home.dirs, "pulse").unwrap();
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
