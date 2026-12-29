#
# This program source code file is part of KiCad, a free EDA CAD application.
#
# Copyright The KiCad Developers, see AUTHORS.txt for contributors.
#
# This program is free software; you can redistribute it and/or
# modify it under the terms of the GNU General Public License
# as published by the Free Software Foundation; either version 3
# of the License, or (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

"""
Stage 1 acceptance: both hosts serve version and status, over stdio (kicad-cli) and HTTP
(kicad-cli and the kicad viewer mode).
"""

import os
import re
import stat
import subprocess
import sys
import threading

import pytest

sys.path.insert( 0, os.path.dirname( __file__ ) )

from client import HttpClient, McpError, StdioClient  # noqa: E402
from conftest import KICAD_BIN, KICAD_CLI, URL_RE, start_http_server, stop  # noqa: E402


def check_core_tools( client, expected_mode ):
    init = client.initialize()
    assert init["serverInfo"]["name"] == "agentic-kicad"
    assert "project_open" in ( init.get( "instructions" ) or "" )

    names = { tool["name"] for tool in client.list_tools() }
    assert { "version", "status" } <= names

    version = client.call_tool( "version" )
    assert not version["isError"]
    assert version["structuredContent"]["server"] == "agentic-kicad"
    assert version["structuredContent"]["kicadVersion"]

    status = client.call_tool( "status" )
    assert not status["isError"]
    assert status["structuredContent"]["mode"] == expected_mode
    assert status["structuredContent"]["paused"] is False
    assert any( provider.get( "group" ) == "pcb" and provider["available"]
                for provider in status["structuredContent"]["providers"] )


def test_cli_stdio( isolated_env ):
    client = StdioClient( [ KICAD_CLI, "mcp", "--stdio" ], env=isolated_env )

    try:
        check_core_tools( client, "headless" )

        with pytest.raises( McpError ) as err:
            client.request( "no/such/method" )

        assert err.value.error["code"] == -32601
    finally:
        assert client.close() == 0


def test_cli_stdio_ignores_garbage( isolated_env ):
    client = StdioClient( [ KICAD_CLI, "mcp", "--stdio" ], env=isolated_env )

    try:
        client.send_raw( "this is not json" )
        check_core_tools( client, "headless" )
    finally:
        client.close()


def test_cli_http( isolated_env ):
    proc, url, token = start_http_server( [ KICAD_CLI, "mcp", "--port", "0" ], isolated_env )

    try:
        assert url.startswith( "http://127.0.0.1:" )

        # Wrong token, then a foreign origin: both refused.
        assert HttpClient( url, "wrong" ).post( { "jsonrpc": "2.0", "id": 1, "method": "ping" } )[0] == 401
        foreign = HttpClient( url, token, origin="http://evil.example" )
        assert foreign.post( { "jsonrpc": "2.0", "id": 1, "method": "ping" } )[0] == 403

        client = HttpClient( url, token )
        check_core_tools( client, "headless" )
        assert client.session_id
    finally:
        stop( proc )


@pytest.mark.skipif( not os.environ.get( "DISPLAY" ), reason="needs a display (run under xvfb-run)" )
def test_kicad_viewer_mode_http( isolated_env ):
    proc, url, token = start_http_server( [ KICAD_BIN, "--mcp-port", "0" ], isolated_env )

    try:
        client = HttpClient( url, token )
        check_core_tools( client, "viewer" )

        # Pause and resume are a viewer control; the agent sees status even when paused.
        status = client.call_tool( "status" )
        assert status["structuredContent"]["paused"] is False
    finally:
        stop( proc )


@pytest.mark.skipif( not os.environ.get( "DISPLAY" ), reason="needs a display (run under xvfb-run)" )
def test_kicad_viewer_mode_prints_its_url_after_a_gtk_warning( isolated_env ):
    # GTK writes "Failed to load module" to stderr first, which made the URL and token disappear.
    env = dict( isolated_env, GDK_BACKEND="x11", GTK_MODULES="no-such-module" )
    proc, url, token = start_http_server( [ KICAD_BIN, "--mcp-port", "0" ], env, timeout=30 )

    try:
        HttpClient( url, token ).initialize()
    finally:
        stop( proc )


@pytest.mark.skipif( not os.environ.get( "DISPLAY" ), reason="needs a display (run under xvfb-run)" )
def test_kicad_viewer_mode_token_management( isolated_env ):
    """Tokens made in the hub's Access Tokens dialog connect; deleted ones are refused at once."""
    env = dict( isolated_env, AGENTIC_TEST_HOOKS="1" )
    proc, url, token = start_http_server( [ KICAD_BIN, "--mcp-port", "0" ], env )

    try:
        first = HttpClient( url, token )
        first.initialize()

        tokens = first.call_tool( "debug_token_list" )["structuredContent"]["tokens"]
        assert [ t["name"] for t in tokens ] == [ "startup" ]
        assert tokens[0]["used"] is True and tokens[0]["requests"] >= 2
        startup_id = tokens[0]["id"]

        added = first.call_tool( "debug_token_add", { "name": "second" } )["structuredContent"]
        assert added["value"] != token

        second = HttpClient( url, added["value"] )
        second.initialize()
        assert second.call_tool( "status" )["structuredContent"]["paused"] is False

        assert second.call_tool( "debug_token_remove",
                                 { "id": startup_id } )["structuredContent"]["removed"] is True

        status, _, _ = first.post( { "jsonrpc": "2.0", "id": 99, "method": "ping" } )
        assert status == 401

        tokens = second.call_tool( "debug_token_list" )["structuredContent"]["tokens"]
        assert [ t["name"] for t in tokens ] == [ "second" ]

        # Deleting the last token locks every client out
        assert second.call_tool( "debug_token_remove",
                                 { "id": added["id"] } )["structuredContent"]["removed"] is True
        status, _, _ = second.post( { "jsonrpc": "2.0", "id": 100, "method": "ping" } )
        assert status == 401
    finally:
        stop( proc )


