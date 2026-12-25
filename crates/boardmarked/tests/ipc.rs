mod common;

use std::io::{BufRead, BufReader, Write};
use std::os::unix::net::UnixListener;
use std::thread;

use boardmarked::{Error, ipc};
use common::Home;

/// Answers one request as the daemon does: one line in, one line out, then the end of the connection.
fn answer(home: &Home, answer: &'static str) -> thread::JoinHandle<String> {
    let listener = UnixListener::bind(&home.dirs.socket).unwrap();
    thread::spawn(move || {
        let (mut stream, _) = listener.accept().unwrap();
        let mut request = String::new();
        BufReader::new(&stream).read_line(&mut request).unwrap();
        writeln!(stream, "{answer}").unwrap();
        request
    })
}

#[test]
fn a_request_returns_the_status() {
    let home = Home::new("ipc_status");
    let daemon = answer(
        &home,
        r#"{"version": "0.1.0", "pid": 4242, "config": "/c", "error": null, "outputs": [{"name": "DP-1",
            "width": 3440, "height": 1440, "refresh": 144.0, "scene": "orbits", "state": "running", "fps": 30.0,
            "scale": 1.0, "gpu_ms": null, "error": "orbits/image.frag:12: 'foo' : undeclared identifier"}]}"#,
    );
    let status = ipc::request(&home.dirs, "next DP-1").unwrap();
    assert_eq!(daemon.join().unwrap(), "next DP-1\n");
    assert_eq!((status.pid, status.outputs[0].fps, status.outputs[0].gpu_ms), (4242, Some(30.0), None));
    assert!(status.outputs[0].error.as_ref().unwrap().contains("image.frag:12"));
}

#[test]
fn a_refused_request_is_an_error() {
    let home = Home::new("ipc_refused");
    let daemon = answer(&home, r#"{"error": "unknown request: foo"}"#);
    let error = ipc::request(&home.dirs, "foo").unwrap_err();
    assert_eq!(error, Error::new("unknown request: foo"));
    daemon.join().unwrap();
}

#[test]
fn no_daemon_is_a_case_of_its_own() {
    let home = Home::new("ipc_none");
    assert_eq!(ipc::request(&home.dirs, "status").unwrap_err(), Error::NotRunning);
    drop(UnixListener::bind(&home.dirs.socket).unwrap());
    assert_eq!(ipc::request(&home.dirs, "status").unwrap_err(), Error::NotRunning);
}
