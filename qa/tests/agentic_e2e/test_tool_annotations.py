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
The MCP annotations of the tools: every tool has them, and calling every tool that says it is
read-only leaves the project's files as they were.
"""

import hashlib
import os
import sys

sys.path.insert( 0, os.path.dirname( __file__ ) )

from client import StdioClient  # noqa: E402
from conftest import DATA_DIR, KICAD_CLI  # noqa: E402
import test_stage3_libraries_docs as stage3  # noqa: E402
import test_stage6_pcb as stage6  # noqa: E402
import test_stage10_simulator as stage10  # noqa: E402

ok = stage6.ok

HINTS = { "readOnlyHint", "destructiveHint", "idempotentHint", "openWorldHint" }


def project_files( root ):
    """Path: content hash of every file of the project, without the agent's own .agentic folder."""
    files = {}

    for folder, dirs, names in os.walk( root ):
        if ".agentic" in dirs:
            dirs.remove( ".agentic" )

        for name in names:
            path = os.path.join( folder, name )

            with open( path, "rb" ) as f:
                files[os.path.relpath( path, root )] = hashlib.sha256( f.read() ).hexdigest()

    return files


def test_annotations_and_read_only_tools( isolated_env, tmp_path ):
    # The test hooks (debug_ tools) are not for clients and have no annotations.
    env = { k: v for k, v in isolated_env.items() if k != "AGENTIC_TEST_HOOKS" }
    client = StdioClient( [ KICAD_CLI, "mcp", "--stdio" ], env=env )

    try:
        client.initialize()
        listed = client.list_tools()
        tools = { t["name"]: t.get( "annotations" ) for t in listed }
        takes_project = { t["name"] for t in listed if "project" in t["inputSchema"].get( "properties", {} ) }

        for name, hints in tools.items():
            assert hints is not None and set( hints ) == HINTS, name
            assert all( isinstance( v, bool ) for v in hints.values() ), name
            assert not ( hints["readOnlyHint"] and hints["destructiveHint"] ), name

        for name in ( "file_delete", "sch_delete", "pcb_delete", "undo", "batch", "file_write" ):
            assert tools[name]["destructiveHint"], name

        for name in ( "pcb_drc", "sch_erc", "pcb_export", "project_open" ):
            assert not tools[name]["readOnlyHint"], name

        assert { n for n, h in tools.items() if h["openWorldHint"] } == { "docs_update", "pcm_catalog", "pcm_install" }

        # Documents for every program: a simulated circuit and, in a second project, a board.
        circuit = tmp_path / "rc"
        stage10.rc_lowpass( client, circuit )
        ok( client, "sim_analysis_set", { "command": ".ac dec 20 1 1Meg" } )
        ok( client, "sim_run" )

        board = tmp_path / "led"
        stage6.led_board( client, board )
        ok( client, "lib_create", { "type": "symbol", "name": "Syms" } )
        ok( client, "sym_create", { "library": "Syms", "name": "S1", "reference": "U", "value": "S1" } )
        ok( client, "lib_create", { "type": "footprint", "name": "Fps" } )
        ok( client, "fp_create", { "library": "Fps", "name": "F1" } )
        ok( client, "ds_create", { "file": "sheet.kicad_wks" } )
        gerbers = ok( client, "pcb_export", { "format": "gerbers" } )["files"]
        gerbers = [ f for f in gerbers if not f.endswith( ".gbrjob" ) ]
        ok( client, "gerber_load", { "files": gerbers } )
        ok( client, "docs_update", { "source": "file://" + os.path.abspath( os.path.join( DATA_DIR, "docs" ) ),
                                     "manuals": [ "pcbnew" ] } )

        symbol = { "library": "Syms", "symbol": "S1" }
        footprint = { "library": "Fps", "footprint": "F1" }
        sheet = { "file": "sheet.kicad_wks" }
        rc = { "project": str( circuit ) }

        # The arguments of the read-only tools that need some.
        arguments = {
            "calc_run": { "calculator": "track_width", "inputs": { "current": 1, "externalWidth": 1 } },
            "cvpcb_candidates": { "item": "R1" },
            "docs_page": { "id": "pcbnew#_zone_priority" },
            "docs_search": { "query": "zone" },
            "ds_capture": sheet, "ds_items": sheet, "ds_open": sheet,
            "file_read": { "path": "led.kicad_pro" },
            "footprint_info": { "id": stage6.FOOTPRINT },
            "footprint_search": { "query": "0603" },
            "fp_capture": footprint, "fp_check": footprint, "fp_get": footprint, "fp_list": { "library": "Fps" },
            "gerber_diff": { "a": 0, "b": 1 },
            "gerber_info": { "layer": 0 },
            "model3d_search": { "query": "resistor" },
            "pcm_catalog": { "repository": stage3.make_repository( tmp_path / "repo" ) },
            "sim_measure": dict( rc, vector="out", kind="max" ),
            "sim_model_get": dict( rc, item="R1" ),
            "sim_netlist": rc, "sim_plot_capture": dict( rc, vectors=[ "out" ] ),
            "sim_signal": dict( rc, vector="out" ), "sim_vectors": rc,
            "sym_capture": symbol, "sym_check": symbol, "sym_list": { "library": "Syms" },
            "symbol_info": { "id": "Device:R" },
            "symbol_search": { "query": "resistor" },
        }

        before = { root: project_files( root ) for root in ( circuit, board ) }

        for name in sorted( n for n, h in tools.items() if h["readOnlyHint"] ):
            args = dict( arguments.get( name, {} ) )

            # Naming a project makes it current, so every call names its own.
            if name in takes_project:
                args.setdefault( "project", str( board ) )

            result = client.call_tool( name, args )
            assert not result["isError"], f"{name}: {result['content']}"

            for root, files in before.items():
                assert project_files( root ) == files, f"{name} changed {root}"
    finally:
        client.close()
