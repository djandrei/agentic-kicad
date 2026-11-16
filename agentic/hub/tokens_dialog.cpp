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

#include <agentic/hub/tokens_dialog.h>
#include <agentic/transport/token_store.h>

#include <wx/button.h>
#include <wx/clipbrd.h>
#include <wx/datetime.h>
#include <wx/listctrl.h>
#include <wx/msgdlg.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/textdlg.h>

#include <chrono>
#include <vector>


namespace AGENTIC
{

namespace
{

    enum COLUMN
    {
        COL_NAME = 0,
        COL_TOKEN,
        COL_CREATED,
        COL_LAST_USED,
        COL_REQUESTS
    };


    wxString formatTime( const std::chrono::system_clock::time_point& aTime )
    {
        return wxDateTime( std::chrono::system_clock::to_time_t( aTime ) ).Format( wxS( "%Y-%m-%d %H:%M:%S" ) );
    }


    /// The first and last four characters, so tokens can be told apart without showing them.
    wxString maskToken( const std::string& aValue )
    {
        if( aValue.size() <= 8 )
            return wxS( "..." );

        return wxString::FromUTF8( aValue.substr( 0, 4 ) + "..." + aValue.substr( aValue.size() - 4 ) );
    }


    /// Put \a aText on the clipboard; tells the person when the clipboard cannot be opened.
    void copyToClipboard( wxWindow* aParent, const wxString& aText )
    {
        if( !wxTheClipboard->Open() )
        {
            wxMessageBox( _( "The clipboard could not be opened." ), _( "Access Tokens" ), wxOK | wxICON_ERROR,
                          aParent );
            return;
        }

        wxTheClipboard->SetData( new wxTextDataObject( aText ) );
        wxTheClipboard->Flush();
        wxTheClipboard->Close();
    }


    /// Shows a token just created, with its connect command, and copies either on request.
    class NEW_TOKEN_DIALOG : public wxDialog
    {
    public:
        NEW_TOKEN_DIALOG( wxWindow* aParent, const wxString& aName, const wxString& aToken, const wxString& aCommand ) :
                wxDialog( aParent, wxID_ANY, _( "New Access Token" ), wxDefaultPosition, wxDefaultSize,
                          wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER )
        {
            wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

            top->Add( new wxStaticText( this, wxID_ANY, wxString::Format( _( "Token '%s':" ), aName ) ), 0,
                      wxLEFT | wxRIGHT | wxTOP, 8 );
            top->Add( new wxTextCtrl( this, wxID_ANY, aToken, wxDefaultPosition, wxSize( 520, -1 ), wxTE_READONLY ), 0,
                      wxEXPAND | wxALL, 8 );
            top->Add( new wxStaticText( this, wxID_ANY, _( "Connect Claude Code with:" ) ), 0, wxLEFT | wxRIGHT, 8 );
            top->Add( new wxTextCtrl( this, wxID_ANY, aCommand, wxDefaultPosition, wxSize( 520, 60 ),
                                      wxTE_READONLY | wxTE_MULTILINE ),
                      1, wxEXPAND | wxALL, 8 );

            wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );
            wxButton*   copyToken = new wxButton( this, wxID_ANY, _( "Copy Token" ) );
            wxButton*   copyCommand = new wxButton( this, wxID_ANY, _( "Copy Command" ) );
            buttons->Add( copyToken, 0, wxALL, 4 );
            buttons->Add( copyCommand, 0, wxALL, 4 );
            buttons->AddStretchSpacer();
            buttons->Add( new wxButton( this, wxID_OK, _( "Close" ) ), 0, wxALL, 4 );
            top->Add( buttons, 0, wxEXPAND | wxALL, 4 );

            copyToken->Bind( wxEVT_BUTTON,
                             [this, aToken]( wxCommandEvent& )
                             {
                                 copyToClipboard( this, aToken );
                             } );
            copyCommand->Bind( wxEVT_BUTTON,
                               [this, aCommand]( wxCommandEvent& )
                               {
                                   copyToClipboard( this, aCommand );
                               } );

            SetSizerAndFit( top );
            CentreOnParent();
        }
    };

} // namespace


