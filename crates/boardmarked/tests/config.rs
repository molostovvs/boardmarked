mod common;

use std::fs;
use std::os::unix::fs::{PermissionsExt, symlink};

use boardmarked::config::{Pause, Selection};
use boardmarked::scenes::ParamValue;
use boardmarked::{Config, Theme, scenes};
use common::Home;

const FILE: &str = r##"# My wallpaper
scene = "terrain"      # the calm one
every = "1h"

# Slow, for the eyes
[scenes.orbits]
speed = 0.5            # half

[scenes.orbits.params]
color = "#ffffff"

[outputs.DP-1]
fps = 60
"##;

fn edit(home: &Home, change: impl FnOnce(&mut Config)) -> String {
    Config::change(&home.dirs, |config| {
        change(config);
        Ok(())
    })
    .unwrap();
    home.read("config/config.toml")
}

fn refusal(home: &Home, key: &str, value: impl Into<boardmarked::Value>) -> String {
    let mut config = Config::load(&home.dirs).unwrap();
    let before = config.text();
    let error = config.set(key, value).unwrap_err().to_string();
    assert_eq!(config.text(), before);
    error
}

#[test]
fn a_change_keeps_comments_order_and_everything_else() {
    let home = Home::new("keeps_comments");
    home.write("config/config.toml", FILE);
    let text = edit(&home, |config| {
        config.set("scene", "orbits").unwrap();
        config.set("scenes.orbits.speed", 2).unwrap();
        config.set("scenes.orbits.params.count", 3).unwrap();
    });
    let expected = FILE
        .replace("scene = \"terrain\" ", "scene = \"orbits\" ")
        .replace("speed = 0.5 ", "speed = 2 ")
        .replace("color = \"#ffffff\"\n", "color = \"#ffffff\"\ncount = 3\n");
    assert_eq!(text, expected);
}

#[test]
fn a_new_file_gets_readable_tables() {
    let home = Home::new("new_file");
    let text = edit(&home, |config| {
        config.set("scenes.orbits.params.color", "#7AA2F7").unwrap();
        config.set("scene", "orbits").unwrap();
        config.set("outputs.DP-1.fps", 60).unwrap();
    });
    assert_eq!(text, "scene = \"orbits\"\n\n[scenes.orbits.params]\ncolor = \"#7aa2f7\"\n\n[outputs.DP-1]\nfps = 60\n");
}

#[test]
fn unset_removes_the_line_and_keeps_the_comment_above() {
    let home = Home::new("unset");
    home.write("config/config.toml", FILE);
    let text = edit(&home, |config| {
        assert!(config.unset("scene").unwrap());
        assert!(config.unset("outputs.DP-1").unwrap());
        assert!(!config.unset("fps").unwrap());
    });
    assert_eq!(
        text,
        FILE.replace("scene = \"terrain\"      # the calm one\n", "").replace("\n[outputs.DP-1]\nfps = 60\n", "")
    );
}

#[test]
fn unset_works_inside_an_inline_table() {
    let home = Home::new("unset_inline");
    home.write("config/config.toml", "outputs = { DP-1 = { fps = 60, enabled = false } }\n");
    let text = edit(&home, |config| assert!(config.unset("outputs.DP-1.fps").unwrap()));
    assert!(text.contains("enabled = false") && !text.contains("fps"), "{text}");
}

#[test]
fn a_symlink_into_a_dotfiles_repository_stays_a_symlink() {
    let home = Home::new("symlink");
    home.write("dotfiles/config.toml", FILE);
    fs::create_dir_all(home.root.join("config")).unwrap();
    symlink("../dotfiles/config.toml", &home.dirs.config).unwrap();
    fs::set_permissions(home.root.join("dotfiles/config.toml"), PermissionsExt::from_mode(0o600)).unwrap();
    edit(&home, |config| config.set("every", "5m").unwrap());
    assert!(home.dirs.config.is_symlink());
    assert!(home.read("dotfiles/config.toml").contains("every = \"5m\""));
    let mode = fs::metadata(home.root.join("dotfiles/config.toml")).unwrap().permissions().mode();
    assert_eq!(mode & 0o777, 0o600);
    assert_eq!(fs::read_dir(home.root.join("dotfiles")).unwrap().count(), 1);
}

