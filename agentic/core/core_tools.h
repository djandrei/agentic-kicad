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


#ifndef AGENTIC_CORE_TOOLS_H
#define AGENTIC_CORE_TOOLS_H

#include <nlohmann/json.hpp>

namespace AGENTIC
{

class AGENT_PROJECT;
class AGENT_SERVICES;

/// Project, file, history, log and project-settings tools (stage 2), group "project".
void RegisterProjectTools( AGENT_SERVICES& aServices );

/// Schema helper: an object schema with \a aProperties, \a aRequired and the optional
/// "project" argument every project tool takes.
nlohmann::json ProjectToolSchema( nlohmann::json aProperties, nlohmann::json aRequired = nlohmann::json::array() );

/// \a aProperties with the paging arguments of list tools: offset, limit (1 to 500, default 100).
nlohmann::json WithPageArgs( nlohmann::json aProperties );

/// The page of \a aItems that \a aArgs' offset and limit ask for (list results stay bounded).
nlohmann::json Page( const nlohmann::json& aItems, const nlohmann::json& aArgs );

/// Schema of the optional "output" argument of the checkers (ERC, DRC).
nlohmann::json ReportOutputSchema();

/**
 * The project-relative path in \a aArgs' "output", where a checker saves its JSON report;
 * empty when not given.  Call it before the check, so a bad path changes nothing.
 *
 * @throw TOOL_ERROR when it is outside the project, not a .json file, or the agent's own state.
 */
std::string ReportOutput( AGENT_PROJECT& aProject, const nlohmann::json& aArgs );

} // namespace AGENTIC

#endif // AGENTIC_CORE_TOOLS_H
