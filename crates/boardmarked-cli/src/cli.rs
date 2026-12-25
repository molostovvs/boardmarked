use std::path::PathBuf;

use clap::{Args, Parser, Subcommand};

#[derive(Parser)]
#[command(name = "boardmarked", version, max_term_width = 100, arg_required_else_help = true)]
#[command(
    about = "Controls the boardmarked animated wallpaper",
    long_about = "Controls the boardmarked animated wallpaper\n\
    \n\
    Settings live only in ~/.config/boardmarked/config.toml. Every change applies at once, without a restart."
)]
pub struct Cli {
    #[command(subcommand)]
    pub command: Command,
}

#[derive(Subcommand)]
pub enum Command {
    #[command(about = "Show what runs on each monitor, and errors")]
    Status(Json),
    #[command(about = "List the scenes")]
    List(Json),
    #[command(about = "Show a scene and its parameters")]
    Show {
        scene: String,
        #[command(flatten)]
        json: Json,
    },
    #[command(about = "Show a scene, or several in turn")]
    Use {
        #[arg(help = "Scene ids, a scene directory, or \"all\"")]
        #[arg(required = true, value_name = "SCENE")]
        scenes: Vec<String>,
        #[arg(help = "Only on this monitor")]
        #[arg(long, value_name = "NAME")]
        output: Option<String>,
    },
    #[command(
        about = "Change a setting",
        long_about = "Change a setting\n\
        \n\
        Keys are written as in the config file: fps, every, pause, outputs.DP-1.fps, scenes.orbits.speed, \
        scenes.orbits.params.color"
    )]
    Set { key: String, value: String },
    #[command(about = "Show a setting that applies, or the whole config file")]
    Get {
        key: Option<String>,
        #[command(flatten)]
        json: Json,
    },
    #[command(about = "Remove a setting, so that its default applies")]
    Unset { key: String },
    #[command(about = "Change to the next scene")]
    Next(Output),
    #[command(about = "Change to the previous scene")]
    Previous(Output),
    #[command(about = "Stop drawing until `resume`")]
    Pause,
    #[command(about = "Start drawing again")]
    Resume,
    #[command(about = "Make a new scene from a small example")]
    New { id: String },
    #[command(about = "Compile a scene and measure its cost")]
    Check {
        scene: String,
        #[arg(help = "Screen size, for example 2560x1440 [default: the first monitor]")]
        #[arg(long, value_name = "WxH", value_parser = size)]
        size: Option<(u32, u32)>,
        #[command(flatten)]
        json: Json,
    },
    #[command(about = "Draw a scene into a PNG file")]
    Preview {
        scene: String,
        #[arg(help = "[default: SCENE.png]")]
        #[arg(short, value_name = "FILE.png")]
        output: Option<PathBuf>,
        #[arg(help = "Of one picture, when the file has several")]
        #[arg(long, value_name = "WxH", default_value = "1280x720", value_parser = size)]
        size: (u32, u32),
        #[arg(help = "Animation time; can be repeated, for a row of the file each")]
        #[arg(long, value_name = "SECONDS", default_value = "5")]
        at: Vec<f64>,
        #[arg(help = "Draw this scene, too, on the right")]
        #[arg(long, value_name = "SCENE")]
        compare: Option<String>,
        #[arg(help = "Try a parameter without saving it; can be repeated")]
        #[arg(long, value_name = "NAME=VALUE", value_parser = param)]
        param: Vec<(String, String)>,
    },
    #[command(about = "Print how to build a scene or port a shader, for people and AI agents")]
    Guide,
    #[command(about = "Serve the Model Context Protocol on stdin and stdout, for AI agents")]
    Mcp,
}

#[derive(Args)]
pub struct Json {
    #[arg(help = "Print JSON")]
    #[arg(long)]
    pub json: bool,
}

#[derive(Args)]
pub struct Output {
    #[arg(help = "Only on this monitor")]
    #[arg(long, value_name = "NAME")]
    pub output: Option<String>,
}

fn size(text: &str) -> Result<(u32, u32), String> {
    let (width, height) = text.split_once('x').ok_or("write it as 1920x1080")?;
    let side = |text: &str| text.parse().ok().filter(|side| (1..=16384).contains(side));
    side(width).zip(side(height)).ok_or_else(|| "each side can be 1 to 16384".into())
}

fn param(text: &str) -> Result<(String, String), String> {
    let (name, value) = text.split_once('=').ok_or("write it as name=value")?;
    Ok((name.into(), value.into()))
}
