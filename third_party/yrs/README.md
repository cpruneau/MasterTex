# Yrs for MasterTex

`yffi` 0.28.2 — the C interface of [Yrs](https://github.com/y-crdt/y-crdt), the Rust
implementation of the Yjs CRDT — used by MasterTex's live collaboration. MIT license
(LICENSE-yffi.txt).

- `src/`, `Cargo.toml`, `Cargo.lock`: the yffi crate as published on crates.io.
- `include/libyrs.h`: its C header, generated with
  `cbindgen --config cbindgen.toml --crate yffi --output include/libyrs.h`.

CMake builds it with `cargo build --release` when Rust is installed
(`curl https://sh.rustup.rs -sSf | sh`). Without Rust, MasterTex builds without
live collaboration.
