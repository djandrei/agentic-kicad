# Agentic-KiCad: MCP server, sessions and viewers.  See doc/agentic/upstream-merge.md.
#
# Fork code is included as <agentic/...> relative to the source root.  This directory is
# added after the kifaces and kicad/, and adds its sources to their targets, so their
# CMakeLists.txt files stay untouched.

set( AGENTIC_INCLUDE_ROOT ${CMAKE_SOURCE_DIR} )

find_package( Threads REQUIRED )

# KICAD_AGENTIC is defined only on the upstream files that hold a hook and on the fork's own
# targets.  Every other object file is then identical to the upstream build, so ccache shares
# them between build/upstream and build/agentic.  Each hooked file is listed in
# doc/agentic/upstream-merge.md.
set_property( SOURCE ${CMAKE_SOURCE_DIR}/kicad/kicad.cpp ${CMAKE_SOURCE_DIR}/kicad/kicad_cli.cpp
              ${CMAKE_CURRENT_SOURCE_DIR}/cli/command_mcp.cpp
              DIRECTORY ${CMAKE_SOURCE_DIR}/kicad
              APPEND PROPERTY COMPILE_DEFINITIONS KICAD_AGENTIC )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/pcbnew/pcbnew.cpp ${CMAKE_SOURCE_DIR}/pcbnew/autorouter/ar_autoplacer.cpp
              DIRECTORY ${CMAKE_SOURCE_DIR}/pcbnew
              APPEND PROPERTY COMPILE_DEFINITIONS KICAD_AGENTIC )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/eeschema/eeschema.cpp
              DIRECTORY ${CMAKE_SOURCE_DIR}/eeschema
              APPEND PROPERTY COMPILE_DEFINITIONS KICAD_AGENTIC )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/gerbview/gerbview.cpp
              DIRECTORY ${CMAKE_SOURCE_DIR}/gerbview
              APPEND PROPERTY COMPILE_DEFINITIONS KICAD_AGENTIC )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/pagelayout_editor/pl_editor.cpp
              DIRECTORY ${CMAKE_SOURCE_DIR}/pagelayout_editor
              APPEND PROPERTY COMPILE_DEFINITIONS KICAD_AGENTIC )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/pcb_calculator/pcb_calculator.cpp
              DIRECTORY ${CMAKE_SOURCE_DIR}/pcb_calculator
              APPEND PROPERTY COMPILE_DEFINITIONS KICAD_AGENTIC )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/cvpcb/cvpcb.cpp
              DIRECTORY ${CMAKE_SOURCE_DIR}/cvpcb
              APPEND PROPERTY COMPILE_DEFINITIONS KICAD_AGENTIC )

# Protocol and transports: no wx dependency.
add_library( agentic_protocol STATIC
    protocol/json_rpc.cpp
    protocol/mcp_server.cpp
    protocol/registry.cpp
    protocol/schema.cpp
    transport/http_transport.cpp
    transport/stdio_transport.cpp
    transport/token_store.cpp
)

target_include_directories( agentic_protocol PUBLIC ${AGENTIC_INCLUDE_ROOT} )
target_compile_definitions( agentic_protocol PRIVATE KICAD_AGENTIC )

target_link_libraries( agentic_protocol PUBLIC
    nlohmann_json
    Boost::headers
    Threads::Threads
)

# Core: agent host, sessions.  Linked into kicad and kicad-cli.
add_library( agentic_core STATIC
    core/agent_host.cpp
    core/agent_project.cpp
    core/agentic_version.cpp
    core/child_process.cpp
    core/core_tools.cpp
    core/doc_session.cpp
    core/file_history.cpp
    core/fetch.cpp
    core/file_store.cpp
    core/handles.cpp
    core/library_index.cpp
    core/library_tools.cpp
    core/main_queue.cpp
    core/memory_limit.cpp
    core/message_log.cpp
    core/pcm_tools.cpp
    core/progress.cpp
    core/services.cpp
    core/session_manager.cpp
    docs/docs_index.cpp
    docs/docs_tools.cpp
)

target_include_directories( agentic_core PUBLIC
    ${AGENTIC_INCLUDE_ROOT}
    ${CMAKE_SOURCE_DIR}/include
)

target_compile_definitions( agentic_core PRIVATE KICAD_AGENTIC )

# The server's version: a release tarball holds it in VERSION.txt (tools/agentic/release-source.sh).
set( AGENTIC_SERVER_VERSION "0.1.0" )

if( EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt )
    file( STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/VERSION.txt AGENTIC_SERVER_VERSION LIMIT_COUNT 1 )
endif()

set_property( SOURCE core/agentic_version.cpp
              APPEND PROPERTY COMPILE_DEFINITIONS AGENTIC_SERVER_VERSION="${AGENTIC_SERVER_VERSION}" )

target_link_libraries( agentic_core PUBLIC
    agentic_protocol
    kicommon
    kiplatform
    picosha2
    ${wxWidgets_LIBRARIES}
)

# Hub and viewer shell: linked into kicad (viewer mode).
add_library( agentic_ui STATIC
    hub/agent_viewer_mode.cpp
    hub/hub_frame.cpp
    hub/tokens_dialog.cpp
    viewer_shell/agent_viewer.cpp
)

target_compile_definitions( agentic_ui PRIVATE KICAD_AGENTIC )

