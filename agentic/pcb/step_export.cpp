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


#include <agentic/pcb/step_export.h>
#include <agentic/core/agent_project.h>
#include <agentic/core/child_process.h>
#include <agentic/core/memory_limit.h>
#include <agentic/pcb/pcb_items.h>

#include <3d_cache/3d_cache.h>
#include <3d_cache/model_substitution_helpers.h>
#include <board.h>
#include <board_loader.h>
#include <exporters/step/exporter_step.h>
#include <filename_resolver.h>
#include <footprint.h>
#include <footprint_library_adapter.h>
#include <libraries/library_manager.h>
#include <paths.h>
#include <pcb_3d_body.h>
#include <pcb_io/pcb_io_mgr.h>
#include <pgm_base.h>
#include <project.h>
#include <project_pcb.h>
#include <reporter.h>
#include <settings/settings_manager.h>

#include <wx/filename.h>
#include <wx/utils.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <set>
#include <sstream>
#include <tuple>


namespace AGENTIC
{

namespace fs = std::filesystem;
using JSON = nlohmann::json;


namespace
{

    std::string utf8( const wxString& aText )
    {
        return aText.utf8_string();
    }


    wxString wx( const std::string& aText )
    {
        return wxString::FromUTF8( aText );
    }


    /**
     * Passes the warnings and errors of a STEP export on, and remembers whether the file was
     * written: EXPORTER_STEP::Export() also returns false for a file that only lacks a model.
     */
    class STEP_REPORTER : public REPORTER
    {
    public:
        explicit STEP_REPORTER( REPORTER& aTarget ) :
                m_target( aTarget )
        {
        }

        REPORTER& Report( const wxString& aText, SEVERITY aSeverity = RPT_SEVERITY_UNDEFINED ) override
        {
            REPORTER::Report( aText, aSeverity );

            if( aSeverity == RPT_SEVERITY_WARNING || aSeverity == RPT_SEVERITY_ERROR )
                m_target.Report( aText.Strip( wxString::both ), aSeverity );

            return *this;
        }

        bool HasMessage() const override { return HasMessageOfSeverity( ~0 ); }

        /// The exporter reports the file it created, and nothing else, as an action.
        bool FileWritten() const { return HasMessageOfSeverity( RPT_SEVERITY_ACTION ); }

    private:
        REPORTER& m_target;
    };


    /// For its lifetime, the 3D models and bodies of the footprints with these references are hidden.
    class HIDDEN_MODELS
    {
    public:
        HIDDEN_MODELS( BOARD& aBoard, const std::set<std::string>& aReferences )
        {
            for( FOOTPRINT* fp : aBoard.Footprints() )
            {
                if( !aReferences.contains( utf8( fp->GetReference() ) ) )
                    continue;

                for( FP_3DMODEL& model : fp->Models() )
                    hide( model.m_Show );

                if( fp->HasBody() )
                    hide( fp->GetBody()->MutableExtruded()->m_show );
            }
        }

        ~HIDDEN_MODELS()
        {
            for( bool* show : m_hidden )
                *show = true;
        }

        HIDDEN_MODELS( const HIDDEN_MODELS& ) = delete;
        HIDDEN_MODELS& operator=( const HIDDEN_MODELS& ) = delete;

    private:
        void hide( bool& aShow )
        {
            if( aShow )
                m_hidden.push_back( &aShow );

            aShow = false;
        }

        std::vector<bool*> m_hidden;
    };


