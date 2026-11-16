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

#ifndef AGENTIC_TOKENS_DIALOG_H
#define AGENTIC_TOKENS_DIALOG_H

#include <cstdint>
#include <string>

#include <wx/dialog.h>
#include <wx/timer.h>

class wxButton;
class wxListCtrl;
class wxListEvent;

namespace AGENTIC
{

class TOKEN_STORE;

/// The Claude Code command that connects to \a aUrl with \a aToken.
wxString ConnectCommand( const wxString& aUrl, const std::string& aToken );


/**
 * Lists the bearer tokens of the hub's HTTP server and creates and deletes them.  The list
 * shows each token masked, when it was created, when it last authenticated a request and how
 * many requests it authenticated; it refreshes every second while the dialog is open.
 */
class TOKENS_DIALOG : public wxDialog
{
public:
    TOKENS_DIALOG( wxWindow* aParent, TOKEN_STORE& aTokens, const wxString& aUrl );

private:
    void refresh();
    void updateButtons();
    void onNew();
    /// Copy the selected token, or its connect command when \a aCommand is true.
    void onCopy( bool aCommand );
    void onDelete();

    /// The id of the selected token, 0 when none is selected.
    uint64_t selectedId() const;

    TOKEN_STORE& m_tokens;
    wxString     m_url;
    wxListCtrl*  m_list;
    wxButton*    m_copyToken;
    wxButton*    m_copy; ///< Copy Command
    wxButton*    m_delete;
    wxTimer      m_timer;
};

} // namespace AGENTIC

#endif // AGENTIC_TOKENS_DIALOG_H
