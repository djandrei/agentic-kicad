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


#ifndef AGENTIC_CHILD_PROCESS_H
#define AGENTIC_CHILD_PROCESS_H

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace AGENTIC
{

/**
 * A program that runs for one tool call.  It never outlives the server: the destructor kills it,
 * and on Linux the kernel does when the server dies by itself, SIGKILL included.  When memory runs
 * out, Linux ends this process before the server.
 *
 * Only for POSIX systems.  Start it on the main thread: Linux ties the child to the thread.
 */
class CHILD_PROCESS
{
public:
    /**
     * Start \a aArgs[0], a full path, with the arguments after it; no shell is involved.  It gets
     * this process's environment, no input, and none of its open files.
     *
     * @param aLog receives what the program prints.
     * @throws TOOL_ERROR when it cannot be started.
     */
    CHILD_PROCESS( const std::vector<std::string>& aArgs, const std::filesystem::path& aLog );
    ~CHILD_PROCESS();

    CHILD_PROCESS( const CHILD_PROCESS& ) = delete;
    CHILD_PROCESS& operator=( const CHILD_PROCESS& ) = delete;

    /// Nothing while it runs, then its exit code, or minus the number of the signal that ended it.
    std::optional<int> Result();

    /// Kill it, and wait until it is gone.
    void Kill();

private:
    int                m_pid = -1;
    std::optional<int> m_result;
};

} // namespace AGENTIC

#endif // AGENTIC_CHILD_PROCESS_H
