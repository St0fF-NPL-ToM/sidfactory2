#[[
    Something like a partial KickAssembler-CMake-Integration
    ========================================================
    Already implemented features:
    - Kickassembler target generation:
        - to "create one KickAssembler Run" - we know that could build a full demo.
        - one main source file, one main output file name required

]]
cmake_minimum_required( VERSION 4.2 )

if ( NOT CMAKE_SCRIPT_MODE_FILE STREQUAL CMAKE_CURRENT_LIST_FILE )
    # Additional targets here: the Driver itself!
    find_package( Java REQUIRED COMPONENTS Runtime )
    # simple configuration: have the JAR somewhere
    set( CACHE{KICKASSEMBLER_JAR} TYPE FILEPATH HELP "Where is KickAssembler's jar file?" VALUE "" )
    Msg( "KickAssembler: $CACHE{KICKASSEMBLER_JAR}" )

    function( add_kick_target TGT_NAME )
        if ( Java_JAVA_EXECUTABLE AND KICKASSEMBLER_JAR )
            cmake_parse_arguments( PARSE_ARGV 1 "" "SYMBOLS" "MAIN_SOURCE;OUTPUT_NAME;DEST_DIR;CPP_INCL;CPP_NS" "INCLUDES;DEPENDENT_TARGETS;LIBDIRS;DEFINES" )
            if ( _MAIN_SOURCE AND _OUTPUT_NAME AND _DEST_DIR )
                # list expansion does not work as I'd like it …
                list( TRANSFORM _LIBDIRS PREPEND "-libdir;")
                list( TRANSFORM _DEFINES PREPEND "-define;")
                unset( _BYPROD )
                if ( CMAKE_BUILD_TYPE MATCHES ".*Deb.*" )
                    set( _DEBUG -debug -debugdump )
                    cmake_path( REPLACE_EXTENSION _OUTPUT_NAME LAST_ONLY "dbg" OUTPUT_VARIABLE _BY )
                    list( APPEND _BYPROD ${_BY} )
                else()
                    unset( _DEBUG )
                endif()
                if ( _CPP_INCL ) # Creation of a CPP include file was requested: this requires a symbolfile post-processing
                    set( _SYMBOLS 1 )
                endif()
                if ( _SYMBOLS )
                    set( _SYMBOLS -symbolfile )
                    cmake_path( REPLACE_EXTENSION _OUTPUT_NAME LAST_ONLY "sym" OUTPUT_VARIABLE _SYM )
                    list( APPEND _BYPROD ${_SYM} )
                else()
                    unset( _SYMBOLS )
                endif()
                add_custom_command( OUTPUT ${_OUTPUT_NAME} WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" COMMAND_EXPAND_LISTS
                    COMMAND ${Java_JAVA_EXECUTABLE} -jar ${KICKASSEMBLER_JAR} -odir "${CMAKE_CURRENT_BINARY_DIR}" ${_LIBDIRS} ${_DEFINES} ${_DEBUG} ${_SYMBOLS} ${_MAIN_SOURCE}
                    MAIN_DEPENDENCY ${_MAIN_SOURCE}
                    DEPENDS ${_INCLUDES} BYPRODUCTS ${_BYPROD}
                    USES_TERMINAL COMMENT "Building ${_MAIN_SOURCE}"
                    )
                if ( _CPP_INCL )
                    add_custom_target( ${TGT_NAME} ALL DEPENDS ${_OUTPUT_NAME} SOURCES ${_SYM}
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_BINARY_DIR}/${_OUTPUT_NAME}" "${_DEST_DIR}"
                        COMMAND ${CMAKE_COMMAND} -D "INPUT=${_SYM}" -D "OUTPUT=${CMAKE_CURRENT_SOURCE_DIR}/${_CPP_INCL}" -D "NS=${_CPP_NS}" -P ${CMAKE_CURRENT_FUNCTION_LIST_FILE}
                        USES_TERMINAL COMMENT "Produce constants from assembly output and move driver to resources folder …"
                    )
                else()
                    add_custom_target( ${TGT_NAME} ALL DEPENDS ${_OUTPUT_NAME}
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_BINARY_DIR}/${_OUTPUT_NAME}" "${_DEST_DIR}"
                        USES_TERMINAL COMMENT "Moving driver to resource/drivers folder"
                    )
                endif()
                foreach( _dt IN LISTS _DEPENDENT_TARGETS )
                    add_dependencies( ${_dt} ${TGT_NAME} )
                endforeach()
                Msg( "Added KickAssembler target '${TGT_NAME}', made dependent:" LIST ${_DEPENDENT_TARGETS} )
            else()
                Msg( FATAL "Sorry, those parameters are required for a KickAss-target:" LIST "MAIN_SOURCE;OUTPUT_NAME;DEST_DIR" )
            endif()
        else()
            Msg( WARN "Cannot add a kick assembler target, as it cannot be built." )
        endif()
    endfunction( add_kick_target )

elseif ( INPUT AND OUTPUT )

    message( STATUS "Running the script, Gunnar's missing in his lab … input=${INPUT}, output=${OUTPUT}" )
    file( READ ${INPUT} _d )
    # regex-retrieve simple label lines
    set( RE_simple "[.]label ([a-zA-Z_][a-zA-Z_0-9]*)=[$]([0-9a-fA-F]+)\n" )
    set( RE_multi "[.]label ([a-zA-Z_][a-zA-Z_0-9]*)=[$]([0-9a-fA-F]+) {[^{}]*}\n" )
    string( REGEX REPLACE ${RE_simple} "" _m "${_d}" )
    string( REGEX REPLACE ${RE_multi} "" _s "${_d}" )
    # simple lines: replace the ".label" as well as the dollar sign
    string( REGEX REPLACE ${RE_simple} "\t\\1 = 0x\\2\n" _d "${_s}" )
    # complex lines: ignore complexity, make'em simple.
    string( REGEX REPLACE ${RE_multi} "\t\\1 = 0x\\2\n" _o "${_m}" )
    string( CONCAT _d "${_d}" "${_o}" )
    # make every line a valid CPP statement
    string( REGEX REPLACE "\t([^\n]+)" "\tconstexpr uint16_t \\1;" _o "${_d}" )
    if ( NS )
        file( CONFIGURE OUTPUT "${OUTPUT}" CONTENT [=[
#include <cstdint>

namespace @NS@ {
    // Constants compiled from '@INPUT@'
@_o@
}
]=]     @ONLY )
    else()
        file( CONFIGURE OUTPUT "${OUTPUT}" CONTENT [=[
#include <cstdint>

    // Constants compiled from '@INPUT@'
@_o@
]=]     @ONLY )
    endif()
endif()
