// The rpath for this crate's own tests and examples: rustc-link-arg does not propagate from
// docling-pdf-sys, and DYLD_LIBRARY_PATH does not survive a SIP-protected shell (scoping §4.3).
use std::env;

fn main() {
    let dir = env::var("DEP_DOCLING_PDF_LIB_DIR").expect("docling-pdf-sys exports lib_dir");
    if env::var("CARGO_CFG_TARGET_OS").as_deref() != Ok("windows") {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}");
    }
}
