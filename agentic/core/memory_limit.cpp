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


#include <agentic/core/memory_limit.h>

#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace AGENTIC
{

namespace
{
    /// The number in a file that holds only that; nothing for "max" or a missing file.
    std::optional<uint64_t> number( const fs::path& aFile )
    {
        std::ifstream in( aFile );
        uint64_t      value = 0;
        return in >> value ? std::optional<uint64_t>( value ) : std::nullopt;
    }


    /// The value of a "key value" line; /proc/meminfo's keys end with a colon and its values are in kB.
    std::optional<uint64_t> field( const fs::path& aFile, const std::string& aKey )
    {
        std::ifstream in( aFile );
        std::string   line;

        while( std::getline( in, line ) )
        {
            if( line.rfind( aKey + " ", 0 ) == 0 )
                return std::stoull( line.substr( aKey.size() + 1 ) );
        }

        return std::nullopt;
    }


    /// What a cgroup and the groups above it leave: the least of limit - used, over those with a limit.
    void applyLimits( std::optional<uint64_t>& aAvailable, const fs::path& aMount, fs::path aGroup, const char* aLimit,
                      const char* aUsed, const char* aCache )
    {
        // In a container the path can be the host's, which is not mounted: then only the mount's
        // root, the container's own group, has the files.
        while( true )
        {
            const fs::path dir = aGroup.empty() ? aMount : aMount / aGroup;
            const auto     limit = number( dir / aLimit );
            const auto     used = number( dir / aUsed );

            if( limit && used )
            {
                const uint64_t cache = std::min( field( dir / "memory.stat", aCache ).value_or( 0 ), *used );
                const uint64_t inUse = *used - cache;
                const uint64_t left = *limit > inUse ? *limit - inUse : 0;
                aAvailable = std::min( aAvailable.value_or( left ), left );
            }

            if( aGroup.empty() )
                break;

            aGroup = aGroup.parent_path();
        }
    }
} // namespace


std::optional<uint64_t> AvailableMemory( const fs::path& aRoot )
{
    std::optional<uint64_t> available = field( aRoot / "proc/meminfo", "MemAvailable:" );

    if( available )
        *available *= 1024;

    // Lines are "id:controllers:/path"; cgroup v2 has the one with no controllers.
    std::ifstream groups( aRoot / "proc/self/cgroup" );
    std::string   line;

    while( std::getline( groups, line ) )
    {
        const size_t first = line.find( ':' );
        const size_t second = line.find( ':', first + 1 );

        if( first == std::string::npos || second == std::string::npos )
            continue;

        const std::string controllers = "," + line.substr( first + 1, second - first - 1 ) + ",";
        const fs::path    group = fs::path( line.substr( second + 1 ) ).relative_path();

        if( controllers == ",," )
        {
            applyLimits( available, aRoot / "sys/fs/cgroup", group, "memory.max", "memory.current", "inactive_file" );
        }
        else if( controllers.find( ",memory," ) != std::string::npos )
        {
            applyLimits( available, aRoot / "sys/fs/cgroup/memory", group, "memory.limit_in_bytes",
                         "memory.usage_in_bytes", "total_inactive_file" );
        }
    }

    return available;
}


namespace
{
    constexpr uint64_t MB = 1024 * 1024;
}


bool MEMORY_WATCH::Full()
{
    const std::optional<uint64_t> now = m_start ? AvailableMemory() : std::nullopt;

    if( !now || *now >= *m_start )
        return false;

    m_left = *now;
    m_used = *m_start - *now;
    return m_used > 64 * MB && m_left < 256 * MB + static_cast<uint64_t>( m_used * m_reserve );
}


std::string MEMORY_WATCH::Text() const
{
    return "it had taken " + std::to_string( m_used / MB ) + " MB and " + std::to_string( m_left / MB )
           + " MB were left";
}

} // namespace AGENTIC