def test_cli_rejects_both_modes( isolated_env ):
    result = subprocess.run( [ KICAD_CLI, "mcp", "--stdio", "--port", "0" ], env=isolated_env,
                             stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60 )
    assert result.returncode != 0
    assert "exactly one" in result.stderr


def start_with_token_file( token_file, env, timeout=120 ):
    """Start kicad-cli mcp --port 0 --token-file; return (proc, url, stderr lines so far)."""
    proc = subprocess.Popen( [ KICAD_CLI, "mcp", "--port", "0", "--token-file", str( token_file ) ],
                             stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                             stderr=subprocess.PIPE, env=env, text=True )
    lines = []
    found = {}
    ready = threading.Event()

    def read_stderr():
        for line in proc.stderr:
            lines.append( line.rstrip( "\n" ) )

            if m := URL_RE.search( line ):
                found["url"] = m.group( 1 )

            if "Bearer token written to" in line:
                found["written"] = True

            if "url" in found and "written" in found:
                ready.set()

        # stderr closed: the process exited, so stop waiting.
        ready.set()

    threading.Thread( target=read_stderr, daemon=True ).start()

    if not ready.wait( timeout ) or "url" not in found or "written" not in found:
        proc.kill()
        raise AssertionError( f"server did not report its token file (exit code {proc.wait()}):\n"
                              + "\n".join( lines ) )

    return proc, found["url"], list( lines )


def check_token_file( token_file ):
    """The file holds one token, is owner read/write only, and no temporary file is left."""
    assert stat.S_IMODE( os.stat( token_file ).st_mode ) == 0o600
    content = token_file.read_text()
    assert re.fullmatch( r"[0-9a-f]{32}\n", content )
    assert not os.path.exists( str( token_file ) + ".tmp" )
    return content.strip()


def test_cli_http_token_file( isolated_env, tmp_path ):
    """--token-file: the token is written to an owner-only file and not printed."""
    token_file = tmp_path / "token"
    proc, url, lines = start_with_token_file( token_file, isolated_env )

    try:
        token = check_token_file( token_file )
        assert f"Bearer token written to {token_file}" in lines
        assert not any( "Bearer token:" in line or token in line for line in lines )
        assert not any( "claude mcp add" in line for line in lines )

        assert HttpClient( url, "wrong" ).post( { "jsonrpc": "2.0", "id": 1, "method": "ping" } )[0] == 401

        client = HttpClient( url, token )
        check_core_tools( client, "headless" )
    finally:
        assert stop( proc ) == 0


def test_cli_http_token_file_replaces_stale_files( isolated_env, tmp_path ):
    """A token file and a temporary file left by an earlier run are replaced, not reused."""
    token_file = tmp_path / "token"
    token_file.write_text( "stale\n" )
    os.chmod( token_file, 0o644 )
    tmp_file = tmp_path / "token.tmp"
    tmp_file.write_text( "stale temporary\n" )

    proc, url, _ = start_with_token_file( token_file, isolated_env )

    try:
        token = check_token_file( token_file )
        assert HttpClient( url, "stale" ).post( { "jsonrpc": "2.0", "id": 1, "method": "ping" } )[0] == 401
        HttpClient( url, token ).initialize()
    finally:
        assert stop( proc ) == 0


def test_cli_token_file_rejected_with_stdio( isolated_env, tmp_path ):
    token_file = tmp_path / "token"
    result = subprocess.run( [ KICAD_CLI, "mcp", "--stdio", "--token-file", str( token_file ) ],
                             env=isolated_env, stdin=subprocess.DEVNULL, capture_output=True,
                             text=True, timeout=60 )
    assert result.returncode != 0
    assert "--token-file applies only to --port" in result.stderr
    assert not os.path.exists( token_file )


@pytest.mark.parametrize( "case", [ "missing_folder", "path_is_a_folder" ] )
def test_cli_token_file_cannot_be_written( isolated_env, tmp_path, case ):
    """The server stops instead of running with a token nobody can read, and cleans up."""
    if case == "missing_folder":
        token_file = tmp_path / "no" / "such" / "token"
    else:
        # The temporary file is written, then renaming it over a folder fails.
        token_file = tmp_path / "token"
        token_file.mkdir()

    result = subprocess.run( [ KICAD_CLI, "mcp", "--port", "0", "--token-file", str( token_file ) ],
                             env=isolated_env, stdin=subprocess.DEVNULL, capture_output=True,
                             text=True, timeout=120 )
    assert result.returncode != 0
    assert f"Cannot write the token file {token_file}" in result.stderr
    assert "listening at" not in result.stderr
    assert not os.path.exists( str( token_file ) + ".tmp" )

    if case == "path_is_a_folder":
        assert os.listdir( token_file ) == []
