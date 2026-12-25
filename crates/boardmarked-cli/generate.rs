#[path = "src/cli.rs"]
mod cli;

use std::fmt::Write;
use std::path::{Path, PathBuf};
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
    remove_pages_of_old_commands(&commands);
    fs::create_dir_all(&commands)?;
    clap_mangen::generate_to(cli::Cli::command().disable_help_subcommand(true), &commands)?;
    fs::write(dir.join("boardmarked.5"), man_page_from_markdown(&fs::read_to_string(config)?))
}

fn man_page_from_markdown(markdown: &str) -> String {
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
            page += &(escape_request_at_line_start(&escape(line)) + "\n");
        } else if line.is_empty() {
            page += ".PP\n";
        } else if let Some(heading) = line.strip_prefix("## ") {
            let _ = writeln!(page, ".SH {}", escape(&heading.to_uppercase()));
        } else if let Some(row) = line.strip_prefix('|').and_then(|line| line.strip_suffix('|')) {
            let heading = !table;
            let line_below_heading = row.starts_with("--");
            if !heading && !line_below_heading {
                let (key, text) = row.split_once(" | ").expect("a table with two columns");
                let _ = writeln!(
                    page,
                    ".TP\n{}\n{}",
                    inline(key.trim()),
                    escape_request_at_line_start(&inline(text.trim()))
                );
            }
        } else if let Some(item) = line.strip_prefix("- ") {
            let _ = writeln!(page, ".IP \\(bu 2\n{}", escape_request_at_line_start(&inline(item)));
        } else {
            page += &(escape_request_at_line_start(&inline(line.trim_start())) + "\n");
        }
        table = in_table;
    }
    page + ".SH SEE ALSO\n.BR boardmarked (1),\n.BR boardmarkedd (1)\n"
}

fn remove_pages_of_old_commands(dir: &Path) {
    let _ = fs::remove_dir_all(dir);
}

fn escape(text: &str) -> String {
    text.replace('\\', "\\e").replace('-', "\\-").replace('`', "\\(ga")
}

fn escape_request_at_line_start(text: &str) -> String {
    if text.starts_with(['.', '\'']) { format!("\\&{text}") } else { text.into() }
}

fn inline(text: &str) -> String {
    let mut out = String::new();
    for (i, part) in text.split('`').enumerate() {
        if i % 2 == 1 {
            let _ = write!(out, "\\fB{}\\fR", escape(part));
            continue;
        }
        let mut rest = part;
        while let Some((before, link)) = rest.split_once('[') {
            let Some((name, (_, after))) = link.split_once("](").and_then(|(name, l)| Some((name, l.split_once(')')?)))
            else {
                break;
            };
            let link_text = name;
            out += &escape(before);
            out += &escape(link_text);
            rest = after;
        }
        out += &escape(rest).replace("**", "");
    }
    out
}
