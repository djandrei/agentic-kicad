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


#ifndef AGENTIC_MEMORY_LIMIT_H
#define AGENTIC_MEMORY_LIMIT_H

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace AGENTIC
{

/**
 * Bytes this process can still allocate before the system or its container (cgroup) runs out of
 * memory.  File caches the kernel would drop count as free.  Nothing where that is not known,
 * that is, outside Linux.
 *
 * @param aRoot is the root of the file system to read /proc and /sys from (for tests).
 */
std::optional<uint64_t> AvailableMemory( const std::filesystem::path& aRoot = "/" );


/**
 * Tells when a long piece of work is about to fill the memory: the kernel would kill the process,
 * and with it every open project.  Create it before the work starts.
 */
class MEMORY_WATCH
{
public:
    /// @param aReserve is the part of what the work used that has to stay free for its result.
    explicit MEMORY_WATCH( double aReserve ) :
            m_reserve( aReserve ),
            m_start( AvailableMemory() )
    {
    }

    /// Work that used little is not what fills the memory.
    bool Full();

    /// "it had taken 900 MB and 200 MB were left", as of the last Full().
    std::string Text() const;

private:
    double                  m_reserve;
    std::optional<uint64_t> m_start;
    uint64_t                m_used = 0;
    uint64_t                m_left = 0;
};

} // namespace AGENTIC

#endif // AGENTIC_MEMORY_LIMIT_H