    /**
     * For its lifetime, footprints that name a missing .wrl model name the STEP model of the
     * same name instead, by the rule KiCad's 3D cache uses.  KiCad's libraries now hold only STEP
     * models, and EXPORTER_STEP looks for a STEP model only next to an existing .wrl.
     */
    class WRL_SUBSTITUTION
    {
    public:
        explicit WRL_SUBSTITUTION( BOARD& aBoard )
        {
            PROJECT*                         project = aBoard.GetProject();
            FILENAME_RESOLVER*               resolver = PROJECT_PCB::Get3DCacheManager( project )->GetResolver();
            MODEL_SUBSTITUTION::STEP_CATALOG catalog;
            bool                             catalogBuilt = false;

            for( FOOTPRINT* fp : aBoard.Footprints() )
            {
                for( FP_3DMODEL& model : fp->Models() )
                {
                    if( !model.m_Show || !MODEL_SUBSTITUTION::IsWrlExtension( model.m_Filename ) )
                        continue;

                    // Resolved as EXPORTER_STEP does.
                    wxString basePath;

                    if( std::optional<LIBRARY_TABLE_ROW*> row =
                                PROJECT_PCB::FootprintLibAdapter( project )->GetRow( fp->GetFPID().GetLibNickname() ) )
                    {
                        basePath = LIBRARY_MANAGER::GetFullURI( *row, true );
                    }

                    const wxString path = resolver->ResolvePath(
                            model.m_Filename, basePath, { fp->GetEmbeddedFiles(), aBoard.GetEmbeddedFiles() } );

                    if( !path.empty() && wxFileName::FileExists( path ) )
                        continue;

                    if( !catalogBuilt )
                    {
                        catalog.Build( project->GetProjectPath(), resolver );
                        catalogBuilt = true;
                    }

                    const wxString step = catalog.FindMatchFor( model.m_Filename );

                    if( step.empty() )
                        continue;

                    m_replaced.emplace_back( &model, model.m_Filename );
                    model.m_Filename = step;
                }
            }
        }

        ~WRL_SUBSTITUTION()
        {
            for( const auto& [model, filename] : m_replaced )
                model->m_Filename = filename;
        }

        WRL_SUBSTITUTION( const WRL_SUBSTITUTION& ) = delete;
        WRL_SUBSTITUTION& operator=( const WRL_SUBSTITUTION& ) = delete;

        /// The .wrl names that were replaced, each once.
        std::set<std::string> Names() const
        {
            std::set<std::string> names;

            for( const auto& [model, filename] : m_replaced )
                names.insert( utf8( filename ) );

            return names;
        }

    private:
        std::vector<std::pair<FP_3DMODEL*, wxString>> m_replaced;
    };


    /// Write the board, and its components' 3D models if wanted, as a STEP file, with kicad-cli's defaults.
    JSON exportStep( BOARD& aBoard, const wxString& aFile, bool aComponents, const std::set<std::string>& aExcluded,
                     REPORTER& aReporter )
    {
        const HIDDEN_MODELS             hidden( aBoard, aExcluded );
        std::optional<WRL_SUBSTITUTION> substitution;

        if( aComponents )
            substitution.emplace( aBoard );

        EXPORTER_STEP_PARAMS params;
        params.m_ExportComponents = aComponents;

        STEP_REPORTER reporter( aReporter );
        EXPORTER_STEP exporter( &aBoard, params, &reporter );
        exporter.m_outputFile = aFile;
        exporter.Export();

        if( !reporter.FileWritten() )
            throw TOOL_ERROR( "The STEP export failed; no file was written." );

        JSON out{ { "complete", !reporter.HasMessageOfSeverity( RPT_SEVERITY_WARNING | RPT_SEVERITY_ERROR ) } };

        if( !aComponents )
        {
            out["components"] = false;
            return out;
        }

        // KiCad says nothing about footprints that have no model to begin with.
        JSON withoutModel = JSON::array();

        for( FOOTPRINT* fp : aBoard.Footprints() )
        {
            if( aExcluded.contains( utf8( fp->GetReference() ) ) )
                continue;

            const bool hasModel = std::any_of( fp->Models().begin(), fp->Models().end(),
                                               []( const FP_3DMODEL& aModel )
                                               {
                                                   return aModel.m_Show && !aModel.m_Filename.empty();
                                               } );

            if( !hasModel && !( fp->HasBody() && fp->GetBody()->GetExtruded()->m_show ) )
                withoutModel.push_back( utf8( fp->GetReference() ) );
        }

        out["withoutModel"] = withoutModel;

        if( !aExcluded.empty() )
            out["excluded"] = aExcluded;

        if( const std::set<std::string> names = substitution->Names(); !names.empty() )
            out["substituted"] = names;

        return out;
    }


