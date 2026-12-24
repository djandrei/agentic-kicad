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

#ifndef AGENTIC_LIBRARY_INDEX_H
#define AGENTIC_LIBRARY_INDEX_H

#include <functional>
#include <map>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include <libraries/library_table.h>

class LIBRARY_MANAGER_ADAPTER;

namespace AGENTIC
{

class AGENT_PROJECT;
class TOOL_CONTEXT;

/**
 * What the search tools know of the libraries of one type: for each library, a short record
 * of each item.
 *
 * A search looks at every library in the tables, and KiCad's stock libraries take gigabytes
 * once loaded.  So a native library (table type "KiCad") is read here with a plugin of its
 * own, which is released as soon as the records are made; the library is loaded into the
 * project's adapter only when a tool uses one of its items (LoadLibrary()).  The records are
 * kept, and made again when the library's file or folder has changed on disk.
 *
 * A library of another kind (database, HTTP, another program's format) is read through the
 * project's adapter, which keeps it loaded, on every search: nothing on disk says when its
 * content changes.
 */
class LIBRARY_INDEX
{
public:
    /// What a search needs of one library item.
    struct ITEM
    {
        std::string    name;
        std::string    keywords;
        std::string    description; ///< And any other text the search matches (footprint filters).
        int            count = 0;   ///< Pins or pads.
        nlohmann::json summary;     ///< The item as search results show it.
    };

    /// Read every item of the native library at \a aUri.  @throw IO_ERROR when it cannot be read.
    using READER = std::function<std::vector<ITEM>( const LIBRARY_TABLE_ROW& aRow, const wxString& aUri )>;

    /// Every item of a library that the adapter has loaded.
    using ADAPTER_READER =
            std::function<std::vector<ITEM>( LIBRARY_MANAGER_ADAPTER& aAdapter, const wxString& aLibrary )>;

    using VISITOR = std::function<void( const wxString& aLibrary, const std::vector<ITEM>& aItems )>;

    LIBRARY_INDEX( LIBRARY_TABLE_TYPE aType, READER aReader, ADAPTER_READER aAdapterReader );

    /**
     * Call \a aVisit for each enabled library the project sees (only \a aOnlyLibrary when that
     * is not empty), in the order of their names.  Libraries that are read report progress
     * (D10) and honour a cancel; those that cannot be read are listed in \a aErrors as
     * {library, error} and not visited.
     *
     * @throw TOOL_ERROR when cancelled.
     */
    void Visit( AGENT_PROJECT& aProject, const std::string& aOnlyLibrary, TOOL_CONTEXT& aContext,
                nlohmann::json& aErrors, const VISITOR& aVisit );

private:
    struct ENTRY
    {
        std::string       signature; ///< Of the file or folder when the items were read.
        std::vector<ITEM> items;
    };

    LIBRARY_TABLE_TYPE           m_type;
    READER                       m_reader;
    ADAPTER_READER               m_adapterReader;
    std::map<std::string, ENTRY> m_libraries; ///< By expanded URI.
};

} // namespace AGENTIC

#endif // AGENTIC_LIBRARY_INDEX_H
