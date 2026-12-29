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


#include <agentic/core/child_process.h>
#include <agentic/protocol/registry.h>

#ifndef _WIN32

#include <cerrno>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>

#ifdef __linux__
#include <sys/prctl.h>
#include <sys/syscall.h>
#endif

extern char** environ;


namespace AGENTIC
{

CHILD_PROCESS::CHILD_PROCESS( const std::vector<std::string>& aArgs, const std::filesystem::path& aLog )
{
    // All of this before fork(): the child of a process with threads may only make system calls.
    std::vector<char*> args;

    for( const std::string& arg : aArgs )
        args.push_back( const_cast<char*>( arg.c_str() ) );

    args.push_back( nullptr );

    const std::string log = aLog.string();
    const long        maxFiles = ::sysconf( _SC_OPEN_MAX );
    const pid_t       server = ::getpid();

    m_pid = ::fork();

    if( m_pid < 0 )
    {
        const int error = errno;
        throw TOOL_ERROR( "Cannot start " + aArgs[0] + ": " + std::strerror( error ) );
    }

    if( m_pid > 0 )
        return;

#ifdef __linux__
    ::prctl( PR_SET_PDEATHSIG, SIGKILL );

    // The server died before the line above.
    if( ::getppid() != server )
        ::_exit( 127 );

    if( const int score = ::open( "/proc/self/oom_score_adj", O_WRONLY ); score >= 0 )
    {
        [[maybe_unused]] ssize_t written = ::write( score, "1000", 4 );
        ::close( score );
    }
#else
    (void) server;
#endif

    ::signal( SIGINT, SIG_DFL );
    ::signal( SIGTERM, SIG_DFL );

    const int in = ::open( "/dev/null", O_RDONLY );
    const int out = ::open( log.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600 );

    if( in < 0 || out < 0 || ::dup2( in, STDIN_FILENO ) < 0 || ::dup2( out, STDOUT_FILENO ) < 0
        || ::dup2( out, STDERR_FILENO ) < 0 )
    {
        ::_exit( 127 );
    }

    // Among them the server's port and its clients' connections.
    bool closed = false;

#ifdef SYS_close_range
    closed = ::syscall( SYS_close_range, 3U, ~0U, 0U ) == 0;
#endif

    for( int fd = 3; !closed && fd < maxFiles; ++fd )
        ::close( fd );

    ::execve( args[0], args.data(), environ );
    ::_exit( 127 );
}


CHILD_PROCESS::~CHILD_PROCESS()
{
    Kill();
}


std::optional<int> CHILD_PROCESS::Result()
{
    if( m_result )
        return m_result;

    int         status = 0;
    const pid_t pid = ::waitpid( m_pid, &status, WNOHANG );

    if( pid == m_pid )
        m_result = WIFEXITED( status ) ? WEXITSTATUS( status ) : -WTERMSIG( status );
    else if( pid < 0 && errno != EINTR )
        m_result = 127;

    return m_result;
}


void CHILD_PROCESS::Kill()
{
    if( Result() )
        return;

    ::kill( m_pid, SIGKILL );
    int status = 0;

    while( ::waitpid( m_pid, &status, 0 ) < 0 && errno == EINTR )
    {
    }

    m_result = -SIGKILL;
}

} // namespace AGENTIC

#endif // _WIN32
