// stdin to stdout through the Rust binding: c packs, s packs smallest, d unpacks.
use std::io::{Read, Write};

#[path = "../../bindings/pith.rs"]
mod pith;

fn main() {
    let how = std::env::args().nth(1).expect("c, s or d");
    let mut data = Vec::new();
    std::io::stdin().read_to_end(&mut data).expect("stdin");
    let made = if how == "d" { pith::unpack(&data) } else { pith::pack(&data, how == "s") };
    match made {
        Ok(out) => {
            let mut to = std::io::stdout();
            to.write_all(&out).and_then(|_| to.flush()).expect("stdout");
        }
        Err(why) => {
            eprintln!("{}", why);
            std::process::exit(1);
        }
    }
}
