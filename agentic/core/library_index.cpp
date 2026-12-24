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

#include <agentic/core/agent_project.h>
#include <agentic/core/library_index.h>
#include <agentic/core/library_tools.h>
#include <agentic/protocol/registry.h>

#include <ki_exception.h>
#include <libraries/library_manager.h>
#include <string_utils.h>
#include <thread_pool.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <set>
#include <system_error>


namespace AGENTIC
{

namespace fs = std::filesystem;

namespace
{

    /// Changes when a library file, or a file of a library folder, is added, removed or written.
    /// Empty when there is nothing on disk to go by: the library is then read every time.
    std::string signature( const fs::path& aPath )
    {
        std::error_code ec;

        auto stamp = [&]( const fs::path& aFile ) -> uintmax_t
        {
            const auto      time = fs::last_write_time( aFile, ec );
            const uintmax_t size = fs::is_regular_file( aFile, ec ) ? fs::file_size( aFile, ec ) : 0;
            return static_cast<uintmax_t>( time.time_since_epoch().count() ) + size;
        };

        if( fs::is_regular_file( aPath, ec ) )
            return "file:" + std::to_string( stamp( aPath ) );

        if( !fs::is_directory( aPath, ec ) )
            return {};

        uintmax_t count = 0;
        uintmax_t sum = stamp( aPath );

        for( fs::directory_iterator it( aPath, ec ); !ec && it != fs::directory_iterator(); it.increment( ec ) )
        {
            ++count;
            sum += stamp( it->path() );
        }

        return "folder:" + std::to_string( count ) + ":" + std::to_string( sum );
    }

} // namespace


LIBRARY_INDEX::LIBRARY_INDEX( LIBRARY_TABLE_TYPE aType, READER aReader, ADAPTER_READER aAdapterReader ) :
        m_type( aType ),
        m_reader( std::move( aReader ) ),
        m_adapterReader( std::move( aAdapterReader ) )
{
}


void LIBRARY_INDEX::Visit( AGENT_PROJECT& aProject, const std::string& aOnlyLibrary, TOOL_CONTEXT& aContext,
                           nlohmann::json& aErrors, const VISITOR& aVisit )
{
    LIBRARY_MANAGER&   manager = aProject.Libraries();
    std::set<wxString> unique; // A project library hides a global one of the same name.

    for( const LIBRARY_TABLE_ROW* row : manager.Rows( m_type ) )
    {
        if( aOnlyLibrary.empty() || row->Nickname().ToStdString( wxConvUTF8 ) == aOnlyLibrary )
            unique.insert( row->Nickname() );
    }

    std::vector<wxString> names( unique.begin(), unique.end() );
    StrNumSort( names, CMP_T::IGNORE_CASE );

    /// A library of the tables, and what reading it gave when it had to be read.
    struct LIBRARY
    {
        wxString                 name;
        const LIBRARY_TABLE_ROW* row;
        wxString                 uri; ///< Expanded here: expanding reads project data.
        std::string              key;
        std::string              signature;
        std::vector<ITEM>        items;
        std::string              error;
    };

    std::vector<LIBRARY> libraries;
    std::vector<size_t>  toRead;

    for( const wxString& name : names )
    {
        std::optional<LIBRARY_TABLE_ROW*> row = manager.GetRow( m_type, name );

        if( !row || ( *row )->Disabled() )
            continue;

        LIBRARY library{ name, *row, {}, {}, {}, {}, {} };

        if( library.row->Type() == wxS( "KiCad" ) )
        {
            library.uri = LIBRARY_MANAGER::ExpandURI( library.row->URI(), aProject.KicadProject() );
            library.key = library.uri.ToStdString( wxConvUTF8 );
            library.signature = signature( fs::path( library.key ) );

            auto entry = m_libraries.find( library.key );

            if( entry == m_libraries.end() || library.signature.empty()
                || entry->second.signature != library.signature )
            {
                toRead.push_back( libraries.size() );
            }
        }

        libraries.push_back( std::move( library ) );
    }

    // Read on a few threads: each holds one parsed library at a time, so their number bounds
    // the memory the reading takes.
    if( !toRead.empty() )
    {
        thread_pool&                   pool = GetKiCadThreadPool();
        const size_t                   workers = std::min<size_t>( { 2, pool.get_thread_count(), toRead.size() } );
        std::atomic<size_t>            next( 0 );
        std::atomic<size_t>            done( 0 );
        std::atomic<bool>              stop( false );
        std::vector<std::future<void>> futures;

        for( size_t w = 0; w < workers; ++w )
        {
            futures.push_back( pool.submit_task(
                    [&]()
                    {
                        for( size_t i = next.fetch_add( 1 ); i < toRead.size() && !stop.load();
                             i = next.fetch_add( 1 ) )
                        {
                            LIBRARY& library = libraries[toRead[i]];

                            try
                            {
                                library.items = m_reader( *library.row, library.uri );
                            }
                            catch( const IO_ERROR& e )
                            {
                                library.error = e.Problem().ToStdString( wxConvUTF8 );
                            }

                            done.fetch_add( 1 );
                        }
                    } ) );
        }

        auto running = [&]()
        {
            return std::any_of( futures.begin(), futures.end(),
                                []( std::future<void>& aFuture )
                                {
                                    return aFuture.wait_for( std::chrono::milliseconds( 20 ) )
                                           != std::future_status::ready;
                                } );
        };

        while( running() )
        {
            aContext.Progress( static_cast<double>( done.load() ), static_cast<double>( toRead.size() ),
                               "reading the libraries" );

            if( aContext.IsCancelled() )
                stop.store( true );
        }

        for( std::future<void>& future : futures )
            future.get();

        if( stop.load() )
            throw TOOL_ERROR( "Cancelled while reading the libraries." );

        for( size_t index : toRead )
        {
            LIBRARY& library = libraries[index];

            if( library.error.empty() )
                m_libraries.insert_or_assign( library.key, ENTRY{ library.signature, std::move( library.items ) } );
            else
                m_libraries.erase( library.key );
        }
    }

    for( const LIBRARY& library : libraries )
    {
        auto failed = [&]( const std::string& aMessage )
        {
            aErrors.push_back( { { "library", library.name.ToStdString( wxConvUTF8 ) }, { "error", aMessage } } );
        };

        if( !library.error.empty() )
        {
            failed( library.error );
        }
        else if( !library.key.empty() )
        {
            aVisit( library.name, m_libraries.at( library.key ).items );
        }
        else
        {
            try
            {
                aVisit( library.name, m_adapterReader( LoadLibrary( aProject, m_type, library.name ), library.name ) );
            }
            catch( const TOOL_ERROR& e )
            {
                failed( e.what() );
            }
        }
    }
}

} // namespace AGENTIC
