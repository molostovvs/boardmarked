//! Writes the shell completions and the man pages into a directory: `cargo run --example generate -- DIR docs/config.md`.
//! The build runs it, so that the command itself does not carry the generators.

#[path = "src/cli.rs"]
mod cli;

use std::fmt::Write;
use std::path::PathBuf;
use std::{env, fs, io};

use clap::CommandFactory;
use clap_complete::Shell;

fn main() -> io::Result<()> {
    let mut args = env::args_os().skip(1).map(PathBuf::from);
    let (Some(dir), Some(config)) = (args.next(), args.next()) else { panic!("usage: generate DIR CONFIG.md") };
    for (shell, file) in [(Shell::Bash, "boardmarked"), (Shell::Fish, "boardmarked.fish"), (Shell::Zsh, "_boardmarked")]
    {
        let mut script = Vec::new();
        clap_complete::generate(shell, &mut cli::Cli::command(), "boardmarked", &mut script);
        fs::write(dir.join(file), script)?;
    }
    let commands = dir.join("man1");
    // It may hold the page of a command that is gone.
    let _ = fs::remove_dir_all(&commands);
    fs::create_dir_all(&commands)?;
    clap_mangen::generate_to(cli::Cli::command().disable_help_subcommand(true), &commands)?;
    fs::write(dir.join("boardmarked.5"), config_page(&fs::read_to_string(config)?))
}

/// Makes the man page of the config file from `docs/config.md`. It knows the Markdown of that file: headings,
/// paragraphs, lists, tables, code, bold words and links.
fn config_page(markdown: &str) -> String {
    let version = env!("CARGO_PKG_VERSION");
    let mut page = format!(".TH boardmarked 5 \"\" \"boardmarked {version}\"\n.SH NAME\n");
    page += "boardmarked \\- the settings of the animated wallpaper\n.SH DESCRIPTION\n";
    let (mut code, mut table) = (false, false);
    for line in markdown.lines().skip_while(|line| !line.starts_with("# ")).skip(1) {
        let in_table = line.starts_with('|');
        if line.starts_with("```") {
            code = !code;
            page += if code { ".PP\n.RS 4\n.nf\n" } else { ".fi\n.RE\n" };
        } else if code {
            page += &(line_start(&escape(line)) + "\n");
        } else if line.is_empty() {
            page += ".PP\n";
        } else if let Some(heading) = line.strip_prefix("## ") {
            let _ = writeln!(page, ".SH {}", escape(&heading.to_uppercase()));
        } else if let Some(row) = line.strip_prefix('|').and_then(|line| line.strip_suffix('|')) {
            // The first row is the heading of the table and the second one the line below it.
            if table && !row.starts_with("--") {
                let (key, text) = row.split_once(" | ").expect("a table with two columns");
                let _ = writeln!(page, ".TP\n{}\n{}", inline(key.trim()), line_start(&inline(text.trim())));
            }
        } else if let Some(item) = line.strip_prefix("- ") {
            let _ = writeln!(page, ".IP \\(bu 2\n{}", line_start(&inline(item)));
        } else {
            page += &(line_start(&inline(line.trim_start())) + "\n");
        }
        table = in_table;
    }
    page + ".SH SEE ALSO\n.BR boardmarked (1),\n.BR boardmarkedd (1)\n"
}

fn escape(text: &str) -> String {
    text.replace('\\', "\\e").replace('-', "\\-").replace('`', "\\(ga")
}

/// A dot or a quote at the start of a line would be a request to the formatter.
fn line_start(text: &str) -> String {
    if text.starts_with(['.', '\'']) { format!("\\&{text}") } else { text.into() }
}

fn inline(text: &str) -> String {
    let mut out = String::new();
    for (i, part) in text.split('`').enumerate() {
        if i % 2 == 1 {
            let _ = write!(out, "\\fB{}\\fR", escape(part));
            continue;
        }
        // Of `[text](target)` only the text stays.
        let mut rest = part;
        while let Some((before, link)) = rest.split_once('[') {
            let Some((name, (_, after))) = link.split_once("](").and_then(|(name, l)| Some((name, l.split_once(')')?)))
            else {
                break;
            };
            out += &escape(before);
            out += &escape(name);
            rest = after;
        }
        out += &escape(rest).replace("**", "");
    }
    out
}
