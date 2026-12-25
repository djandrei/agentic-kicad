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
Shared fixtures of the agentic end-to-end tests: a private KiCad configuration, server
processes, and a copy of a fixture project.
"""

import os
import re
import shutil
import subprocess
import sys
import threading

import pytest

sys.path.insert( 0, os.path.dirname( __file__ ) )

from client import check_exit

KICAD_CLI = os.environ.get( "KICAD_CLI", "kicad-cli" )
KICAD_BIN = os.environ.get( "KICAD_BIN", "kicad" )
DATA_DIR = os.path.join( os.path.dirname( __file__ ), "..", "..", "data", "agentic" )

URL_RE = re.compile( r"listening at (http://\S+)" )
TOKEN_RE = re.compile( r"Bearer token: (\S+)" )


# The global library tables a configuration folder can hold, and the first word of each.
GLOBAL_TABLES = { "sym-lib-table": "sym_lib_table", "fp-lib-table": "fp_lib_table",
                  "design-block-lib-table": "design_block_lib_table" }


@pytest.fixture( scope="session" )
def settings_folder_name( tmp_path_factory ):
    """The name of the folder KiCad keeps its settings in, inside the configuration directory: its
    major and minor version, which the program under test knows and the tests do not."""
    config = tmp_path_factory.mktemp( "settings-folder" )
    subprocess.run( [ KICAD_CLI, "version" ], env=dict( os.environ, KICAD_CONFIG_HOME=str( config ) ),
                    stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, check=True )
    names = os.listdir( config )
    assert len( names ) == 1, names
    return names[0]


@pytest.fixture
def fresh_env( tmp_path ):
    """A private configuration directory, so tests do not touch the user's settings, and no session
    bus: wxWidgets calls the desktop portal over it before main() gets to run KiCad, and waits for
    its timeout when the portal does not answer, as on a CI runner without a desktop.

    The configuration is that of a first start: it has no global library tables, so the headless
    server creates them from the stock tables of an installed KiCad."""
    env = dict( os.environ )
    env["DBUS_SESSION_BUS_ADDRESS"] = "disabled:"
    env["KICAD_CONFIG_HOME"] = str( tmp_path / "config" )
    env["XDG_CONFIG_HOME"] = str( tmp_path / "xdg" )
    return env


@pytest.fixture
def isolated_env( fresh_env, settings_folder_name ):
    """fresh_env with empty global library tables, so the libraries a test sees are the ones it
    adds, also when the program under test is installed with the stock libraries."""
    settings = os.path.join( fresh_env["KICAD_CONFIG_HOME"], settings_folder_name )
    os.makedirs( settings )

    for name, word in GLOBAL_TABLES.items():
        with open( os.path.join( settings, name ), "w" ) as f:
            f.write( f"({word}\n  (version 7)\n)\n" )

    return fresh_env


def start_http_server( argv, env, timeout=120 ):
    """Start a server process and read its URL and token from stderr."""
    proc = subprocess.Popen( argv, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE,
                             stderr=subprocess.PIPE, env=env, text=True )
    found = {}
    lines = []
    ready = threading.Event()

    def read_stderr():
        for line in proc.stderr:
            lines.append( line.rstrip( "\n" ) )

            if m := URL_RE.search( line ):
                found["url"] = m.group( 1 )

            if m := TOKEN_RE.search( line ):
                found["token"] = m.group( 1 )

            if "url" in found and "token" in found:
                ready.set()

        # stderr closed: the process exited, so stop waiting for a URL that will not come.
        ready.set()

    threading.Thread( target=read_stderr, daemon=True ).start()
    threading.Thread( target=lambda: [ None for _ in proc.stdout ], daemon=True ).start()

    if not ready.wait( timeout ) or "url" not in found or "token" not in found:
        proc.kill()
        exit_code = proc.wait()
        raise AssertionError( f"server did not print its URL and token (exit code {exit_code}):\n"
                              + "\n".join( lines ) )

    return proc, found["url"], found["token"]


def stop( proc, timeout=30 ):
    proc.terminate()

    try:
        return check_exit( proc.wait( timeout ) )
    except subprocess.TimeoutExpired:
        proc.kill()
        raise




@pytest.fixture
def fixture_project( tmp_path ):
    """A writable copy of a project under qa/data/agentic; call with the fixture name."""
    def copy( name ):
        target = tmp_path / "projects" / name
        shutil.copytree( os.path.join( DATA_DIR, name ), target )
        return target

    return copy
