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
Designs far larger than the other tests': tools keep to their time limits and give answers a client
can take.  Found by Jigwork's cloud pilot of 2026.12.5.
"""

import json
import os
import sys
import uuid

import pytest

sys.path.insert( 0, os.path.dirname( __file__ ) )

from client import StdioClient  # noqa: E402
from conftest import KICAD_CLI  # noqa: E402
from test_stage6_pcb import ok  # noqa: E402

LAYERS = """(layers (0 "F.Cu" signal) (2 "B.Cu" signal) (13 "F.Paste" user) (5 "F.SilkS" user) (1 "F.Mask" user)
    (25 "Edge.Cuts" user) (31 "F.CrtYd" user) (35 "F.Fab" user))"""


def write_board( folder, parts, size ):
    """A project whose board has two-pad parts, each { reference, x, y, nets of pads 1 and 2 }."""
    nets = sorted( { net for part in parts for net in part[3] } )

    def uid():
        return f'(uuid "{uuid.uuid4()}")'

    def pad( number, x, net ):
        return ( f'(pad "{number}" smd rect (at {x} 0) (size 0.8 0.95) (layers "F.Cu" "F.Mask" "F.Paste") '
                 f'(net {nets.index( net ) + 1} "{net}") {uid()})' )

    lines = [ '(kicad_pcb (version 20241229) (generator "pcbnew") (generator_version "9.0")',
              '(general (thickness 1.6)) (paper "A2")', LAYERS, '(setup)', '(net 0 "")' ]
    lines += [ f'(net {i + 1} "{net}")' for i, net in enumerate( nets ) ]
    lines.append( f'(gr_rect (start 0 0) (end {size} {size}) (stroke (width 0.1) (type solid)) (fill no) '
                  f'(layer "Edge.Cuts") {uid()})' )

    for reference, x, y, ( net1, net2 ) in parts:
        lines.append( f'(footprint "Test:R_0603" (layer "F.Cu") {uid()} (at {x} {y}) '
                      f'(property "Reference" "{reference}" (at 0 -1.4 0) (layer "F.SilkS") {uid()} '
                      '(effects (font (size 1 1) (thickness 0.15)))) (attr smd) '
                      '(fp_rect (start -1.48 -0.73) (end 1.48 0.73) (stroke (width 0.05) (type solid)) (fill no) '
                      f'(layer "F.CrtYd") {uid()}) {pad( 1, -0.825, net1 )} {pad( 2, 0.825, net2 )})' )

    folder.mkdir()
    ( folder / f"{folder.name}.kicad_pcb" ).write_text( "\n".join( lines ) + ")\n" )
    ( folder / f"{folder.name}.kicad_pro" ).write_text(
            json.dumps( { "meta": { "filename": f"{folder.name}.kicad_pro", "version": 3 } } ) )


@pytest.fixture
def client( isolated_env ):
    client = StdioClient( [ KICAD_CLI, "mcp", "--stdio" ], env=isolated_env )
    client.initialize()
    yield client
    client.close()


SESSION = """(session pair.ses (base_design pair.dsn) (placement (resolution um 10)) (was_is)
  (routes (resolution um 10) (parser) (library_out)
    (network_out (net USB_P (wire (path F.Cu 2000 191750 -100000 191750 -300000))))))
