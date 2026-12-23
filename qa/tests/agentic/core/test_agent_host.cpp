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

#include <filesystem>
#include <fstream>
#include <thread>

#include <wx/utils.h>

#include <agentic/core/agent_host.h>
#include <agentic/core/fetch.h>
#include <agentic/core/main_queue.h>

#include "test_helpers.h"

using namespace AGENTIC;
using namespace AGENTIC_QA;


namespace
{

JSON callTool( AGENT_HOST& aHost, int aId, const std::string& aName )
{
    auto channel = std::make_shared<CAPTURE_CHANNEL>();
    aHost.Server().Submit( Request( aId, "tools/call", JSON{ { "name", aName }, { "arguments", JSON::object() } } ),
                           channel );
    return channel->Wait( 1 ).at( 0 );
}

/// Sets AGENTIC_CAPABILITIES_OFF for one test and removes it again.
struct CAPABILITIES_OFF_VARIABLE
{
    explicit CAPABILITIES_OFF_VARIABLE( const std::string& aValue )
    {
        wxSetEnv( wxS( "AGENTIC_CAPABILITIES_OFF" ), wxString::FromUTF8( aValue ) );
    }

    ~CAPABILITIES_OFF_VARIABLE() { wxUnsetEnv( wxS( "AGENTIC_CAPABILITIES_OFF" ) ); }
};


std::set<std::string> toolNames( AGENT_HOST& aHost )
{
    std::set<std::string> names;

    for( const TOOL_DEF& tool : aHost.Tools().Tools() )
        names.insert( tool.name );

    return names;
}

} // namespace


BOOST_AUTO_TEST_SUITE( AgenticHost )


BOOST_AUTO_TEST_CASE( VersionAndStatus )
{
    AGENT_HOST host( AGENT_HOST::MODE::HEADLESS, nullptr, DirectExecutor() );
    auto       channel = std::make_shared<CAPTURE_CHANNEL>();
    host.Server().Submit( InitializeRequest(), channel );

    JSON version = callTool( host, 2, "version" );
    BOOST_CHECK_EQUAL( version["result"]["structuredContent"]["server"], "agentic-kicad" );
    BOOST_CHECK( !version["result"]["structuredContent"]["kicadVersion"].get<std::string>().empty() );
    BOOST_CHECK_EQUAL( version["result"]["structuredContent"]["protocolVersion"], "2025-06-18" );

    JSON status = callTool( host, 3, "status" );
    BOOST_CHECK_EQUAL( status["result"]["structuredContent"]["mode"], "headless" );
    BOOST_CHECK_EQUAL( status["result"]["structuredContent"]["paused"], false );
    BOOST_CHECK_EQUAL( status["result"]["structuredContent"]["client"], "qa" );
    BOOST_CHECK( status["result"]["structuredContent"]["providers"].empty() );
}


BOOST_AUTO_TEST_CASE( PauseBlocksToolsButNotStatus )
{
    AGENT_HOST host( AGENT_HOST::MODE::VIEWER, nullptr, DirectExecutor() );
    auto       channel = std::make_shared<CAPTURE_CHANNEL>();
    host.Server().Submit( InitializeRequest(), channel );

    host.Tools().Add( { "work", "Does work", "project", JSON{ { "type", "object" } }, []( const JSON&, TOOL_CONTEXT& )
                        {
                            return TOOL_RESULT::Text( "done" );
                        } } );

    host.SetPaused( true );
    JSON blocked = callTool( host, 2, "work" );
    BOOST_CHECK_EQUAL( blocked["result"]["isError"], true );
    BOOST_CHECK_EQUAL( blocked["result"]["structuredContent"]["paused"], true );

    JSON status = callTool( host, 3, "status" );
    BOOST_CHECK_EQUAL( status["result"]["isError"], false );
    BOOST_CHECK_EQUAL( status["result"]["structuredContent"]["paused"], true );
    BOOST_CHECK_EQUAL( status["result"]["structuredContent"]["mode"], "viewer" );

    host.SetPaused( false );
    JSON resumed = callTool( host, 4, "work" );
    BOOST_CHECK_EQUAL( resumed["result"]["isError"], false );
}


BOOST_AUTO_TEST_CASE( ParseCapabilitiesOff )
{
    using SET = std::set<std::string>;

    BOOST_CHECK( AGENT_HOST::ParseCapabilitiesOff( "" ) == SET{} );
    BOOST_CHECK( AGENT_HOST::ParseCapabilitiesOff( "network" ) == SET{ "network" } );
    BOOST_CHECK( AGENT_HOST::ParseCapabilitiesOff( " network , foo,, " ) == SET{ "network" } );
    BOOST_CHECK( AGENT_HOST::ParseCapabilitiesOff( ",network,network," ) == SET{ "network" } );

    BOOST_CHECK( AGENT_HOST::ParseCapabilitiesOff( "code" ) == SET{ "code" } );
    BOOST_CHECK( ( AGENT_HOST::ParseCapabilitiesOff( " network , code " ) == SET{ "code", "network" } ) );
    BOOST_CHECK( AGENT_HOST::ParseCapabilitiesOff( "foo" ) == SET{} );
}


