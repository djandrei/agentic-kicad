Agentic KiCad is a fork of [KiCad](https://kicad.org) built for AI agents: an agent designs electronics with KiCad's own engine through a [Model Context Protocol](https://modelcontextprotocol.io) (MCP) server, and a person can watch it work in read-only viewers or run everything headless. It is based on the upstream development branch at `0ef63a79e8` (2026-11-08). This is the fork's first release. It is not an official KiCad release; please report problems [here](https://github.com/djandrei/agentic-kicad/issues), not to KiCad.

**This is a development version of KiCad (10.99, before KiCad 11).** KiCad 10 and older may not open files it saves. Work on copies, or keep your projects in version control.

## What the fork provides

- An MCP server over stdio and HTTP with 148 tools: schematics and hierarchy, symbol and footprint libraries, boards with interactive routing, length tuning and zones, ERC and DRC, SPICE simulation, 3D, Gerbers, drawing sheets, the calculator and footprint assignment.
- Viewer mode, the fork's default: a hub window and one read-only viewer per program that follow the agent. The person can pause the agent. `--classic` starts KiCad's usual GUI.
- Every change is saved at once and is one undo step across all programs.
- Session-only HTTP access tokens, managed from the hub's status bar or written to a token file.
- Capability switches: `AGENTIC_CAPABILITIES_OFF` is a comma-separated list, read once at start. `network` removes the downloading tools (`pcm_catalog`, `pcm_install`, `docs_update`). `code` is accepted and removes nothing, because no tool runs scripts or plugins. `status` reports the set as `capabilitiesOff`.

Documentation: [overview](https://github.com/djandrei/agentic-kicad/blob/agentic-2026.12.1/doc/agentic/README.md), [connecting a client](https://github.com/djandrei/agentic-kicad/blob/agentic-2026.12.1/doc/agentic/clients.md) and the [tool reference](https://github.com/djandrei/agentic-kicad/blob/agentic-2026.12.1/doc/agentic/tools.md).

## Files

| File | What it is |
|---|---|
| `agentic-kicad-2026.12.1-x86_64.AppImage` | Linux x86_64: viewers and headless server in one file, with KiCad's symbol, footprint and 3D model libraries |
| `agentic-kicad-2026.12.1-src.tar.gz` | The complete source, with the version files that let it build without git |
| `SHA256SUMS` | SHA-256 checksums of both files |

The files are not signed. Check them against `SHA256SUMS`:

```bash
sha256sum -c SHA256SUMS --ignore-missing
```

There are no Windows or macOS builds.

## Running the AppImage

The first argument names the program to run; without one, the viewer mode starts.

```bash
chmod +x agentic-kicad-2026.12.1-x86_64.AppImage

# Headless, for Claude Code:
claude mcp add kicad -- /path/to/agentic-kicad-2026.12.1-x86_64.AppImage kicad-cli mcp --stdio

# With viewers (prints the URL and token to connect with):
./agentic-kicad-2026.12.1-x86_64.AppImage --mcp-port 0
```

Without FUSE (in most containers), set `APPIMAGE_EXTRACT_AND_RUN=1`. Differences from KiCad's own AppImage: Python is not bundled, so Python plugins in the classic GUI use the system's Python; there is no self-update, no update check and no crash reporting. It keeps its settings in KiCad's folder for version 10.99, which a KiCad nightly build of that version shares.

The AppImage is built with KiCad's own [AppImage recipe](https://gitlab.com/kicad/packaging/kicad-appimage); `tools/agentic/release-appimage.sh` in the source holds the exact revision, dependency versions and patches.

## Building from source

```bash
tar -xzf agentic-kicad-2026.12.1-src.tar.gz
cd agentic-kicad-2026.12.1
./install-deps.sh        # Debian and Ubuntu
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release -DKICAD_AGENTIC=ON -DKICAD_BUILD_QA_TESTS=OFF -DKICAD_USE_CMAKE_FINDPROTOBUF=ON
cmake --build build
```

The version reads `10.99.0-agentic-2026.12.1` for KiCad and `2026.12.1` for the MCP server.
