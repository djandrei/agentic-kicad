# Connecting an MCP client

## Stdio (the client starts KiCad)

The client spawns `kicad-cli mcp --stdio` and talks JSON-RPC over its stdin and stdout;
stderr carries the log. Optionally `--project DIR` opens a project at start.

Claude Code:

```bash
claude mcp add kicad -- /path/to/kicad-cli mcp --stdio
```

A JSON configuration (Claude Desktop and most other clients):

```json
{
  "mcpServers": {
    "kicad": { "command": "/path/to/kicad-cli", "args": [ "mcp", "--stdio" ] }
  }
}
```

When KiCad is not installed, set `LD_LIBRARY_PATH` (or use `setup-env.sh`) so `kicad-cli`
finds its libraries, and point the versioned library variables (`KICAD<version>_SYMBOL_DIR`,
`KICAD<version>_FOOTPRINT_DIR`, ...) at the
libraries you want the agent to use.

## HTTP (streamable HTTP on 127.0.0.1)

Headless: `kicad-cli mcp --port 0`. With viewers: `kicad --mcp-port 0` (or a fixed port).
The server prints on stderr:

```
... listening at http://127.0.0.1:PORT/mcp
... Bearer token: TOKEN
```

Configure the client with that URL and an `Authorization: Bearer TOKEN` header, e.g.

```bash
claude mcp add --transport http kicad http://127.0.0.1:PORT/mcp --header "Authorization: Bearer TOKEN"
```

The server only listens on the loopback interface, requires the token on every request,
and refuses browser origins other than localhost.

When another program launches the server (a supervisor, a container sidecar), give it
`--token-file FILE` with a fixed `--port`: the token is written to `FILE` (owner read and
write only) once the server listens, and is not printed on stderr. The file appears
complete in one step, so waiting for it is a readiness check. `--token-file` is refused
with `--stdio`, and applies to `kicad-cli mcp` only, not to the viewer mode.

```bash
kicad-cli mcp --port 7646 --project-root /work/project --project /work/project \
    --token-file /run/session/token
```

`--project-root DIR` (`kicad-cli mcp` only, HTTP or stdio) makes `project_open` and
`project_create` refuse projects outside `DIR`, symlinks followed. Use it when only that
folder is kept. The server does not start when `DIR` is not an existing folder, or when
`--project` is outside it; `status` reports the folder as `projectRoot`. It limits where
projects can be, and is not a sandbox: a project's library tables can still name files
elsewhere. Releases up to 2026.12.3 do not have the option and refuse to start with it.

### Access tokens in viewer mode

The **Tokens...** button next to the server URL in the hub's status bar opens the Access
Tokens dialog. It lists every token the server accepts (the one printed on stderr is named
`startup`) with when it was created, when it last authenticated a request and how many
requests it authenticated.

- **New...** creates a named token and shows it with its `claude mcp add` command, ready to
  copy. **Copy Token** and **Copy Command** copy the selected token or its command.
- **Delete** revokes the selected token: its next request gets `401`; a request already
  running finishes. Deleting the last token locks every client out until a new one is made.

Tokens live in memory only and end when KiCad exits. `kicad-cli mcp --port` has the one
token it prints.

## Switching capabilities off

The environment variable `AGENTIC_CAPABILITIES_OFF` switches capabilities off for the whole
process, in `kicad-cli mcp` and in the viewer mode alike. It holds a comma-separated list of
names; empty and unknown names are ignored:

- `network` removes every tool that downloads: `pcm_catalog`, `pcm_install` and
  `docs_update`. They are missing from `tools/list`, and a call gets the `Unknown tool` error.
  Any other path that would download refuses before connecting. The manuals already in the
  cache stay searchable with the other `docs_` tools.
- `code`: accepted and reported; it removes no tool, because none runs scripts, plugins or
  programs of the agent's. The simulator refuses ngspice `.control` blocks and commands.

The set is read once at start. Project settings (`project_set`) and tool arguments cannot
switch a capability back on. `status` lists the switched-off capabilities in
`capabilitiesOff`.

```bash
AGENTIC_CAPABILITIES_OFF=network kicad-cli mcp --stdio
```

## First calls

1. `status` - the mode, the open projects and the programs available (and ngspice).
2. `project_create { path }` or `project_open { path }`.
3. `docs_search` / the prompts give the working loops for each program.
4. `project_set { disabledGroups: [...] }` hides tool groups a task does not need; clients
   that support `notifications/tools/list_changed` see the shorter list at once.

The tools are listed in [tools.md](tools.md).

Every tool carries the MCP annotations `readOnlyHint`, `destructiveHint`,
`idempotentHint` and `openWorldHint`, so a client can approve read-only calls by itself
and ask before destructive ones. They describe the worst case of a tool's arguments:
`sch_erc` and `pcb_drc` are not read-only because they can save a report, and `pcb_drc`
saves the zones it refills.

Clients limit how long a tool's result may be; Claude Code refuses one over 25,000 tokens.
A result over 50,000 characters therefore has its longest lists cut to their first entries,
and `shortened` then names each list with `shown` and `total`. Page with `offset` and
`limit`, narrow the query, or save a DRC or ERC report with `output` and read it with
`file_read`.
