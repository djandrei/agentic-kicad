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
Library loading: a tool reads only the library it names, searches read every library without
keeping it, and the headless server creates the global library tables a fresh configuration lacks.
"""

import glob
import os
import shutil
import sys

import pytest

sys.path.insert( 0, os.path.dirname( __file__ ) )

from client import StdioClient  # noqa: E402
from conftest import DATA_DIR, KICAD_CLI  # noqa: E402


def ok( client, name, args=None ):
    result = client.call_tool( name, args or {} )
    assert not result["isError"], f"{name}: {result['content']}"
    return result["structuredContent"]


def loaded( client, kind ):
    return { row["name"] for row in ok( client, "lib_tables", { "type": kind } )[kind] if row["loaded"] }


@pytest.fixture
def two_libs_client( isolated_env, fixture_project ):
    """The libs fixture with a second copy of each library, added to the project tables as Other_*."""
    project = fixture_project( "libs" )
    shutil.copy( project / "Agentic_Amplifiers.kicad_sym", project / "Other_Amplifiers.kicad_sym" )
    shutil.copytree( project / "Agentic_Packages.pretty", project / "Other_Packages.pretty" )

    for table, old, new in ( ( "sym-lib-table", "Agentic_Amplifiers", "Other_Amplifiers" ),
                             ( "fp-lib-table", "Agentic_Packages", "Other_Packages" ) ):
        lines = ( project / table ).read_text().splitlines()
        row = next( line for line in lines if "(lib " in line )
        lines.insert( lines.index( row ) + 1, row.replace( old, new ) )
        ( project / table ).write_text( "\n".join( lines ) + "\n" )

    client = StdioClient( [ KICAD_CLI, "mcp", "--stdio", "--project", str( project ) ], env=isolated_env )
    client.initialize()
    yield client, project
    client.close()


def test_tools_read_only_the_library_they_name( two_libs_client ):
    client, _ = two_libs_client
    assert loaded( client, "symbol" ) == set()
    assert loaded( client, "footprint" ) == set()

    assert ok( client, "symbol_info", { "id": "Agentic_Amplifiers:OPA_Dual_SOIC8" } )["pins"] == 8
    assert loaded( client, "symbol" ) == { "Agentic_Amplifiers" }

    assert ok( client, "footprint_info", { "id": "Other_Packages:SOIC-8" } )["pads"] == 8
    assert loaded( client, "footprint" ) == { "Other_Packages" }

    ok( client, "sch_symbol_place", { "libId": "Other_Amplifiers:OPA_Dual_SOIC8", "position": { "x": 100, "y": 100 } } )
    assert loaded( client, "symbol" ) == { "Agentic_Amplifiers", "Other_Amplifiers" }

    ok( client, "pcb_footprint_place", { "footprint": "Other_Packages:SOIC-8", "position": { "x": 100, "y": 100 } } )
    assert loaded( client, "footprint" ) == { "Other_Packages" }


def test_searches_find_every_library_and_load_none( two_libs_client ):
    client, _ = two_libs_client

    symbols = ok( client, "symbol_search", { "query": "op amp dual 8 pin", "limit": 200 } )
    ids = [ r["id"] for r in symbols["results"] ]
    assert ids[:2] == [ "Agentic_Amplifiers:OPA_Dual_SOIC8", "Other_Amplifiers:OPA_Dual_SOIC8" ]
    assert "libraryErrors" not in symbols

    only = ok( client, "symbol_search", { "query": "op amp", "library": "Other_Amplifiers", "limit": 200 } )
    assert only["total"] > 0
    assert all( r["id"].startswith( "Other_Amplifiers:" ) for r in only["results"] )
    assert only["total"] * 2 == ok( client, "symbol_search", { "query": "op amp", "limit": 200 } )["total"]

    footprints = ok( client, "footprint_search", { "query": "soic 8 pin" } )
    assert [ r["id"] for r in footprints["results"][:2] ] == [ "Agentic_Packages:SOIC-8", "Other_Packages:SOIC-8" ]
    assert footprints["results"][0]["pads"] == 8

    assert loaded( client, "symbol" ) == set()
    assert loaded( client, "footprint" ) == set()


def test_erc_and_drc_read_the_libraries_of_the_design( two_libs_client ):
    client, _ = two_libs_client
    ok( client, "sch_symbol_place",
        { "libId": "Agentic_Amplifiers:OPA_Dual_SOIC8", "position": { "x": 100, "y": 100 } } )
    ok( client, "pcb_footprint_place", { "footprint": "Agentic_Packages:SOIC-8", "position": { "x": 100, "y": 100 } } )

    erc = ok( client, "sch_erc", { "severity": "all" } )
    assert not [ v for v in erc["violations"] if v["type"].startswith( "lib_symbol" ) ], erc["violations"]

    drc = ok( client, "pcb_drc", { "severity": "all" } )
    assert not [ v for v in drc["violations"] if v["type"].startswith( "lib_footprint" ) ], drc["violations"]

    assert loaded( client, "symbol" ) == { "Agentic_Amplifiers" }
    assert loaded( client, "footprint" ) == { "Agentic_Packages" }


def test_search_follows_a_library_changed_on_disk( two_libs_client ):
    client, project = two_libs_client
    assert ok( client, "symbol_search", { "query": "Renamed_Outside" } )["total"] == 0
    assert ok( client, "footprint_search", { "query": "Added_Outside" } )["total"] == 0

    library = project / "Other_Amplifiers.kicad_sym"
    library.write_text( library.read_text().replace( "OPA_Dual_SOIC8", "Renamed_Outside" ) )
    source = project / "Other_Packages.pretty" / "SOIC-8.kicad_mod"
    ( project / "Other_Packages.pretty" / "Added_Outside.kicad_mod" ).write_text(
            source.read_text().replace( '"SOIC-8"', '"Added_Outside"', 1 ) )

    symbols = ok( client, "symbol_search", { "query": "Renamed_Outside" } )
    assert [ r["id"] for r in symbols["results"] ] == [ "Other_Amplifiers:Renamed_Outside" ]
    footprints = ok( client, "footprint_search", { "query": "Added_Outside" } )
    assert [ r["id"] for r in footprints["results"] ] == [ "Other_Packages:Added_Outside" ]


def test_a_library_that_cannot_be_read_is_reported( two_libs_client ):
    client, project = two_libs_client
    ( project / "Other_Amplifiers.kicad_sym" ).write_text( "(not a symbol library" )

    result = ok( client, "symbol_search", { "query": "op amp" } )
    assert [ e["library"] for e in result["libraryErrors"] ] == [ "Other_Amplifiers" ]
    assert all( r["id"].startswith( "Agentic_Amplifiers:" ) for r in result["results"] )

    failed = client.call_tool( "symbol_info", { "id": "Other_Amplifiers:OPA_Dual_SOIC8" } )
    assert failed["isError"]
    assert "could not be read" in failed["content"][0]["text"]


@pytest.fixture
def stock_install( tmp_path ):
    """A stand-in for an AppImage ($APPDIR): the built program modules in usr/bin, and as stock
    data in share/kicad the fixture libraries and the two stock library tables that name them."""
    share = tmp_path / "appdir" / "share" / "kicad"
    ( share / "template" ).mkdir( parents=True )
    modules = tmp_path / "appdir" / "usr" / "bin"
    modules.mkdir( parents=True )
    build = os.path.dirname( os.path.dirname( os.path.abspath( KICAD_CLI ) ) )

    for module in glob.glob( os.path.join( build, "*", "_*.kiface" ) ):
        os.symlink( module, modules / os.path.basename( module ) )

    libs = os.path.join( DATA_DIR, "libs" )
    shutil.copy( os.path.join( libs, "Agentic_Amplifiers.kicad_sym" ), share )
    shutil.copytree( os.path.join( libs, "Agentic_Packages.pretty" ), share / "Agentic_Packages.pretty" )
    ( share / "template" / "sym-lib-table" ).write_text(
            '(sym_lib_table\n  (version 7)\n  (lib (name "Stock_Amplifiers")(type "KiCad")(uri "'
            + str( share / "Agentic_Amplifiers.kicad_sym" ) + '")(options "")(descr ""))\n)\n' )
    ( share / "template" / "fp-lib-table" ).write_text(
            '(fp_lib_table\n  (version 7)\n  (lib (name "Stock_Packages")(type "KiCad")(uri "'
            + str( share / "Agentic_Packages.pretty" ) + '")(options "")(descr ""))\n)\n' )
    return tmp_path / "appdir"


def start_fresh( fresh_env, stock_install, tmp_path ):
    env = dict( fresh_env )
    env["APPDIR"] = str( stock_install )
    # An AppImage does not run from a build folder: ctest's setting would send the search for the
    # program modules to build subfolders that the stand-in does not have.
    env.pop( "KICAD_RUN_FROM_BUILD_DIR", None )
    client = StdioClient( [ KICAD_CLI, "mcp", "--stdio" ], env=env )
    client.initialize()
    ok( client, "project_create", { "path": str( tmp_path / "fresh" ) } )
    return client


def stock_parts( client ):
    """A symbol and a footprint of the stock libraries, with the pins and pads they have: those of
    the stand-in, or those of KiCad's own libraries when the program under test is an AppImage,
    which sets APPDIR itself and so never sees the stand-in."""
    names = { row["name"] for row in ok( client, "lib_tables", { "type": "symbol" } )["symbol"] }

    if "Stock_Amplifiers" in names:
        return "Stock_Amplifiers:OPA_Dual_SOIC8", 8, "Stock_Packages:SOIC-8", 8

    return "Device:R", 2, "Resistor_SMD:R_0603_1608Metric", 2


def test_headless_creates_the_global_tables_a_fresh_configuration_lacks( fresh_env, stock_install, tmp_path ):
    assert not glob.glob( str( tmp_path / "config" / "*" / "*-lib-table" ) )

    client = start_fresh( fresh_env, stock_install, tmp_path )

    try:
        symbol, pins, footprint, pads = stock_parts( client )
        assert ok( client, "symbol_info", { "id": symbol } )["pins"] == pins
        assert ok( client, "footprint_info", { "id": footprint } )["pads"] == pads
        found = ok( client, "footprint_search", { "query": footprint.split( ":" )[1] } )["results"]
        assert footprint in [ r["id"] for r in found ]
        ok( client, "sch_symbol_place", { "libId": symbol, "position": { "x": 100, "y": 100 } } )
        erc = ok( client, "sch_erc", { "severity": "all" } )
        assert not [ v for v in erc["violations"] if v["type"].startswith( "lib_symbol" ) ], erc["violations"]
    finally:
        client.close()

    # The stand-in has no design block table; an installed KiCad may have one.
    created = { os.path.basename( p ) for p in glob.glob( str( tmp_path / "config" / "*" / "*-lib-table" ) ) }
    assert created >= { "fp-lib-table", "sym-lib-table" }


def test_headless_leaves_an_existing_global_table_alone( fresh_env, stock_install, tmp_path ):
    # A first run makes the configuration folder; then the user's own table replaces the created one.
    client = start_fresh( fresh_env, stock_install, tmp_path )

    try:
        symbol = stock_parts( client )[0]
        ok( client, "symbol_info", { "id": symbol } )
    finally:
        client.close()

    table = glob.glob( str( tmp_path / "config" / "*" / "sym-lib-table" ) )[0]
    own = "(sym_lib_table\n  (version 7)\n)\n"

    with open( table, "w" ) as f:
        f.write( own )

    shutil.rmtree( tmp_path / "fresh" )
    client = start_fresh( fresh_env, stock_install, tmp_path )

    try:
        failed = client.call_tool( "symbol_info", { "id": symbol } )
        assert failed["isError"] and "No symbol" in failed["content"][0]["text"]
    finally:
        client.close()

    with open( table ) as f:
        assert f.read() == own
