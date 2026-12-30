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
The STEP export runs in a process of its own: it can be stopped, leaves nothing behind, and does not
outlive the server.  What the file holds is tested in test_stage6_pcb.py.
"""

import json
import os
import re
import sys
import time
import uuid
from collections import Counter

import pytest

sys.path.insert( 0, os.path.dirname( __file__ ) )

from client import HttpClient, StdioClient  # noqa: E402
from conftest import KICAD_BIN, KICAD_CLI, start_http_server, stop  # noqa: E402
from test_stage6_pcb import fail, led_board, ok  # noqa: E402

STEP = { "format": "step", "output": "output/slow.step" }


def write_slow_board( folder ):
    """A board with so many holes that its export takes minutes."""
    def uid():
        return f'(uuid "{uuid.uuid4()}")'

    holes = [ f'(pad "" np_thru_hole circle (at {5 + i % 80 * 2} {5 + i // 80 * 2}) (size 1 1) (drill 1) '
              f'(layers "*.Cu" "*.Mask") {uid()})' for i in range( 6000 ) ]
    folder.mkdir()
    ( folder / "slow.kicad_pcb" ).write_text(
            '(kicad_pcb (version 20241229) (generator "pcbnew") (generator_version "9.0") (general (thickness 1.6)) '
            '(paper "A2") (layers (0 "F.Cu" signal) (2 "B.Cu" signal) (25 "Edge.Cuts" user)) (setup) (net 0 "") '
            f'(gr_rect (start 0 0) (end 170 160) (stroke (width 0.1) (type solid)) (fill no) (layer "Edge.Cuts") {uid()}) '
            f'(footprint "Test:HOLES" (layer "F.Cu") {uid()} (at 0 0) ' + "\n".join( holes ) + "))\n" )
    ( folder / "slow.kicad_pro" ).write_text( json.dumps( { "meta": { "filename": "slow.kicad_pro", "version": 3 } } ) )
    ( folder / "output" ).mkdir()
    ( folder / "output" / "slow.step" ).write_text( "an earlier export" )


def workers( temp ):
    """The export processes whose job is in the folder temp."""
    found = []

    for pid in filter( str.isdigit, os.listdir( "/proc" ) ):
        try:
            with open( f"/proc/{pid}/cmdline" ) as f:
                command = f.read()
        except OSError:
            continue

        if "--step-worker" in command and str( temp ) in command:
            found.append( int( pid ) )

    return found


def wait_for( condition, timeout ):
    end = time.monotonic() + timeout

    while not condition():
        assert time.monotonic() < end, "timed out"
        time.sleep( 0.05 )


@pytest.fixture
def slow( isolated_env, tmp_path ):
    """A server with the slow board open, its project folder and its folder for temporary files."""
    temp = tmp_path / "temp"
    temp.mkdir()
    write_slow_board( tmp_path / "slow" )
    client = StdioClient( [ KICAD_CLI, "mcp", "--stdio" ], env=dict( isolated_env, TMPDIR=str( temp ) ) )

    try:
        client.initialize()
        ok( client, "project_open", { "path": str( tmp_path / "slow" ) } )
        yield client, tmp_path / "slow", temp
    finally:
        client.proc.kill()
        client.proc.wait()


def check_nothing_left( client, project, temp ):
    # Answered once the export has ended: the process is gone a moment before its folder.
    assert ok( client, "pcb_query", { "type": "footprint" } )["total"] == 1
    assert workers( temp ) == [] and list( temp.glob( "agentic-step-*" ) ) == []
    assert ( project / "output" / "slow.step" ).read_text() == "an earlier export"
    assert os.listdir( project / "output" ) == [ "slow.step" ]


@pytest.mark.parametrize( "components", [ True, False ] )
def test_timeout_stops_the_export( slow, components ):
    client, project, temp = slow
    start = time.monotonic()
    result = client.call_tool( "pcb_export", dict( STEP, components=components, timeoutSeconds=2 ) )
    assert result["isError"] and result["structuredContent"]["timedOut"] is True
    assert time.monotonic() - start < 6
    check_nothing_left( client, project, temp )


@pytest.mark.parametrize( "components", [ True, False ] )
def test_cancel_stops_the_export( slow, components ):
    client, project, temp = slow
    client.send_raw( json.dumps( { "jsonrpc": "2.0", "id": "export", "method": "tools/call",
                                   "params": { "name": "pcb_export",
                                               "arguments": dict( STEP, components=components ) } } ) )
    wait_for( lambda: workers( temp ), 20 )
    client.notify( "notifications/cancelled", { "requestId": "export" } )
    wait_for( lambda: not workers( temp ), 5 )
    check_nothing_left( client, project, temp )


@pytest.mark.skipif( not sys.platform.startswith( "linux" ), reason="the kernel does this only on Linux" )
def test_the_export_ends_with_a_killed_server( slow ):
    client, _, temp = slow
    client.send_raw( json.dumps( { "jsonrpc": "2.0", "id": "export", "method": "tools/call",
                                   "params": { "name": "pcb_export", "arguments": STEP } } ) )
    wait_for( lambda: workers( temp ), 20 )
    client.proc.kill()
    client.proc.wait()
    wait_for( lambda: not workers( temp ), 5 )


def test_models_in_the_project_folder( isolated_env, tmp_path ):
    """The export works on a copy of the board elsewhere; ${KIPRJMOD} is still the project."""
    client = StdioClient( [ KICAD_CLI, "mcp", "--stdio" ], env=isolated_env )

    try:
        client.initialize()
        project = tmp_path / "led"
        led_board( client, project )
        ok( client, "pcb_export", { "format": "step" } )
        ( project / "part.step" ).write_text( ( project / "output" / "led.step" ).read_text() )
        ok( client, "lib_create", { "type": "footprint", "name": "Fps" } )
        ok( client, "fp_create", { "library": "Fps", "name": "PART" } )
        ok( client, "fp_model_set", { "library": "Fps", "footprint": "PART",
                                      "models": [ { "path": "${KIPRJMOD}/part.step" } ] } )
        ok( client, "pcb_footprint_place", { "footprint": "Fps:PART", "reference": "M1",
                                             "position": { "x": 105, "y": 105 } } )
        result = ok( client, "pcb_export", { "format": "step" } )
        assert not [ m for m in result.get( "messages", [] ) if "M1" in m["text"] or "part.step" in m["text"] ]
        assert "'M1'" in ( project / "output" / "led.step" ).read_text()
    finally:
        client.close()


def test_components_left_out( isolated_env, tmp_path ):
    """components: false and excludeComponents leave models out, do not read them, and change nothing about
    the board."""
    project = tmp_path / "plate"
    step = project / "output" / "plate.step"
    project.mkdir()

    def uid():
        return f'(uuid "{uuid.uuid4()}")'

    def rect( start, end ):
        return ( f'(gr_rect (start {start}) (end {end}) (stroke (width 0.1) (type solid)) (fill no) '
                 f'(layer "Edge.Cuts") {uid()})' )

    ( project / "plate.kicad_pcb" ).write_text(
            '(kicad_pcb (version 20241229) (generator "pcbnew") (generator_version "9.0") (general (thickness 1.6)) '
            '(paper "A4") (layers (0 "F.Cu" signal) (2 "B.Cu" signal) (25 "Edge.Cuts" user)) (setup) (net 0 "") '
            + rect( "20 20", "60 50" ) + rect( "30 30", "35 38" )
            + f'(footprint "Test:PART" (layer "F.Cu") {uid()} (at 50 40) '
              f'(property "Reference" "U1" (at 0 0 0) (layer "F.Cu") {uid()}) '
              f'(pad "1" thru_hole circle (at -2 0) (size 2 2) (drill 1) (layers "*.Cu" "*.Mask") {uid()}) '
              f'(pad "" np_thru_hole circle (at 2 0) (size 3 3) (drill 3) (layers "*.Cu" "*.Mask") {uid()}) '
              '(model "${KIPRJMOD}/part.step" (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0))))'
              f'(footprint "Test:BARE" (layer "F.Cu") {uid()} (at 25 25) '
              f'(property "Reference" "H1" (at 0 0 0) (layer "F.Cu") {uid()}))'
              f'(footprint "Test:WRL" (layer "F.Cu") {uid()} (at 25 45) '
              f'(property "Reference" "U2" (at 0 0 0) (layer "F.Cu") {uid()}) '
              '(model "${KIPRJMOD}/missing.wrl" (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) (rotate (xyz 0 0 0))))'
              f'(footprint "Test:BODY" (layer "F.Cu") {uid()} (at 45 27) '
              f'(property "Reference" "U3" (at 0 0 0) (layer "F.Cu") {uid()}) '
              f'(pad "1" smd rect (at 0 0) (size 4 3) (layers "F.Cu" "F.Mask") {uid()}) '
              f'(model (type extruded) {uid()} (hide no) (overall_height 2) (body_pcb_gap 0) (layer pad_bbox) '
              '(material plastic) (color unspecified) (offset (xyz 0 0 0)) (scale (xyz 1 1 1)) '
              '(rotate (xyz 0 0 0)))))\n' )
    ( project / "plate.kicad_pro" ).write_text(
            json.dumps( { "meta": { "filename": "plate.kicad_pro", "version": 3 } } ) )

    def geometry():
        """Every point of the file with how often it occurs, and the number of round holes' faces."""
        text = step.read_text()
        points = Counter( re.findall( r"CARTESIAN_POINT\('[^']*',\([^()]*\)\)", text ) )
        return points, text.count( "CYLINDRICAL_SURFACE(" ), text

    client = StdioClient( [ KICAD_CLI, "mcp", "--stdio" ], env=isolated_env )

    try:
        client.initialize()
        ok( client, "project_open", { "path": str( project ) } )
        alone = { "format": "step", "components": False }

        # The model is no STEP file, and another is missing: both would be reported if they were looked at.
        ( project / "part.step" ).write_text( "not a STEP file" )
        with_problems = ok( client, "pcb_export", { "format": "step" } )
        assert with_problems["complete"] is False and with_problems["withoutModel"] == [ "H1" ]
        assert "components" not in with_problems
        result = ok( client, "pcb_export", alone )
        assert result == { "complete": True, "components": False, "files": [ "output/plate.step" ] }
        board, holes, text = geometry()
        assert holes >= 2 and "'U1'" not in text and "U3" not in text

        # With a model that works, the file holds the same board and the component.
        ( project / "part.step" ).write_text( text )
        assert "withoutModel" in ok( client, "pcb_export", { "format": "step", "components": True } )
        full, full_holes, text = geometry()
        assert "'U1'" in text and "U3" in text and full_holes == 2 * holes
        assert not board - full and full.total() > board.total()

        ok( client, "pcb_export", alone )
        assert geometry()[:2] == ( board, holes )

        # Only chosen components: U1 stays, the missing model of U2 is not looked for.
        saved = ( project / "plate.kicad_pcb" ).read_text()
        chosen = ok( client, "pcb_export", { "format": "step", "excludeComponents": [ "U2", "H?" ] } )
        assert chosen == { "complete": True, "withoutModel": [], "excluded": [ "H1", "U2" ],
                           "files": [ "output/plate.step" ] }
        assert geometry()[:2] == ( full, full_holes )

        # The other way round, and with all of them: the board alone. The next export has them again.
        assert ok( client, "pcb_export", { "format": "step", "excludeComponents": [ "U1", "U3" ] } )["complete"] is False
        assert geometry()[:2] == ( board, holes )
        every = ok( client, "pcb_export", { "format": "step", "excludeComponents": [ "*" ] } )
        assert every["complete"] is True and every["excluded"] == [ "H1", "U1", "U2", "U3" ]
        assert geometry()[:2] == ( board, holes )
        assert "excluded" not in ok( client, "pcb_export", { "format": "step", "excludeComponents": [] } )
        assert geometry()[:2] == ( full, full_holes )
        assert ( project / "plate.kicad_pcb" ).read_text() == saved

        assert "matches U9" in fail( client, "pcb_export", { "format": "step", "excludeComponents": [ "U1", "U9" ] } )
        assert "already" in fail( client, "pcb_export", dict( alone, excludeComponents=[ "U1" ] ) )
        assert "excludeComponents is only for step" in fail( client, "pcb_export",
                                                             { "format": "pdf", "excludeComponents": [ "U1" ] } )

        for value in ( True, False ):
            assert "components is only for step" in fail( client, "pcb_export",
                                                          { "format": "drill", "components": value } )
    finally:
        client.close()


@pytest.mark.skipif( not os.environ.get( "DISPLAY" ), reason="needs a display (run under xvfb-run)" )
def test_export_from_the_viewer_mode( isolated_env, tmp_path ):
    """The viewer mode is another program, and has to find kicad-cli."""
    proc, url, token = start_http_server( [ KICAD_BIN, "--mcp-port", "0" ], isolated_env )

    try:
        client = HttpClient( url, token )
        client.initialize()
        led_board( client, tmp_path / "led" )
        assert ok( client, "pcb_export", { "format": "step" } )["files"] == [ "output/led.step" ]
    finally:
        stop( proc )
