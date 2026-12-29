/*
 * This program source code file is part of KiCad, a free EDA CAD application.
 *
 * Copyright The KiCad Developers, see AUTHORS.txt for contributors.
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 3
 * of the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <boost/test/unit_test.hpp>

#include <agentic/core/child_process.h>

#include <chrono>
#include <csignal>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <thread>
#include <unistd.h>

using namespace AGENTIC;
namespace fs = std::filesystem;


namespace
{

struct LOG_FIXTURE
{
    ~LOG_FIXTURE() { fs::remove( m_log ); }

    int run( const std::string& aScript )
    {
        CHILD_PROCESS child( { "/bin/sh", "-c", aScript }, m_log );

        for( int i = 0; i < 500 && !child.Result(); ++i )
            std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );

        return child.Result().value_or( -1000 );
    }

    std::string log() const
    {
        std::ostringstream text;
        text << std::ifstream( m_log ).rdbuf();
        return text.str();
    }

    fs::path m_log = fs::temp_directory_path() / ( "agentic_child_" + std::to_string( getpid() ) );
};

} // namespace


BOOST_FIXTURE_TEST_SUITE( ChildProcess, LOG_FIXTURE )


BOOST_AUTO_TEST_CASE( ResultAndOutput )
{
    BOOST_CHECK_EQUAL( run( "echo out; echo err >&2; exit 3" ), 3 );
    BOOST_CHECK_EQUAL( log(), "out\nerr\n" );
    BOOST_CHECK_EQUAL( run( "kill -TERM $$" ), -SIGTERM );
}


BOOST_AUTO_TEST_CASE( MissingProgram )
{
    CHILD_PROCESS child( { "/no/such/program" }, m_log );

    while( !child.Result() )
        std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );

    BOOST_CHECK_EQUAL( *child.Result(), 127 );
}


BOOST_AUTO_TEST_CASE( KillEndsIt )
{
    CHILD_PROCESS child( { "/bin/sleep", "60" }, m_log );
    BOOST_CHECK( !child.Result() );
    child.Kill();
    BOOST_CHECK_EQUAL( child.Result().value_or( 0 ), -SIGKILL );
}


#ifdef __linux__
BOOST_AUTO_TEST_CASE( GetsNoOpenFiles )
{
    int pipe[2];
    BOOST_REQUIRE_EQUAL( ::pipe( pipe ), 0 );
    BOOST_CHECK_EQUAL( run( "test ! -e /proc/$$/fd/" + std::to_string( pipe[0] ) + " && test ! -e /proc/$$/fd/"
                            + std::to_string( pipe[1] ) ),
                       0 );
    BOOST_CHECK_EQUAL( run( "test $(cat /proc/$$/oom_score_adj) = 1000" ), 0 );
    ::close( pipe[0] );
    ::close( pipe[1] );
}
#endif


BOOST_AUTO_TEST_SUITE_END()