wxString ConnectCommand( const wxString& aUrl, const std::string& aToken )
{
    return wxString::Format( wxS( "claude mcp add --transport http kicad %s --header \"Authorization: Bearer %s\"" ),
                             aUrl, wxString::FromUTF8( aToken ) );
}


TOKENS_DIALOG::TOKENS_DIALOG( wxWindow* aParent, TOKEN_STORE& aTokens, const wxString& aUrl ) :
        wxDialog( aParent, wxID_ANY, _( "Access Tokens" ), wxDefaultPosition, wxDefaultSize,
                  wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER ),
        m_tokens( aTokens ),
        m_url( aUrl ),
        m_timer( this )
{
    wxBoxSizer* top = new wxBoxSizer( wxVERTICAL );

    top->Add( new wxStaticText( this, wxID_ANY,
                                wxString::Format( _( "Clients of %s must send one of these tokens. Tokens last "
                                                     "until KiCad exits." ),
                                                  m_url ) ),
              0, wxALL, 8 );

    m_list = new wxListCtrl( this, wxID_ANY, wxDefaultPosition, wxSize( 640, 220 ), wxLC_REPORT | wxLC_SINGLE_SEL );
    m_list->AppendColumn( _( "Name" ), wxLIST_FORMAT_LEFT, 140 );
    m_list->AppendColumn( _( "Token" ), wxLIST_FORMAT_LEFT, 110 );
    m_list->AppendColumn( _( "Created" ), wxLIST_FORMAT_LEFT, 150 );
    m_list->AppendColumn( _( "Last used" ), wxLIST_FORMAT_LEFT, 150 );
    m_list->AppendColumn( _( "Requests" ), wxLIST_FORMAT_RIGHT, 80 );
    top->Add( m_list, 1, wxEXPAND | wxLEFT | wxRIGHT, 8 );

    wxBoxSizer* buttons = new wxBoxSizer( wxHORIZONTAL );
    wxButton*   create = new wxButton( this, wxID_ANY, _( "New..." ) );
    m_copyToken = new wxButton( this, wxID_ANY, _( "Copy Token" ) );
    m_copyToken->SetToolTip( _( "Copy the selected token" ) );
    m_copy = new wxButton( this, wxID_ANY, _( "Copy Command" ) );
    m_copy->SetToolTip( _( "Copy the Claude Code command that connects with the selected token" ) );
    m_delete = new wxButton( this, wxID_ANY, _( "Delete" ) );
    m_delete->SetToolTip( _( "Refuse the selected token from its next request on" ) );
    buttons->Add( create, 0, wxALL, 4 );
    buttons->Add( m_copyToken, 0, wxALL, 4 );
    buttons->Add( m_copy, 0, wxALL, 4 );
    buttons->Add( m_delete, 0, wxALL, 4 );
    buttons->AddStretchSpacer();
    buttons->Add( new wxButton( this, wxID_CANCEL, _( "Close" ) ), 0, wxALL, 4 );
    top->Add( buttons, 0, wxEXPAND | wxALL, 4 );

    SetSizerAndFit( top );
    CentreOnParent();

    create->Bind( wxEVT_BUTTON,
                  [this]( wxCommandEvent& )
                  {
                      onNew();
                  } );
    m_copyToken->Bind( wxEVT_BUTTON,
                       [this]( wxCommandEvent& )
                       {
                           onCopy( false );
                       } );
    m_copy->Bind( wxEVT_BUTTON,
                  [this]( wxCommandEvent& )
                  {
                      onCopy( true );
                  } );
    m_delete->Bind( wxEVT_BUTTON,
                    [this]( wxCommandEvent& )
                    {
                        onDelete();
                    } );
    m_list->Bind( wxEVT_LIST_ITEM_SELECTED,
                  [this]( wxListEvent& )
                  {
                      updateButtons();
                  } );
    m_list->Bind( wxEVT_LIST_ITEM_DESELECTED,
                  [this]( wxListEvent& )
                  {
                      updateButtons();
                  } );
    Bind( wxEVT_TIMER,
          [this]( wxTimerEvent& )
          {
              refresh();
          } );

    refresh();
    m_timer.Start( 1000 );
}


