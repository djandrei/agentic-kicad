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


#ifndef AGENTIC_STEP_EXPORT_H
#define AGENTIC_STEP_EXPORT_H

#include <agentic/protocol/registry.h>

#include <filesystem>
#include <set>
#include <string>

class BOARD;
class REPORTER;

namespace AGENTIC
{
class AGENT_PROJECT;

/**
 * Write the board to \a aFile, with kicad-cli's defaults, and its components' 3D models when
 * \a aComponents is set; without it no model is loaded.  Neither are those of the components whose
 * reference is in \a aExcluded.
 *
 * KiCad's exporter cannot be interrupted and keeps much of the memory it takes, so it runs in a
 * kicad-cli of its own (RunStepWorker()), on a copy of the board as it is now.  \a aFile changes only
 * when the export succeeds.
 *
 * @return complete, withoutModel and substituted, or complete and components, as pcb_export describes them.
 * @throws TOOL_ERROR also when cancelled, timed out or out of memory.
 */
nlohmann::json ExportStep( BOARD& aBoard, AGENT_PROJECT& aProject, const std::filesystem::path& aFile, bool aComponents,
                           const std::set<std::string>& aExcluded, REPORTER& aReporter, TOOL_CONTEXT& aContext );

/// The kicad-cli side of ExportStep(): does what \a aJob, the file it wrote, says.  Ends the process.
[[noreturn]] void RunStepWorker( const std::string& aJob );

} // namespace AGENTIC

#endif // AGENTIC_STEP_EXPORT_H
