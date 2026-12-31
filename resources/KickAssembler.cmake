#[[
    Something like a partial KickAssembler-CMake-Integration
    ========================================================
    Already implemented features:
    - Kickassembler target generation:
        - to "create one KickAssembler Run" - we know that could build a full demo.
        - one main source file, one main output file name required
    - turns on KickAssembler debug-switch and debug info file dumping if on "DEBUG|RELWITHDEBINFO"-builds

    Optional switch: "SYMBOLS" - turns on symbol generation (KickAssembler: "-symbolfile")
    Optional single value parameters:
        -   "DEST_DIR": to move the generated file ${OUTPUT_NAME} into after success
        -   "CPP_INCL": to create a CPP header file from the symbol file (value is the target file name)
            -   automatically turns on "SYMBOLS"
        -   "CPP_NS":   if this option is given, all constants within the generated header file are placed
                        inside this namespace.  If no CPP_INCL target file is given, the option is ignored.
    Optional multi value parameters:
        -   "INCLUDES": not explicitly needed by kickassembler, but helps keeping the CMake build system
                        cleanly organized, if all included assembly sources are given
        -   "LIBDIRS":  what the name says …
        -   "DEFINES":  what the name says … (remember: KickAssembler only allows named defines
                                                         - BUT THEY HAVE NO VALUE - defined or not.)
        -   "DEPENDENT_TARGETS":    a list of CMake buildsystem targets (should already exist), that should
                                    depend on this current assembly target.

    CPP Header file generation:
    KickAssembler can generate symbolfiles and debug dumps.  While the debug dumps contain detailed
    structured and parseable information, it contains way too much to be true.
    The symbolfiles on the other hand are dumped to be "re-importable" by the assembler.  So all they
    contain are label, structured label and namespace definitions.  Those are like 3 RegEx away from
    being live-importable:
        -   simple assembly-labels are converted to "constexpr uin16_t ${NAME} = ${VALUE};"
        -   structured labels get converted into a uint16_t-based "enum class ${TOP_LABEL}",
            containing all sub-labels as enumerated '${NAME} = ${VALUE}' pairs.
        -   namespaces are handled pretty much the same as structured labels: they enum class base
            type is 'uint8_t'
    The generated header file includes <cstdint> itself to provide for uint8_t and uint16_t.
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
                cmake_path( REPLACE_EXTENSION _MAIN_SOURCE LAST_ONLY "sym" OUTPUT_VARIABLE _SYM )
                    set( _SYMBOLS -symbolfile )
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
                        COMMAND ${CMAKE_COMMAND} -E copy "${CMAKE_CURRENT_BINARY_DIR}/${_OUTPUT_NAME}" "${_DEST_DIR}/${_OUTPUT_NAME}"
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
    set( RE_nazi "[.]namespace ([a-zA-Z_][a-zA-Z_0-9]*) {[^{}]*}\n" )

    function( get_complex_list CPX REPLACEMENT_RE NAME_VAR ITEMS_VAR )
        unset( ${ITEMS_VAR} )
        string( REGEX REPLACE "${${REPLACEMENT_RE}}" "\\1" ${NAME_VAR} "${${CPX}}" )
        string( REGEX MATCHALL "${RE_simple}" _smp "${${CPX}}" )
        if ( NOT _smp ) # no simple items - a label may simply have started at a block start.
            string( REGEX REPLACE "${${REPLACEMENT_RE}}" "\\1 = 0x\\2" ${NAME_VAR} "${${CPX}}" )
        else()
            foreach( _i IN LISTS _smp )
                string( REGEX REPLACE "${RE_simple}" "\\1 = 0x\\2" _i "${_i}" )
                list( APPEND ${ITEMS_VAR} "${_i}" )
            endforeach()
        endif()
        return( PROPAGATE ${NAME_VAR} ${ITEMS_VAR} )
    endfunction()

    function( sort_labels L )
        string( REPLACE "\n" ";" _t "${${L}}" )
        # CMake can sort alphabetically on one hand, but numerically would be better!
        # but all tries will involve double-dereferencing the whole crap, so POSTPONED!
        list( SORT _t )
        list( JOIN _t "\n" ${L} )
        return( PROPAGATE ${L} )
    endfunction()

    # First step: split up input into the 3 classes of lines / multilines
    # → REGEX_MATCHALL provides for arrays of matched REs
    string( REGEX MATCHALL ${RE_multi} _m "${_d}" )
    string( REGEX MATCHALL ${RE_nazi} _n "${_d}" )
    # remove multi and nazis from _s → simple ones
    string( REGEX REPLACE ${RE_multi} "" _s "${_d}" )
    string( REGEX REPLACE ${RE_nazi} "" _s "${_s}" )

    # simple lines: replace the ".label" as well as the dollar sign (and make a list from it)
    string( REGEX REPLACE ${RE_simple} "\t\\1 = 0x\\2\n" _d "${_s}" )
    sort_labels( _d )

    # complex lines: ignore complexity, make'em simple. Complex labels are not needed!
    foreach( _cl IN LISTS _m )
        message( NOTICE "multi-Label")
        get_complex_list( _cl RE_multi CLN CLIT )
        if ( CLIT ) # not an empty list?
            list( JOIN CLIT ", " CLIT )
            string( CONFIGURE "\tenum class @CLN@ : uint16_t { @CLIT@ };" CLN @ONLY )
            string( APPEND _ENUMS "\n${CLN}" )
        else()
            list( APPEND _d "\tconstexpr uint16_t ${CLN}" )
        endif()
    endforeach()

    # nazi lines: here, complexity is what we would like to parse to make it an enumeration thing …
    foreach( _nl IN LISTS _n )
        get_complex_list( _nl RE_nazi CLN CLIT )
        if ( CLIT ) # not an empty list?
            list( TRANSFORM CLIT PREPEND "\t\tstatic constexpr uint8_t " )
            list( JOIN CLIT ";\n" CLIT )
            string( CONFIGURE "\tstruct @CLN@ {\n@CLIT@;\t};" CLN @ONLY )
            string( APPEND _ENUMS "\n${CLN}" )
        else()
            list( APPEND _d "\tconstexpr uint16_t ${CLN}" )
        endif()
    endforeach()

    # make every line a valid CPP statement
    string( REGEX REPLACE "\t([^\n]+)" "\tconstexpr uint16_t \\1;" _o "${_d}" )
    if ( NS )
        file( CONFIGURE OUTPUT "${OUTPUT}" CONTENT [=[
#include <cstdint>

namespace @NS@ {
    // Enumerations compiled from '@INPUT@'s complex labels and namespaces
@_ENUMS@;

    // Constants compiled from '@INPUT@'s labels
@_o@
}
]=]     @ONLY )
    else()
        file( CONFIGURE OUTPUT "${OUTPUT}" CONTENT [=[
#include <cstdint>
    // Enumerations compiled from '@INPUT@'s complex labels and namespaces
@_ENUMS@

    // Constants compiled from '@INPUT@'s labels
@_o@
]=]     @ONLY )
    endif()
endif()
