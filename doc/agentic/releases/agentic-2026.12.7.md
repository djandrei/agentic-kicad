Agentic KiCad is a fork of [KiCad](https://kicad.org) built for AI agents: an agent designs electronics with KiCad's own engine through a [Model Context Protocol](https://modelcontextprotocol.io) (MCP) server, and a person can watch it work in read-only viewers or run everything headless. It is based on the upstream development branch at `0ef63a79e8` (2026-11-08). It is not an official KiCad release; please report problems [here](https://github.com/djandrei/agentic-kicad/issues), not to KiCad.

**This is a development version of KiCad (10.99, before KiCad 11).** KiCad 10 and older may not open files it saves. Work on copies, or keep your projects in version control.

## Changes since 2026.12.6

This release fixes what a test with large designs in cloud containers found: calls that did not stop, a simulation that took the server down, and results too long for the client.

**Clients may notice:**

- A result over 50,000 characters has its longest lists cut to their first entries, because clients refuse longer ones and the agent then sees nothing. `shortened` names each list with how many entries are shown and how many there are. Page with `offset` and `limit`, or save a DRC or ERC report with `output` and read it with `file_read`.
- `pcb_update_from_schematic` and the footprint assignment tools refuse a schematic with symbols that have no number, or with a reference used twice. Before, such parts silently became one footprint. The error names the tool that fixes it.
- `sim_run` replaces the results of the run before, also another project's. Before, all results stayed in memory until the server ended.
- A zone on several layers has only `layers`; `layer` was "undefined" for it.

**Fixed:**

- `pcb_autoplace`, `pcb_diff_pair_route` and `pcb_import_session` ignored `timeoutSeconds`. They now stop when it passes and leave the board unchanged, and `pcb_autoplace` also reacts to a cancel at once instead of after the current footprint. Placing a thousand footprints with it still takes hours; its description says what to do instead.
- `sim_run` stops a simulation before its results fill the memory of the computer or the container (on Linux), and says how to get fewer points. Before, the system could end the server and with it every open project. Long runs send progress to clients that ask for it.
- The error of a stopped routing, placement or simulation call says whether `timeoutSeconds` or the client stopped it.
- `pcb_drc` names in `limitReached` the types of which KiCad stopped listing violations (at 199 for most types), and counts the violations of each type in `violationsByType`.
- `pcb_export` takes a file name in `output` for `position`, `ipcd356` and `step`; it made a folder of that name before.
- `unconnectedPins` in the results of the schematic tools includes power symbols that touch no part, wire or label, as the ERC does, for example one placed only on a `PWR_FLAG`.

Documentation: [overview](https://github.com/djandrei/agentic-kicad/blob/agentic-2026.12.7/doc/agentic/README.md), [connecting a client](https://github.com/djandrei/agentic-kicad/blob/agentic-2026.12.7/doc/agentic/clients.md) and the [tool reference](https://github.com/djandrei/agentic-kicad/blob/agentic-2026.12.7/doc/agentic/tools.md).

## Files

| File | What it is |
|---|---|
| `agentic-kicad-2026.12.7-x86_64.AppImage` | Linux x86_64: viewers and headless server in one file, with KiCad's symbol, footprint and 3D model libraries |
| `agentic-kicad-2026.12.7-src.tar.gz` | The complete source, with the version files that let it build without git |
| `SHA256SUMS` | SHA-256 checksums of both files |

The files are not signed. Check them against `SHA256SUMS`:

```bash
sha256sum -c SHA256SUMS --ignore-missing
```

There are no Windows or macOS builds.

## Running the AppImage

The first argument names the program to run; without one, the viewer mode starts.

```bash
chmod +x agentic-kicad-2026.12.7-x86_64.AppImage

# Headless, for Claude Code:
claude mcp add kicad -- /path/to/agentic-kicad-2026.12.7-x86_64.AppImage kicad-cli mcp --stdio

# With viewers (prints the URL and token to connect with):
./agentic-kicad-2026.12.7-x86_64.AppImage --mcp-port 0
```

Without FUSE (in most containers), set `APPIMAGE_EXTRACT_AND_RUN=1`. Differences from KiCad's own AppImage: Python is not bundled, so Python plugins in the classic GUI use the system's Python; there is no self-update, no update check and no crash reporting. It keeps its settings in KiCad's folder for version 10.99, which a KiCad nightly build of that version shares.

The AppImage is built with KiCad's own [AppImage recipe](https://gitlab.com/kicad/packaging/kicad-appimage); `tools/agentic/release-appimage.sh` in the source holds the exact revision, dependency versions and patches.

## Building from source

```bash
tar -xzf agentic-kicad-2026.12.7-src.tar.gz
cd agentic-kicad-2026.12.7
./install-deps.sh        # Debian and Ubuntu
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DKICAD_AGENTIC=ON -DKICAD_BUILD_QA_TESTS=OFF -DKICAD_USE_CMAKE_FINDPROTOBUF=ON
cmake --build build
```

The version reads `10.99.0-agentic-2026.12.7` for KiCad and `2026.12.7` for the MCP server.
