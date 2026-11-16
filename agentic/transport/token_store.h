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

#ifndef AGENTIC_TOKEN_STORE_H
#define AGENTIC_TOKEN_STORE_H

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace AGENTIC
{

/// One bearer token the HTTP transport accepts.
struct TOKEN_INFO
{
    uint64_t                                             id = 0;
    std::string                                          name;
    std::string                                          value;
    std::chrono::system_clock::time_point                created;
    std::optional<std::chrono::system_clock::time_point> lastUsed; ///< Unset until it authenticates.
    uint64_t                                             requests = 0;
};


/**
 * The bearer tokens of one HTTP transport, kept in memory only.  Thread-safe: the connection
 * threads authenticate while the GUI thread lists, adds and removes tokens.  An empty store
 * accepts no token.
 */
class TOKEN_STORE
{
public:
    /// Add a new random token named \a aName.
    TOKEN_INFO Add( const std::string& aName );

    /// Add the token \a aValue named \a aName.
    TOKEN_INFO AddExisting( const std::string& aName, const std::string& aValue );

    /// Remove the token \a aId; false when there is none.  Its next request is refused.
    bool Remove( uint64_t aId );

    /// A copy of the tokens, oldest first.
    std::vector<TOKEN_INFO> List() const;

    /// True when \a aValue is a token of the store; records the use on that token.
    bool Authenticate( const std::string& aValue );

private:
    mutable std::mutex      m_mutex;
    std::vector<TOKEN_INFO> m_tokens;
    uint64_t                m_nextId = 1;
};

} // namespace AGENTIC

#endif // AGENTIC_TOKEN_STORE_H
