use std::fs;
use std::path::{Path, PathBuf};

use boardmarked::Dirs;

/// A home directory of its own for one test, with the scenes `terrain` and `orbits`.
pub struct Home {
    pub root: PathBuf,
    pub dirs: Dirs,
}

impl Home {
    pub fn new(test: &str) -> Self {
        let root = Path::new(env!("CARGO_TARGET_TMPDIR")).join(test);
        let _ = fs::remove_dir_all(&root);
        let dirs = Dirs {
            config: root.join("config/config.toml"),
            user_scenes: root.join("user"),
            system_scenes: root.join("system"),
            socket: root.join("socket"),
            shadertoy_key: root.join("shadertoy-key"),
        };
        let home = Home { root, dirs };
        home.write("system/terrain/scene.toml", "name = \"Terrain\"\nengine = \"terrain\"\n");
        home.write(
            "system/orbits/scene.toml",
            r##"name = "Orbits"
fps = 24
scale = 0.5
frag = "image.frag"
[params.color]
type = "color"
default = "#7aa2f7"
label = "Line color"
[params.count]
type = "int"
default = 12
min = 1
max = 64
[params.a]
type = "float"
default = 0.5
"##,
        );
        home
    }

    pub fn write(&self, path: &str, content: &str) {
        let path = self.root.join(path);
        fs::create_dir_all(path.parent().unwrap()).unwrap();
        fs::write(path, content).unwrap();
    }

    #[allow(dead_code)]
    pub fn read(&self, path: &str) -> String {
        fs::read_to_string(self.root.join(path)).unwrap()
    }
}

impl Drop for Home {
    fn drop(&mut self) {
        let _ = fs::remove_dir_all(&self.root);
    }
}
