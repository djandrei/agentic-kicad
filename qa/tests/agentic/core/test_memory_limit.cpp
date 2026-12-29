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

#include <agentic/core/memory_limit.h>

#include <filesystem>
#include <fstream>
#include <map>
#include <unistd.h>

using namespace AGENTIC;
namespace fs = std::filesystem;

BOOST_AUTO_TEST_SUITE( MemoryLimit )


namespace
{
constexpr uint64_t MB = 1024 * 1024;

/// AvailableMemory() on a file system holding only the given files.
std::optional<uint64_t> available( const std::map<std::string, std::string>& aFiles )
{
    const fs::path root = fs::temp_directory_path() / ( "agentic_memory_" + std::to_string( getpid() ) );

    for( const auto& [name, text] : aFiles )
    {
        fs::create_directories( ( root / name ).parent_path() );
        std::ofstream( root / name ) << text;
    }

    const std::optional<uint64_t> result = AvailableMemory( root );
    fs::remove_all( root );
    return result;
}

const std::string MEMINFO = "MemTotal:       8388608 kB\nMemFree:         100 kB\nMemAvailable:    4194304 kB\n";
} // namespace


BOOST_AUTO_TEST_CASE( NoLimit )
{
    BOOST_CHECK( !available( {} ) );
    BOOST_CHECK_EQUAL( *available( { { "proc/meminfo", MEMINFO } } ), 4096 * MB );
    BOOST_CHECK_EQUAL( *available( { { "proc/meminfo", MEMINFO },
                                     { "proc/self/cgroup", "0::/a\n" },
                                     { "sys/fs/cgroup/a/memory.max", "max\n" },
                                     { "sys/fs/cgroup/a/memory.current", "1000\n" } } ),
                       4096 * MB );
}


BOOST_AUTO_TEST_CASE( ContainerLimit )
{
    // cgroup v2 in a container: its own group is the root.  Reclaimable cache counts as free.
    BOOST_CHECK_EQUAL( *available( { { "proc/meminfo", MEMINFO },
                                     { "proc/self/cgroup", "0::/\n" },
                                     { "sys/fs/cgroup/memory.max", std::to_string( 3000 * MB ) },
                                     { "sys/fs/cgroup/memory.current", std::to_string( 1000 * MB ) },
                                     { "sys/fs/cgroup/memory.stat",
                                       "anon 5\ninactive_file " + std::to_string( 200 * MB ) + "\n" } } ),
                       2200 * MB );

    // The limit can be on a group above; more than the limit in use leaves nothing.
    BOOST_CHECK_EQUAL( *available( { { "proc/meminfo", MEMINFO },
                                     { "proc/self/cgroup", "0::/pod/box\n" },
                                     { "sys/fs/cgroup/pod/memory.max", "1000" },
                                     { "sys/fs/cgroup/pod/memory.current", "2000" },
                                     { "sys/fs/cgroup/pod/box/memory.max", "max" },
                                     { "sys/fs/cgroup/pod/box/memory.current", "2000" } } ),
                       0 );

    // cgroup v1, with the host's path, which the container does not see.
    BOOST_CHECK_EQUAL( *available( { { "proc/meminfo", MEMINFO },
                                     { "proc/self/cgroup", "5:cpu,cpuacct:/x\n4:memory:/kubepods/x\n" },
                                     { "sys/fs/cgroup/memory/memory.limit_in_bytes", std::to_string( 2000 * MB ) },
                                     { "sys/fs/cgroup/memory/memory.usage_in_bytes", std::to_string( 500 * MB ) } } ),
                       1500 * MB );
}


BOOST_AUTO_TEST_SUITE_END()
