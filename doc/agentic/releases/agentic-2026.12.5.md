Agentic KiCad is a fork of [KiCad](https://kicad.org) built for AI agents: an agent designs electronics with KiCad's own engine through a [Model Context Protocol](https://modelcontextprotocol.io) (MCP) server, and a person can watch it work in read-only viewers or run everything headless. It is based on the upstream development branch at `0ef63a79e8` (2026-11-08). It is not an official KiCad release; please report problems [here](https://github.com/djandrei/agentic-kicad/issues), not to KiCad.

**This is a development version of KiCad (10.99, before KiCad 11).** KiCad 10 and older may not open files it saves. Work on copies, or keep your projects in version control.

## Changes since 2026.12.4

This release lets an agent hand a board to mechanical CAD, for example to design an enclosure around it, and tells clients which tools only read.

- `pcb_export` has a new format, `step`: the board and its components' 3D models as one STEP file, without copper or silkscreen, in mm from the page origin.
  - The result says what is missing. `complete` is false when KiCad reported a problem, such as a model file it could not find, and `messages` has the details. `withoutModel` lists the footprints that have no 3D model.
  - Older boards name `.wrl` models, while KiCad's libraries now hold only STEP models. Where a `.wrl` is missing, the STEP model of the same name is used and listed in `substituted`; the board itself is not changed. `kicad-cli pcb export step` leaves these parts out.
  - An export of a large board can take a minute or more, holds up other calls while it runs, and cannot be cancelled. Give clients and proxies a long timeout.
  - Some footprints of KiCad's library name a 3D model that the library does not have; their parts are reported as missing.
- Every tool has the MCP annotations `readOnlyHint`, `destructiveHint`, `idempotentHint` and `openWorldHint`, so a client can approve read-only calls by itself and ask before destructive ones. They describe the worst case of a tool's arguments: `sch_erc` and `pcb_drc` are not read-only, because they can save a report and `pcb_drc` saves the zones it refills. The tool reference shows each tool's effect.

Documentation: [overview](https://github.com/djandrei/agentic-kicad/blob/agentic-2026.12.5/doc/agentic/README.md), [connecting a client](https://github.com/djandrei/agentic-kicad/blob/agentic-2026.12.5/doc/agentic/clients.md) and the [tool reference](https://github.com/djandrei/agentic-kicad/blob/agentic-2026.12.5/doc/agentic/tools.md).

## Files

| File | What it is |
|---|---|
| `agentic-kicad-2026.12.5-x86_64.AppImage` | Linux x86_64: viewers and headless server in one file, with KiCad's symbol, footprint and 3D model libraries |
| `agentic-kicad-2026.12.5-src.tar.gz` | The complete source, with the version files that let it build without git |
| `SHA256SUMS` | SHA-256 checksums of both files |

The files are not signed. Check them against `SHA256SUMS`:

```bash
sha256sum -c SHA256SUMS --ignore-missing
```

There are no Windows or macOS builds.

## Running the AppImage

The first argument names the program to run; without one, the viewer mode starts.

```bash
chmod +x agentic-kicad-2026.12.5-x86_64.AppImage

# Headless, for Claude Code:
claude mcp add kicad -- /path/to/agentic-kicad-2026.12.5-x86_64.AppImage kicad-cli mcp --stdio

# With viewers (prints the URL and token to connect with):
./agentic-kicad-2026.12.5-x86_64.AppImage --mcp-port 0
```

Without FUSE (in most containers), set `APPIMAGE_EXTRACT_AND_RUN=1`. Differences from KiCad's own AppImage: Python is not bundled, so Python plugins in the classic GUI use the system's Python; there is no self-update, no update check and no crash reporting. It keeps its settings in KiCad's folder for version 10.99, which a KiCad nightly build of that version shares.

The AppImage is built with KiCad's own [AppImage recipe](https://gitlab.com/kicad/packaging/kicad-appimage); `tools/agentic/release-appimage.sh` in the source holds the exact revision, dependency versions and patches.

## Building from source

```bash
tar -xzf agentic-kicad-2026.12.5-src.tar.gz
cd agentic-kicad-2026.12.5
./install-deps.sh        # Debian and Ubuntu
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DKICAD_AGENTIC=ON -DKICAD_BUILD_QA_TESTS=OFF -DKICAD_USE_CMAKE_FINDPROTOBUF=ON
cmake --build build
```

The version reads `10.99.0-agentic-2026.12.5` for KiCad and `2026.12.5` for the MCP server.