    /// The messages of the worker's export, for the server to report.
    class JSON_REPORTER : public REPORTER
    {
    public:
        REPORTER& Report( const wxString& aText, SEVERITY aSeverity = RPT_SEVERITY_UNDEFINED ) override
        {
            REPORTER::Report( aText, aSeverity );
            m_messages.push_back( { { "severity", static_cast<int>( aSeverity ) }, { "text", utf8( aText ) } } );
            return *this;
        }

        bool HasMessage() const override { return !m_messages.empty(); }

        JSON m_messages = JSON::array();
    };


    std::string readFile( const fs::path& aPath )
    {
        std::ifstream      in( aPath, std::ios::binary );
        std::ostringstream text;
        text << in.rdbuf();
        return text.str();
    }


#ifndef _WIN32
    /// A folder for one export, outside the project; removed with everything in it.
    class TEMP_FOLDER
    {
    public:
        TEMP_FOLDER()
        {
            std::string path = ( fs::temp_directory_path() / "agentic-step-XXXXXX" ).string();

            if( !::mkdtemp( path.data() ) )
                throw TOOL_ERROR( "Cannot create a temporary folder in " + fs::temp_directory_path().string() + "." );

            m_path = path;
        }

        ~TEMP_FOLDER()
        {
            std::error_code ignored;
            fs::remove_all( m_path, ignored );
        }

        TEMP_FOLDER( const TEMP_FOLDER& ) = delete;
        TEMP_FOLDER& operator=( const TEMP_FOLDER& ) = delete;

        fs::path operator/( const std::string& aName ) const { return m_path / aName; }

    private:
        fs::path m_path;
    };


