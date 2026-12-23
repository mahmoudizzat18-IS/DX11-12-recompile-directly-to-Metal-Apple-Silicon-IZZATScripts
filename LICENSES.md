# Licences

| Part | Licence |
|---|---|
| Our own files: `tools/`, `tests/`, documents | MIT or Apache-2.0, at your choice ([LICENSE-MIT](LICENSE-MIT), [LICENSE-APACHE](LICENSE-APACHE)) |
| `patches/apple-silicon-port-factory/` | Changes to [apple-silicon-port-factory](https://github.com/mweinbach/apple-silicon-port-factory), under that project's terms: `(MIT OR Apache-2.0) AND LGPL-2.1-or-later`. Changes to files derived from Wine (mostly under `crates/win32-rt/`) are LGPL-2.1-or-later ([LICENSE-LGPL-2.1](LICENSE-LGPL-2.1)). |

The runtime's source is not copied here. `tools/bootstrap.sh` downloads it from its own repository at the commit in
[UPSTREAM_LOCK.json](UPSTREAM_LOCK.json); its `THIRD_PARTY_NOTICES.md` lists the code it is built from. The D3D12
conformance suite comes from [decanter](https://github.com/arnavbonigala/decanter) (MIT) in the same way.

**If you share a built program or app:** it contains LGPL code, so the LGPL's conditions apply. Do not share an app
made by `tools/macapp/build_app.sh`: it contains the whole game.

More detail: [LICENSE_ANALYSIS.md](LICENSE_ANALYSIS.md). None of this is legal advice.
