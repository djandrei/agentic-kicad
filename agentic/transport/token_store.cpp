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

#include <agentic/transport/token_store.h>
#include <agentic/transport/http_transport.h>

#include <algorithm>


namespace AGENTIC
{

namespace
{

    /// Compare without returning early on the first differing character.
    bool constantTimeEqual( const std::string& aA, const std::string& aB )
    {
        if( aA.size() != aB.size() )
            return false;

        unsigned char diff = 0;

        for( size_t i = 0; i < aA.size(); ++i )
            diff |= static_cast<unsigned char>( aA[i] ^ aB[i] );

        return diff == 0;
    }

} // namespace


TOKEN_INFO TOKEN_STORE::Add( const std::string& aName )
{
    return AddExisting( aName, GenerateToken() );
}


TOKEN_INFO TOKEN_STORE::AddExisting( const std::string& aName, const std::string& aValue )
{
    std::lock_guard<std::mutex> lock( m_mutex );

    TOKEN_INFO info;
    info.id = m_nextId++;
    info.name = aName;
    info.value = aValue;
    info.created = std::chrono::system_clock::now();
    m_tokens.push_back( info );
    return info;
}


bool TOKEN_STORE::Remove( uint64_t aId )
{
    std::lock_guard<std::mutex> lock( m_mutex );

    auto it = std::find_if( m_tokens.begin(), m_tokens.end(),
                            [aId]( const TOKEN_INFO& aInfo )
                            {
                                return aInfo.id == aId;
                            } );

    if( it == m_tokens.end() )
        return false;

    m_tokens.erase( it );
    return true;
}


std::vector<TOKEN_INFO> TOKEN_STORE::List() const
{
    std::lock_guard<std::mutex> lock( m_mutex );
    return m_tokens;
}


bool TOKEN_STORE::Authenticate( const std::string& aValue )
{
    std::lock_guard<std::mutex> lock( m_mutex );

    TOKEN_INFO* match = nullptr;

    // Every token is compared, so the time taken does not depend on which one matches.
    for( TOKEN_INFO& info : m_tokens )
    {
        if( constantTimeEqual( info.value, aValue ) )
            match = &info;
    }

    if( !match )
        return false;

    match->lastUsed = std::chrono::system_clock::now();
    match->requests++;
    return true;
}

} // namespace AGENTIC