    /// Put a finished file in its place at once: the temporary folder may be on another disk.
    void moveInto( const fs::path& aFrom, const fs::path& aTo )
    {
        // Named as FILE_STORE names its own, so that listings leave it out.
        const fs::path  temp = aTo.parent_path() / ( "." + aTo.filename().string() + ".step-export.tmp" );
        std::error_code ec;
        fs::copy_file( aFrom, temp, fs::copy_options::overwrite_existing, ec );

        if( !ec )
            fs::rename( temp, aTo, ec );

        if( ec )
        {
            std::error_code ignored;
            fs::remove( temp, ignored );
            throw TOOL_ERROR( "The STEP export failed; no file was written: " + aTo.filename().string() + ": "
                              + ec.message() + "." );
        }
    }
#endif

} // namespace


#ifdef _WIN32

JSON ExportStep( BOARD& aBoard, AGENT_PROJECT& aProject, const fs::path& aFile, bool aComponents,
                 const std::set<std::string>& aExcluded, REPORTER& aReporter, TOOL_CONTEXT& aContext )
{
    // CHILD_PROCESS is for POSIX systems: here the export runs in the server, and cannot be stopped.
    return exportStep( aBoard, wx( aFile.string() ), aComponents, aExcluded, aReporter );
}

#else


JSON ExportStep( BOARD& aBoard, AGENT_PROJECT& aProject, const fs::path& aFile, bool aComponents,
                 const std::set<std::string>& aExcluded, REPORTER& aReporter, TOOL_CONTEXT& aContext )
{
    const wxString program = PATHS::ResolveSiblingExecutable( wxS( "kicad-cli" ) );

    if( program.empty() )
        throw TOOL_ERROR( "The STEP export needs kicad-cli next to this program, and it is not there." );

    const TEMP_FOLDER folder;
    const fs::path    board = folder / "board.kicad_pcb";
    const fs::path    step = folder / aFile.filename().string(); // the file's header holds its name
    const fs::path    job = folder / "job.json";
    const fs::path    answer = folder / "answer.json";
    const fs::path    log = folder / "log.txt";

    try
    {
        PCB_IO_MGR::Save( PCB_IO_MGR::KICAD_SEXP, wx( board.string() ), aBoard );
    }
    catch( const IO_ERROR& e )
    {
        throw TOOL_ERROR( "The copy of the board for the STEP export could not be written: " + utf8( e.What() ) );
    }

    std::ofstream( job ) << JSON{ { "project", utf8( aProject.KicadProject().GetProjectFullName() ) },
                                  { "board", board.string() },
                                  { "boardName", utf8( aBoard.GetFileName() ) },
                                  { "step", step.string() },
                                  { "components", aComponents },
                                  { "excluded", aExcluded },
                                  { "answer", answer.string() } };

    const std::string advice =
            aComponents ? " Each different 3D model takes memory, so fewer or simpler models "
                          "help; excludeComponents leaves chosen components out, components: false all of them."
                        : "";

    MEMORY_WATCH       memory( 0 );
    CHILD_PROCESS      worker( { utf8( program ), "mcp", "--step-worker", job.string() }, log );
    std::optional<int> result;

    for( int polls = 1; !( result = worker.Result() ); ++polls )
    {
        wxMilliSleep( 10 );

        // Clients give up on a call that is silent for minutes.
        if( polls % 500 == 0 )
            aContext.Progress( polls / 500, std::nullopt, "Writing the STEP file" );

        if( aContext.IsCancelled() )
        {
            worker.Kill();
            throw aContext.CancelledError( "no STEP file was written" );
        }

        if( polls % 10 == 0 && memory.Full() )
        {
            worker.Kill();
            throw TOOL_ERROR( "The STEP export was stopped before it filled the memory: " + memory.Text()
                                      + "; no file was written." + advice,
                              JSON{ { "memoryFull", true } } );
        }
    }

    const JSON done = JSON::parse( readFile( answer ), nullptr, false );

    if( *result != 0 || !done.is_object() )
    {
        // Linux ends the worker first when the memory runs out faster than it is watched.
        if( *result == -SIGKILL )
        {
            throw TOOL_ERROR( "The system ended the STEP export, most likely because the memory was full; no file was "
                              "written."
                                      + advice,
                              JSON{ { "memoryFull", true } } );
        }

        std::string text = readFile( log );

        if( text.size() > 1000 )
            text = "..." + text.substr( text.size() - 1000 );

        throw TOOL_ERROR(
                "The STEP export ended unexpectedly ("
                + ( *result < 0 ? "signal " + std::to_string( -*result ) : "exit code " + std::to_string( *result ) )
                + "); no file was written.\n" + text );
    }

    for( const JSON& message : done["messages"] )
        aReporter.Report( wx( message["text"] ), static_cast<SEVERITY>( message["severity"].get<int>() ) );

    if( done.contains( "error" ) )
        throw TOOL_ERROR( done["error"].get<std::string>() );

    moveInto( step, aFile );
    return done["result"];
}

#endif


void RunStepWorker( const std::string& aJob )
{
    JSON          answer;
    JSON_REPORTER reporter;
    int           code = 1;

    try
    {
        const JSON        job = JSON::parse( readFile( aJob ) );
        const wxString    projectFile = wx( job["project"] );
        SETTINGS_MANAGER& settings = Pgm().GetSettingsManager();

        // Not made active: that would try to take the project's lock, which the server holds.
        settings.LoadProject( projectFile, false );
        PROJECT* project = settings.GetProject( projectFile );

        if( !project )
            throw TOOL_ERROR( "The project could not be loaded for the STEP export." );

        // As the server does for its current project; kicad-cli starts without one.
        wxSetEnv( PROJECT_VAR_NAME, wxFileName( projectFile ).GetPath() );

        // Models may be named relative to the footprint's library.
        PROJECT_PCB::FootprintLibAdapter( project );
        Pgm().GetLibraryManager().LoadProjectTables( project->GetProjectPath() );

        std::unique_ptr<BOARD> board = BOARD_LOADER::Load( wx( job["board"] ), PCB_IO_MGR::KICAD_SEXP, project );

        if( !board )
            throw TOOL_ERROR( "The board could not be loaded for the STEP export." );

        board->SetFileName( wx( job["boardName"] ) );
        answer["result"] = exportStep( *board, wx( job["step"] ), job["components"].get<bool>(),
                                       job["excluded"].get<std::set<std::string>>(), reporter );
        std::ignore = board.release();
        answer["messages"] = reporter.m_messages;
        std::ofstream out( job["answer"].get<std::string>() );
        out << answer;
        out.close();
        code = out ? 0 : 1;
    }
    catch( const std::exception& e )
    {
        std::fprintf( stderr, "%s\n", e.what() );
    }

    // Straight out: the project is the server's, and nothing here may save or unlock it.
    std::fflush( nullptr );
    std::_Exit( code );
}

} // namespace AGENTIC