#[test]
fn values_outside_the_document_are_refused() {
    let home = Home::new("refused");
    assert_eq!(refusal(&home, "fps", 500), "fps: use a number from 0 to 240");
    assert_eq!(refusal(&home, "scenes.orbits.scale", 0.05), "scenes.orbits.scale: use a number from 0.1 to 1");
    assert_eq!(
        refusal(&home, "scenes.orbits.params.count", 65),
        "scenes.orbits.params.count: use a whole number from 1 to 64"
    );
    assert!(refusal(&home, "scenes.orbits.params.count", 1.5).contains("whole number"));
    assert!(refusal(&home, "scenes.orbits.params.color", "red").contains("#rrggbb"));
    assert!(refusal(&home, "scenes.orbits.params.size", 1).contains("only: color, count, a"));
    for not_a_time in ["soon", "+5m", "1000000000s", "m", "5"] {
        assert!(refusal(&home, "every", not_a_time).contains("90s"), "{not_a_time}");
    }
    assert!(refusal(&home, "pause", "sometimes").contains("fullscreen"));
    assert_eq!(refusal(&home, "scenes.orbits.speed", 16.5), "scenes.orbits.speed: use a number from 0 to 16");
    assert_eq!(refusal(&home, "theme", "blue"), "theme: use \"auto\", \"dark\" or \"light\"");
    assert!(refusal(&home, "outputs.DP-1.theme", "dark").contains("unknown key"));
    assert!(refusal(&home, "scenes.orbits.light_params.color", "blue").contains("#rrggbb"));
    assert_eq!(
        refusal(&home, "scenes.orbits.light_params.count", 5),
        "\"count\" has one value for both themes: use scenes.orbits.params.count"
    );
    assert!(refusal(&home, "scenes.orbits.light_params.size", 1).contains("only: color, count, a"));
    assert!(refusal(&home, "scene", "missing").contains("boardmarked list"));
    assert!(refusal(&home, "scene", "../terrain").contains("not a scene id"));
    assert!(refusal(&home, "sceen", "terrain").contains("unknown key"));
    assert!(refusal(&home, "scenes.orbits.pause", "never").contains("unknown key"));
    assert!(!home.dirs.config.exists());
}