BOOST_AUTO_TEST_CASE( CodeOffIsReportedAndRemovesNothing )
{
    std::set<std::string> everything;

    {
        AGENT_HOST host( AGENT_HOST::MODE::HEADLESS, nullptr, DirectExecutor() );
        everything = toolNames( host );
    }

    CAPABILITIES_OFF_VARIABLE variable( "code" );
    AGENT_HOST                host( AGENT_HOST::MODE::HEADLESS, nullptr, DirectExecutor() );

    BOOST_CHECK( host.CapabilitiesOff() == std::set<std::string>{ "code" } );
    BOOST_CHECK( toolNames( host ) == everything );
}


BOOST_AUTO_TEST_CASE( NetworkOffRemovesTheDownloadingTools )
{
    const std::set<std::string> networkTools = { "pcm_catalog", "pcm_install", "docs_update" };
    std::set<std::string>       everything;

    {
        AGENT_HOST host( AGENT_HOST::MODE::HEADLESS, nullptr, DirectExecutor() );
        everything = toolNames( host );

        for( const std::string& name : networkTools )
            BOOST_CHECK( everything.count( name ) );

        auto channel = std::make_shared<CAPTURE_CHANNEL>();
        host.Server().Submit( InitializeRequest(), channel );
        BOOST_CHECK( callTool( host, 2, "status" )["result"]["structuredContent"]["capabilitiesOff"].empty() );
    }

    {
        CAPABILITIES_OFF_VARIABLE variable( "network,foo" );
        AGENT_HOST                host( AGENT_HOST::MODE::HEADLESS, nullptr, DirectExecutor() );

        BOOST_CHECK( host.CapabilitiesOff() == std::set<std::string>{ "network" } );

        std::set<std::string> expected = everything;

        for( const std::string& name : networkTools )
            expected.erase( name );

        BOOST_CHECK( toolNames( host ) == expected );

        auto channel = std::make_shared<CAPTURE_CHANNEL>();
        host.Server().Submit( InitializeRequest(), channel );

        JSON call = callTool( host, 2, "pcm_catalog" );
        BOOST_CHECK_EQUAL( call["error"]["message"], "Unknown tool: pcm_catalog" );

        JSON status = callTool( host, 3, "status" );
        BOOST_CHECK_EQUAL( status["result"]["structuredContent"]["capabilitiesOff"], JSON::array( { "network" } ) );

        // Any download path refuses before connecting; local files can still be read.
        BOOST_CHECK_EXCEPTION( Fetch( "https://example.invalid/index.json", 1000 ), TOOL_ERROR,
                               []( const TOOL_ERROR& aError )
                               {
                                   return std::string( aError.what() ).find( "switched off" ) != std::string::npos;
                               } );

        const std::filesystem::path file = std::filesystem::temp_directory_path() / "kicad_qa_agentic_fetch.txt";
        std::ofstream( file ) << "local";
        BOOST_CHECK_EQUAL( Fetch( "file://" + file.string(), 1000 ), "local" );
        std::filesystem::remove( file );
    }

    // Unset again: every tool is back, and Fetch() connects (port 1 on the loopback refuses it).
    AGENT_HOST host( AGENT_HOST::MODE::HEADLESS, nullptr, DirectExecutor() );
    BOOST_CHECK( toolNames( host ) == everything );
    BOOST_CHECK( host.CapabilitiesOff().empty() );
    BOOST_CHECK_EXCEPTION( Fetch( "http://127.0.0.1:1/index.json", 1000 ), TOOL_ERROR,
                           []( const TOOL_ERROR& aError )
                           {
                               return std::string( aError.what() ).find( "failed" ) != std::string::npos;
                           } );
}


BOOST_AUTO_TEST_CASE( InstructionsMentionTheLoop )
{
    std::string text = AGENT_HOST::Instructions();
    BOOST_CHECK( text.find( "project_open" ) != std::string::npos );
    BOOST_CHECK( text.find( "millimetres" ) != std::string::npos );
}


BOOST_AUTO_TEST_CASE( MainQueueRunsPostedWorkInOrder )
{
    MAIN_QUEUE  queue;
    std::string order;

    std::thread poster(
            [&]()
            {
                queue.Post(
                        [&]()
                        {
                            order += "a";
                        } );
                queue.Post(
                        [&]()
                        {
                            order += "b";
                        } );
            } );
    poster.join();

    BOOST_CHECK_EQUAL( queue.RunPending( std::chrono::milliseconds( 100 ) ), 2 );
    BOOST_CHECK_EQUAL( order, "ab" );

    // Empty queue: returns after the wait, or at once when woken
    queue.Wake();
    BOOST_CHECK_EQUAL( queue.RunPending( std::chrono::seconds( 5 ) ), 0 );
}


BOOST_AUTO_TEST_SUITE_END()
