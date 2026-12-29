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

} // namespace AGENTIC

#endif // AGENTIC_MEMORY_LIMIT_H