void TOKENS_DIALOG::refresh()
{
    const std::vector<TOKEN_INFO> tokens = m_tokens.List();
    const uint64_t                selected = selectedId();

    // Rebuild only when the set of tokens changed, so the selection and scroll position stay.
    bool same = m_list->GetItemCount() == (int) tokens.size();

    for( size_t i = 0; same && i < tokens.size(); ++i )
        same = static_cast<uint64_t>( m_list->GetItemData( (long) i ) ) == tokens[i].id;

    if( !same )
    {
        m_list->DeleteAllItems();

        for( size_t i = 0; i < tokens.size(); ++i )
        {
            long row = m_list->InsertItem( (long) i, wxString::FromUTF8( tokens[i].name ) );
            m_list->SetItemPtrData( row, static_cast<wxUIntPtr>( tokens[i].id ) );
            m_list->SetItem( row, COL_TOKEN, maskToken( tokens[i].value ) );
            m_list->SetItem( row, COL_CREATED, formatTime( tokens[i].created ) );

            if( tokens[i].id == selected )
                m_list->SetItemState( row, wxLIST_STATE_SELECTED, wxLIST_STATE_SELECTED );
        }
    }

    for( size_t i = 0; i < tokens.size(); ++i )
    {
        const TOKEN_INFO& info = tokens[i];
        m_list->SetItem( (long) i, COL_LAST_USED, info.lastUsed ? formatTime( *info.lastUsed ) : _( "never" ) );
        m_list->SetItem( (long) i, COL_REQUESTS,
                         wxString::Format( wxS( "%llu" ), (unsigned long long) info.requests ) );
    }

    updateButtons();
}


void TOKENS_DIALOG::updateButtons()
{
    const bool any = selectedId() != 0;
    m_copyToken->Enable( any );
    m_copy->Enable( any );
    m_delete->Enable( any );
}


uint64_t TOKENS_DIALOG::selectedId() const
{
    long row = m_list->GetNextItem( -1, wxLIST_NEXT_ALL, wxLIST_STATE_SELECTED );

    if( row < 0 )
        return 0;

    return static_cast<uint64_t>( m_list->GetItemData( row ) );
}


void TOKENS_DIALOG::onNew()
{
    const wxString    suggestion = wxString::Format( wxS( "token %zu" ), m_tokens.List().size() + 1 );
    wxTextEntryDialog ask( this, _( "Name of the new token (e.g. the client that will use it):" ),
                           _( "New Access Token" ), suggestion );

    if( ask.ShowModal() != wxID_OK )
        return;

    wxString name = ask.GetValue();
    name.Trim( true ).Trim( false );

    if( name.IsEmpty() )
    {
        wxMessageBox( _( "A token needs a name." ), _( "New Access Token" ), wxOK | wxICON_ERROR, this );
        return;
    }

    const TOKEN_INFO info = m_tokens.Add( name.ToStdString( wxConvUTF8 ) );
    refresh();

    NEW_TOKEN_DIALOG shown( this, name, wxString::FromUTF8( info.value ), ConnectCommand( m_url, info.value ) );
    shown.ShowModal();
}


void TOKENS_DIALOG::onCopy( bool aCommand )
{
    const uint64_t id = selectedId();

    for( const TOKEN_INFO& info : m_tokens.List() )
    {
        if( info.id == id )
        {
            copyToClipboard( this, aCommand ? ConnectCommand( m_url, info.value ) : wxString::FromUTF8( info.value ) );
            return;
        }
    }
}


void TOKENS_DIALOG::onDelete()
{
    const uint64_t                id = selectedId();
    const std::vector<TOKEN_INFO> tokens = m_tokens.List();
    wxString                      name;

    for( const TOKEN_INFO& info : tokens )
    {
        if( info.id == id )
            name = wxString::FromUTF8( info.name );
    }

    if( name.IsEmpty() )
        return;

    wxString message = wxString::Format( _( "Delete the token '%s'? Clients using it will be refused on their "
                                            "next request." ),
                                         name );

    if( tokens.size() == 1 )
        message += wxS( "\n\n" )
                   + _( "This is the last token: no client will be able to connect until you "
                        "create a new one." );

    wxMessageDialog confirm( this, message, _( "Delete Access Token" ), wxYES_NO | wxNO_DEFAULT | wxICON_WARNING );

    if( confirm.ShowModal() != wxID_YES )
        return;

    m_tokens.Remove( id );
    refresh();
}

} // namespace AGENTIC
