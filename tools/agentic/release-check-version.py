#!/usr/bin/env python3
"""
Check that a release build reports its version through the MCP server's version tool: VERSION for
the server and 10.99.0-agentic-VERSION (any KiCad number) for KiCad.

    tools/agentic/release-check-version.py VERSION KICAD_CLI
"""

import os
import re
import sys
import tempfile

sys.path.insert( 0, os.path.join( os.path.dirname( os.path.abspath( __file__ ) ), "..", "..", "qa", "tests",
                                  "agentic_e2e" ) )

from client import StdioClient  # noqa: E402


def main( version, kicad_cli ):
    with tempfile.TemporaryDirectory() as config:
        client = StdioClient( [ kicad_cli, "mcp", "--stdio" ], env=dict( os.environ, KICAD_CONFIG_HOME=config ) )

        try:
            client.initialize()
            reported = client.call_tool( "version" )["structuredContent"]
        finally:
            client.close()

    print( f"server {reported['serverVersion']}, KiCad {reported['kicadVersion']}" )

    if reported["serverVersion"] != version:
        sys.exit( f"error: the server reports {reported['serverVersion']}, not {version}" )

    if not re.fullmatch( r"\d+\.\d+\.\d+-agentic-" + re.escape( version ), reported["kicadVersion"] ):
        sys.exit( f"error: unexpected KiCad version {reported['kicadVersion']}" )


if __name__ == "__main__":
    if len( sys.argv ) != 3:
        sys.exit( __doc__ )

    main( sys.argv[1], sys.argv[2] )
