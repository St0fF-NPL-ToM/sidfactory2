#[[
    CMakeLists Project file for SIDFactoryII
    ----------------------------------------
    This is a try to get one buildsystem working on all 3 major OS.
        by St0fF/NPL^ToM 2026    → ATMDS subdirectory

    Oh, and by the way ... this part includes are Driver Assembly!
    Using the freshly created "KickAssembler.cmake", see resources folder.
]]
cmake_minimum_required( VERSION 4.2 )

add_subdirectory( V3 )
add_subdirectory( V4 )