"""


@pytest.mark.parametrize( "tool, arguments", [
    ( "pcb_autoplace", { "all": True } ),
    ( "pcb_route", { "from": "J1.1", "to": "J2.1" } ),
    ( "pcb_diff_pair_route", { "from": "J1.1", "to": "J2.1" } ),
    ( "pcb_import_session", { "session": "pair.ses" } ) ] )
def test_a_timeout_leaves_the_board_unchanged( client, tmp_path, tool, arguments ):
    """Every tool that takes timeoutSeconds keeps to it."""
    project = tmp_path / "pair"
    write_board( project, [ ( "J1", 20, 10, ( "USB_P", "USB_N" ) ), ( "J2", 20, 30, ( "USB_P", "USB_N" ) ) ], 40 )
    ( project / "pair.ses" ).write_text( SESSION )
    ok( client, "project_open", { "path": str( project ) } )
    before = ( project / "pair.kicad_pcb" ).read_text()

    result = client.call_tool( tool, dict( arguments, timeoutSeconds=1e-6 ) )
    assert result["isError"] and "timeoutSeconds passed" in result["content"][0]["text"], result
    assert result["structuredContent"] == { "cancelled": True, "timedOut": True }
    assert ( project / "pair.kicad_pcb" ).read_text() == before

    # The same call works when it has the time.
    ok( client, tool, dict( arguments, timeoutSeconds=60 ) )
    assert ( project / "pair.kicad_pcb" ).read_text() != before


def grid( count, pitch=4, per_row=40 ):
    """Resistors in rows, joined four to a net and all to GND."""
    return [ ( f"R{i + 1}", 5 + i % per_row * pitch, 5 + i // per_row * pitch, ( f"N{i // 4}", "GND" ) )
             for i in range( count ) ]


def text_of( client, tool, arguments ):
    result = client.call_tool( tool, arguments )
    assert not result["isError"], result["content"][0]["text"]
    return result["content"][0]["text"], result["structuredContent"]


def test_long_results_are_shortened( client, tmp_path ):
    """Clients refuse results that are too long, and the agent loses them."""
    project = tmp_path / "many"
    write_board( project, grid( 600 ), 170 )
    ok( client, "project_open", { "path": str( project ) } )
    LIMIT = 51000

    text, page = text_of( client, "pcb_query", { "type": "footprint", "limit": 500 } )
    shown = len( page["items"] )
    assert len( text ) < LIMIT and page["total"] == 600
    assert page["shortened"]["lists"]["items"] == { "shown": shown, "total": 500 }

    # Paging goes on where the list was cut.
    rest = text_of( client, "pcb_query", { "type": "footprint", "limit": 500, "offset": shown } )[1]
    assert not { i["kiid"] for i in page["items"] } & { i["kiid"] for i in rest["items"] }

    calls = [ { "tool": "pcb_move", "arguments": { "items": [ f"R{i + 1}" ], "delta": { "x": 0.5, "y": 0 } } }
              for i in range( 400 ) ]
    text, batch = text_of( client, "batch", { "calls": calls } )
    assert len( text ) < LIMIT and batch["shortened"]["lists"]["results"]["total"] == 400
    moved = text_of( client, "pcb_query", { "reference": "R400" } )[1]["items"][0]
    assert moved["position"]["x"] == 5 + 399 % 40 * 4 + 0.5

    # The saved report is whole.
    text, drc = text_of( client, "pcb_drc", { "refillZones": False, "output": "drc.json" } )
    report = json.loads( ( project / "drc.json" ).read_text() )
    assert len( text ) < LIMIT and "shortened" in drc
    assert drc["unconnectedCount"] == len( report["unconnected_items"] ) > len( drc["unconnected"] )


def test_drc_says_when_kicad_stopped_listing( client, tmp_path ):
    project = tmp_path / "tight"
    write_board( project, grid( 300, pitch=2.5 ), 110 )
    ok( client, "project_open", { "path": str( project ) } )

    drc = ok( client, "pcb_drc", { "refillZones": False } )
    assert drc["violationsByType"]["courtyards_overlap"] == 199
    assert drc["unconnectedCount"] == 499
    full = { kind for kind, count in drc["violationsByType"].items() if count == 199 }
    assert set( drc["limitReached"] ) == full | { "unconnected_items" }
    assert sum( drc["violationsByType"].values() ) == drc["violationCount"]

    ok( client, "pcb_delete", { "items": [ f"R{i + 1}" for i in range( 0, 300, 2 ) ] } )
    drc = ok( client, "pcb_drc", { "refillZones": False } )
    assert "courtyards_overlap" not in drc["violationsByType"] and "limitReached" not in drc
