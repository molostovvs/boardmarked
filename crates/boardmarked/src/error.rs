use std::fmt;
use std::ops::Range;
use std::path::Path;

pub type Result<T> = std::result::Result<T, Error>;

#[derive(Debug, Clone, PartialEq)]
pub enum Error {
    NotRunning,
    Message(String),
}

impl Error {
    pub fn new(message: impl Into<String>) -> Self {
        Error::Message(message.into())
    }
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter) -> fmt::Result {
        match self {
            Error::NotRunning => f.write_str("boardmarked is not running; start it with `boardmarkedd`"),
            Error::Message(message) => f.write_str(message),
        }
    }
}

impl std::error::Error for Error {}

pub(crate) fn toml_error(path: &Path, text: &str, message: &str, span: Option<Range<usize>>) -> Error {
    let line = span.and_then(|span| text.get(..span.start)).map(|before| before.matches('\n').count() + 1);
    let line = line.map(|line| format!(", line {line}")).unwrap_or_default();
    let message_on_one_line = message.replace('\n', ", ");
    Error::new(format!("{}{line}: {message_on_one_line}", path.display()))
}

macro_rules! err {
    ($($arg:tt)*) => { Err($crate::Error::Message(format!($($arg)*))) };
}
pub(crate) use err;