#[test]
fn text_from_a_command_line_becomes_the_type_of_the_key() {
    let home = Home::new("text_values");
    let text = edit(&home, |config| {
        config.set("fps", "0").unwrap();
        config.set("every", 0).unwrap();
        config.set("shuffle", "true").unwrap();
        config.set("scene", r#"["orbits", "terrain"]"#).unwrap();
        config.set("scenes.orbits.scale", "0.75").unwrap();
    });
    assert_eq!(
        text,
        "fps = 0\nevery = \"0\"\nshuffle = true\nscene = [\"orbits\", \"terrain\"]\n\n[scenes.orbits]\nscale = 0.75\n"
    );
}

#[test]
fn the_setting_nearest_to_the_monitor_wins() {
    let home = Home::new("precedence");
    let orbits = scenes::find(&home.dirs, "orbits").unwrap();
    let mut config = Config::load(&home.dirs).unwrap();
    let fps = |config: &Config, output| config.scene_settings(Some(output), &orbits).fps;
    assert_eq!(fps(&config, "DP-1"), 24.0);
    config.set("fps", 10).unwrap();
    assert_eq!(fps(&config, "DP-1"), 10.0);
    config.set("scenes.orbits.fps", 50).unwrap();
    assert_eq!(fps(&config, "DP-1"), 50.0);
    config.set("outputs.DP-1.fps", 60).unwrap();
    assert_eq!((fps(&config, "DP-1"), fps(&config, "HDMI-A-1")), (60.0, 50.0));

    config.set("pause", "never").unwrap();
    config.set("outputs.DP-1.scene", r#"["orbits"]"#).unwrap();
    config.set("outputs.DP-1.every", "2m").unwrap();
    let output = config.output("DP-1");
    assert_eq!((output.every, output.pause), (120, Pause::Never));
    assert_eq!(output.scene, Selection::Scenes(vec!["orbits".into()]));
    let other = config.output("HDMI-A-1");
    assert_eq!((other.enabled, other.every, other.scene), (true, 1800, Selection::Scenes(vec!["terrain".into()])));
}

#[test]
fn get_shows_what_applies_without_the_key() {
    let home = Home::new("get");
    home.write("config/config.toml", "every = \"1h\"\n[scenes.orbits.params]\ncount = 5\n");
    let config = Config::load(&home.dirs).unwrap();
    let get = |key| config.get(key).unwrap().map(|value| value.to_string().trim().to_owned());
    assert_eq!(get("outputs.DP-1.every").unwrap(), "\"1h\"");
    assert_eq!(get("scenes.orbits.fps").unwrap(), "24");
    assert_eq!(get("scenes.orbits.scale").unwrap(), "0.5");
    assert_eq!(get("scenes.orbits.params.count").unwrap(), "5");
    assert_eq!(get("scenes.orbits.params.color").unwrap(), "\"#7aa2f7\"");
    assert_eq!(get("outputs.DP-1.enabled").unwrap(), "true");
    assert_eq!(get("fps"), None);
    assert!(config.is_set("every").unwrap() && !config.is_set("shuffle").unwrap());
    let orbits = scenes::find(&home.dirs, "orbits").unwrap();
    assert_eq!(config.scene_settings(None, &orbits).params["count"], ParamValue::Int(5));
}

#[test]
fn every_is_in_seconds() {
    let home = Home::new("config_every_seconds");
    home.write("config/config.toml", "every = \"2m\"\n");
    assert_eq!(Config::load(&home.dirs).unwrap().output("DP-1").every, 120);
}

#[test]
fn a_file_that_is_not_toml_is_left_alone() {
    let home = Home::new("syntax");
    home.write("config/config.toml", "scene = \"terrain\"\nfps 30\n");
    let error = Config::load(&home.dirs).unwrap_err().to_string();
    assert!(error.contains("config.toml, line 2: "), "{error}");
    assert!(!error.contains('\n'), "{error}");
}

#[test]
fn a_change_by_another_program_is_not_overwritten() {
    let home = Home::new("concurrent");
    home.write("config/config.toml", "fps = 30\n");
    let refused = Config::change(&home.dirs, |config| {
        home.write("config/config.toml", "fps = 60\n");
        config.set("shuffle", true)
    });
    assert!(refused.err().unwrap().to_string().contains("try again"));
    assert_eq!(home.read("config/config.toml"), "fps = 60\n");
}

#[test]
fn a_list_survives_a_scene_that_is_missing_or_broken() {
    let home = Home::new("missing_in_list");
    home.write("user/half/scene.toml", "name = \n");
    home.write("config/config.toml", "scene = [\"orbits\", \"half\", \"gone\"]\n");
    let wanted = |config: &Config| match config.output("DP-1").scene {
        Selection::Scenes(list) => list.join(" "),
        Selection::All => "all".into(),
    };
    let config = Config::load(&home.dirs).unwrap();
    assert_eq!(wanted(&config), "orbits half gone");
    assert_eq!(config.get("scene").unwrap().unwrap().as_array().unwrap().len(), 3);

    let longer = r#"["orbits", "half", "gone", "terrain"]"#;
    assert_eq!(edit(&home, |config| config.set("scene", longer).unwrap()), format!("scene = {longer}\n"));
    assert!(refusal(&home, "scene", r#"["orbits", "never-seen"]"#).contains("no scene \"never-seen\""));
    assert!(refusal(&home, "scene", "gone").contains("no scene \"gone\""));

    home.write("config/config.toml", "scene = \"gone\"\n");
    assert_eq!(wanted(&Config::load(&home.dirs).unwrap()), "gone");
}

#[test]
fn a_scene_named_by_its_directory_has_settings() {
    let home = Home::new("settings_by_path");
    home.write("elsewhere/pulse/scene.toml", "frag = \"image.frag\"\n[params.size]\ntype = \"float\"\ndefault = 0.5\n");
    let path = home.root.join("elsewhere/pulse");
    assert!(refusal(&home, "scenes.pulse.speed", 2).contains("no scene"));
    let text = edit(&home, |config| {
        config.set("outputs.DP-1.scene", path.to_str().unwrap()).unwrap();
        config.set("scenes.pulse.speed", 2).unwrap();
        config.set("scenes.pulse.params.size", 0.25).unwrap();
    });
    assert!(text.contains("[scenes.pulse]\nspeed = 2\n\n[scenes.pulse.params]\nsize = 0.25\n"), "{text}");
    let config = Config::load(&home.dirs).unwrap();
    assert_eq!(config.get("scenes.pulse.params.size").unwrap().unwrap().as_float(), Some(0.25));
}

#[test]
fn programs_that_change_the_file_at_the_same_time_lose_nothing() {
    const PROGRAMS: usize = 8;
    const CHANGES: usize = 10;
    let home = Home::new("many_writers");
    std::thread::scope(|scope| {
        for program in 0..PROGRAMS {
            let dirs = &home.dirs;
            scope.spawn(move || {
                for change in 0..CHANGES {
                    let key = format!("outputs.P{program}-{change}.fps");
                    Config::change(dirs, |config| config.set(&key, 30)).unwrap();
                }
            });
        }
    });
    let config = Config::load(&home.dirs).unwrap();
    assert_eq!(config.to_json()["outputs"].as_object().unwrap().len(), PROGRAMS * CHANGES);
}

#[test]
fn a_number_without_limits_has_those_of_the_daemon() {
    let home = Home::new("default_limits");
    home.write(
        "user/free/scene.toml",
        "frag = \"x.frag\"\n[params.n]\ntype = \"int\"\ndefault = 1\nmin = 0\n[params.x]\ntype = \"float\"\ndefault = 1\n",
    );
    assert_eq!(
        refusal(&home, "scenes.free.params.n", 16777217),
        "scenes.free.params.n: use a whole number from 0 to 16777216"
    );
    assert!(refusal(&home, "scenes.free.params.x", 2e30).contains("use a number"));
    edit(&home, |config| config.set("scenes.free.params.n", 16777216).unwrap());
}

#[test]
fn a_parameter_can_have_a_value_for_each_theme() {
    let home = Home::new("two_values");
    let text = edit(&home, |config| {
        config.set("scenes.orbits.speed", 16).unwrap();
        config.set("scenes.orbits.params.count", 5).unwrap();
        config.set("scenes.orbits.light_params.color", "#112233").unwrap();
    });
    assert!(text.contains("[scenes.orbits.light_params]\ncolor = \"#112233\"\n"), "{text}");
    let config = Config::load(&home.dirs).unwrap();
    let orbits = scenes::find(&home.dirs, "orbits").unwrap();
    let settings = config.scene_settings(None, &orbits);
    let color = |theme| match &settings.params_in(theme)["color"] {
        ParamValue::Color(color) => color.clone(),
        other => panic!("{other:?}"),
    };
    assert_eq!((color(Theme::Dark).as_str(), color(Theme::Light).as_str()), ("#7aa2f7", "#112233"));
    assert_eq!(settings.params_in(Theme::Light)["count"], ParamValue::Int(5));
    assert_eq!(settings.light_params.len(), 1);

    let mut config = config;
    config.unset("scenes.orbits.light_params.color").unwrap();
    let value = config.get("scenes.orbits.light_params.color").unwrap().unwrap();
    assert_eq!(value.as_str(), Some("#2e4a8f"), "the default for the light theme");
}

#[test]
fn the_theme_follows_the_desktop_unless_the_file_names_one() {
    let home = Home::new("theme");
    let mut config = Config::load(&home.dirs).unwrap();
    assert_eq!((config.theme(), config.get("theme").unwrap().unwrap().as_str()), (None, Some("auto")));
    for (word, theme) in [("light", Some(Theme::Light)), ("dark", Some(Theme::Dark)), ("auto", None)] {
        config.set("theme", word).unwrap();
        assert_eq!(config.theme(), theme);
    }
}

#[test]
fn a_time_has_up_to_nine_digits_with_every_unit() {
    let home = Home::new("long_time");
    let mut config = Config::load(&home.dirs).unwrap();
    config.set("every", "999999999h").unwrap();
    assert_eq!(config.output("DP-1").every, 999_999_999 * 3600);
}
