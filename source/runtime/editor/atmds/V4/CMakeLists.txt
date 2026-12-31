#[[
    CMakeLists Project file for SIDFactoryII
    ----------------------------------------
    This is a try to get one buildsystem working on all 3 major OS.
        by St0fF/NPL^ToM 2026    → ATMDS-v4 subdirectory

    Oh, and by the way ... this part includes are Driver Assembly!
    Using the freshly created "KickAssembler.cmake", see resources folder.
]]
cmake_minimum_required( VERSION 4.2 )

set( DRV_TGT ATMDS4_Driver )
file( STRINGS "iteration/Version.asm" ATMDS_4_VERSION REGEX ".const main_verstr = \"(.*)\"" )
set( ATMDS_4_VERSION ${CMAKE_MATCH_1} )

target_include_directories( SIDFactoryII PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} )
set( CONST
    ATMDS_4-const.h
)
set( HEADERS ${CONST}
    ATMDS_4-DataDesign.h
    driver_arch_atmds4.h
)
set( SOURCES
    ATMDS_4-DataDesign.cpp
    driver_arch_atmds4.cpp
)
set( DRV "main.asm" )
file( GLOB DRV_HDRS "iteration/*.asm" )
set( OTHERS ${DRV} ${DVR_HDRS} )
target_sources( SIDFactoryII PRIVATE ${SOURCES} )
target_sources( SIDFactoryII PRIVATE FILE_SET headers TYPE HEADERS FILES ${HEADERS} )
target_sources( SIDFactoryII PRIVATE FILE_SET resources TYPE HEADERS FILES ${OTHERS} )

if ( Java_JAVA_EXECUTABLE AND KICKASSEMBLER_JAR AND DRV )
# Additional targets here: the Driver itself!
    set( DRV_PRG "ATMDS-4-${ATMDS_4_VERSION}.prg" )
    add_kick_target( ${DRV_TGT} MAIN_SOURCE ${DRV} OUTPUT_NAME ${DRV_PRG}
        INCLUDES ${DRV_HDRS} CPP_INCL "${CONST}" CPP_NS "ATMDS_4"
        LIBDIRS ${SF2_DRIVER_LIBS} DEFINES ASSEMBLE_SF2_DRIVER EDITOR_LAYOUT
        DEST_DIR "${CMAKE_SOURCE_DIR}/resources/drivers"
        DEPENDENT_TARGETS SIDFactoryII
    )
else()
    Msg( WARN "\n${DRV_TGT}-Driver is not being built!\n\n" )
endif()
