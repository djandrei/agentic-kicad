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
