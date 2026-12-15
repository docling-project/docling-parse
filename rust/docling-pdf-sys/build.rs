// Links libdocling_pdf from DOCLING_PDF_LIB_DIR (scoping §4.3); no guessing.
use std::env;
use std::path::Path;

fn main() {
    println!("cargo:rerun-if-env-changed=DOCLING_PDF_LIB_DIR");
    let dir = match env::var("DOCLING_PDF_LIB_DIR") {
        Ok(dir) if Path::new(&dir).is_dir() => dir,
        Ok(dir) => panic!("DOCLING_PDF_LIB_DIR={dir} is not a directory"),
        Err(_) => panic!(
            "DOCLING_PDF_LIB_DIR is not set: point it at the directory that holds libdocling_pdf \
             (for example build-native/ of the no-Python CMake build)"
        ),
    };
    println!("cargo:rustc-link-search=native={dir}");
    println!("cargo:rustc-link-lib=dylib=docling_pdf");
    println!("cargo:lib_dir={dir}"); // DEP_DOCLING_PDF_LIB_DIR for dependents (links)
    if env::var("CARGO_CFG_TARGET_OS").as_deref() != Ok("windows") {
        println!("cargo:rustc-link-arg=-Wl,-rpath,{dir}"); // this crate's own layout tests only
    }
}