target_link_libraries( agentic_ui PUBLIC
    agentic_core
    ${wxWidgets_LIBRARIES}
)

# Hosts
target_sources( kicad-cli PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/command_mcp.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/cli/fd_streams.cpp
)

target_include_directories( kicad-cli PRIVATE ${AGENTIC_INCLUDE_ROOT} ${CMAKE_SOURCE_DIR}/kicad/cli )
target_link_libraries( kicad-cli agentic_core )

target_include_directories( kicad PRIVATE ${AGENTIC_INCLUDE_ROOT} )
target_link_libraries( kicad agentic_ui )

# Providers are compiled into their kifaces.  The fork's include root is given to the hooked
# file and the provider sources only, not to the whole kiface target, for the same ccache
# reason as KICAD_AGENTIC above.
set( AGENTIC_PCB_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/board_doc_session.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/footprint_lib_session.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/fp_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/fp_viewer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/pcb_agent_provider.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/pcb_check_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/pcb_items.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/pcb_library_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/pcb_route_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/pcb_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/pcb_viewer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/pns_agent_iface.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/step_export.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/view3d_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/pcb/view3d_viewer.cpp
)

set( AGENTIC_SCH_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sch_agent_provider.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sch_check_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sch_doc_session.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sch_items.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sch_library_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sch_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sch_viewer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sim_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sim_viewer.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sym_lib_session.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sym_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/sch/sym_viewer.cpp
)

set( AGENTIC_GERB_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/gerb/gerber_agent_provider.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/gerb/gerber_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/gerb/gerber_viewer.cpp
)

target_sources( pcbnew_kiface_objects PRIVATE ${AGENTIC_PCB_SOURCES} )
target_sources( gerbview_kiface_objects PRIVATE ${AGENTIC_GERB_SOURCES} )

# pl_editor's kiface is a module with its own sources (no object library).
set( AGENTIC_DS_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/ds/ds_agent_provider.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ds/ds_session.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ds/ds_tools.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/ds/ds_viewer.cpp
)

target_sources( pl_editor_kiface PRIVATE ${AGENTIC_DS_SOURCES} )

# The calculator (D9): the fork's formulas, tools, viewer and the panel pin harness, in the
# pcb_calculator kiface (also a module without an object library).
set( AGENTIC_CALC_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/calc/calc_agent_provider.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/calc/calc_formulas.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/calc/calc_pin.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/calc/calc_tools.cpp
)

target_sources( pcb_calculator_kiface PRIVATE ${AGENTIC_CALC_SOURCES} )

# CvPcb: its kiface is a module too.
set( AGENTIC_CVPCB_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/cvpcb/cvpcb_agent_provider.cpp )
target_sources( cvpcb_kiface PRIVATE ${AGENTIC_CVPCB_SOURCES} )
target_link_libraries( cvpcb_kiface agentic_ui agentic_core )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/cvpcb/cvpcb.cpp ${AGENTIC_CVPCB_SOURCES}
              DIRECTORY ${CMAKE_SOURCE_DIR}/cvpcb
              APPEND PROPERTY INCLUDE_DIRECTORIES ${AGENTIC_INCLUDE_ROOT} )
target_link_libraries( pcb_calculator_kiface agentic_ui agentic_core )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/pcb_calculator/pcb_calculator.cpp ${AGENTIC_CALC_SOURCES}
              DIRECTORY ${CMAKE_SOURCE_DIR}/pcb_calculator
              APPEND PROPERTY INCLUDE_DIRECTORIES ${AGENTIC_INCLUDE_ROOT} )
target_link_libraries( pl_editor_kiface agentic_ui agentic_core )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/pagelayout_editor/pl_editor.cpp ${AGENTIC_DS_SOURCES}
              DIRECTORY ${CMAKE_SOURCE_DIR}/pagelayout_editor
              APPEND PROPERTY INCLUDE_DIRECTORIES ${AGENTIC_INCLUDE_ROOT} )
target_sources( eeschema_kiface_objects PRIVATE ${AGENTIC_SCH_SOURCES} )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/pcbnew/pcbnew.cpp ${AGENTIC_PCB_SOURCES}
              DIRECTORY ${CMAKE_SOURCE_DIR}/pcbnew
              APPEND PROPERTY INCLUDE_DIRECTORIES ${AGENTIC_INCLUDE_ROOT} )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/eeschema/eeschema.cpp ${AGENTIC_SCH_SOURCES}
              DIRECTORY ${CMAKE_SOURCE_DIR}/eeschema
              APPEND PROPERTY INCLUDE_DIRECTORIES ${AGENTIC_INCLUDE_ROOT} )

set_property( SOURCE ${CMAKE_SOURCE_DIR}/gerbview/gerbview.cpp ${AGENTIC_GERB_SOURCES}
              DIRECTORY ${CMAKE_SOURCE_DIR}/gerbview
              APPEND PROPERTY INCLUDE_DIRECTORIES ${AGENTIC_INCLUDE_ROOT} )

# The provider sources call the fork's core.  INTERFACE, so the kiface's own objects keep
# their upstream compile flags; the kiface modules and the tests that link the object
# libraries get agentic_core.
target_link_libraries( pcbnew_kiface_objects INTERFACE agentic_ui agentic_core )
target_link_libraries( eeschema_kiface_objects INTERFACE agentic_ui agentic_core )
target_link_libraries( gerbview_kiface_objects INTERFACE agentic_ui agentic_core )
