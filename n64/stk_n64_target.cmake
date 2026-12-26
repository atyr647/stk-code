# Included at the end of CMakeLists.txt for the N64: the console entry point,
# and the ROM image (ELF -> .z64 the way libdragon's n64.mk does it).
#
# STK's own main() is kept, renamed to stk_main; libdragon's runtime calls
# n64/compat/src/n64_main.cpp's main(), which sets the platform up and then
# hands over to it with a command line.
set_source_files_properties(${PROJECT_SOURCE_DIR}/src/main.cpp PROPERTIES
    COMPILE_DEFINITIONS "main=stk_main")
target_sources(supertuxkart PRIVATE ${STK_N64_DIR}/compat/src/n64_main.cpp
                                    ${STK_N64_DIR}/compat/src/n64_diag.cpp)
# --wrap targets are invisible to LTO's symbol resolution: keep this file out
set_source_files_properties(${STK_N64_DIR}/compat/src/n64_diag.cpp PROPERTIES
    COMPILE_OPTIONS "-fno-lto")
foreach(opt STK_N64_SCREEN_LOG STK_N64_CONSOLE STK_N64_LOG_HEAP STK_N64_LOG_DMA STK_N64_PROFILE)
    if(${opt})
        target_compile_definitions(supertuxkart PRIVATE ${opt}=1)
    endif()
endforeach()
foreach(opt STK_N64_LOG_HEAP STK_N64_PROFILE)
    if(${opt})
        set_property(SOURCE ${PROJECT_SOURCE_DIR}/src/main_loop.cpp
            ${PROJECT_SOURCE_DIR}/src/modes/world.cpp APPEND
            PROPERTY COMPILE_DEFINITIONS ${opt}=1)
    endif()
endforeach()
target_link_libraries(supertuxkart stk_n64_compat)
if(STK_N64_TINY3D AND NOT SERVER_ONLY)
    target_link_libraries(stk_n64_compat ${N64_DEPS_PREFIX}/lib/libt3d.a)
endif()
if(STK_N64_PAGED AND NOT SERVER_ONLY)
    set_property(SOURCE ${PROJECT_SOURCE_DIR}/src/race/race_manager.cpp
        ${STK_N64_DIR}/compat/src/n64_diag.cpp
        APPEND PROPERTY COMPILE_DEFINITIONS STK_N64_PAGED=1)
    # n64/compat/src/pager.c: the paged linker script, the long-calls
    # libstdc++, and the entry file kept out of LTO (it stays resident)
    # (the long-calls libstdc++ must come before the toolchain's lib dir,
    # which holds the stock one)
    string(REPLACE "${N64_LIBDIR}/n64.ld" "${STK_N64_DIR}/n64_paged.ld"
           CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS}")
    string(REPLACE "-L${N64_LIBDIR}"
           "-L${N64_DEPS_PREFIX}/lib/longcalls -L${N64_LIBDIR}"
           CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS}")
    set_property(SOURCE ${STK_N64_DIR}/compat/src/n64_main.cpp APPEND PROPERTY
        COMPILE_OPTIONS -fno-lto)
    set_property(TARGET supertuxkart APPEND PROPERTY LINK_DEPENDS
        ${STK_N64_DIR}/n64_paged.ld ${STK_N64_DIR}/n64_paged_hot.ld)
    # n64_paged.ld includes n64_paged_hot.ld (n64/tools/n64_hot_order.py)
    target_link_options(supertuxkart PRIVATE "-L${STK_N64_DIR}")
    # nothing calls into pager.c (it starts from a constructor): pull it
    # out of libstk_n64_compat.a explicitly
    target_link_options(supertuxkart PRIVATE "-Wl,--undefined=stk_n64_pager_faults")
endif()
if(NOT SERVER_ONLY)
    # static library order: graphics_engine's occlusion culling uses Bullet,
    # vorbis uses ogg (pkg-config's flags list vorbis last)
    target_link_libraries(graphics_engine bulletcollision bulletmath)
    target_link_libraries(supertuxkart ${N64_DEPS_PREFIX}/lib/libogg.a)
endif()
# The build is -Oz (code shares the 8 MB with everything else), but at -Oz
# GCC calls even btVector3::operator+= out of line. Bullet and src/physics,
# most of a race's CPU time, are compiled at STK_N64_PHYSICS_OPT instead.
# Measured in ares (n64/tools/n64_profile.py, seeded race): more is not
# better here: the VR4300's instruction cache is 16 KB, and -Os on STK's
# own per-frame code (karts, AI, tracks) made the race 8% slower than -Oz.
option(STK_N64_FAST_PHYSICS "Compile Bullet and src/physics at STK_N64_PHYSICS_OPT" ON)
set(STK_N64_PHYSICS_OPT "-O2" CACHE STRING "Optimisation level for Bullet and src/physics")
if(STK_N64_FAST_PHYSICS)
    foreach(lib bulletmath bulletcollision bulletdynamics)
        target_compile_options(${lib} PRIVATE ${STK_N64_PHYSICS_OPT})
    endforeach()
    file(GLOB STK_N64_PHYSICS_SOURCES ${PROJECT_SOURCE_DIR}/src/physics/*.cpp)
    set_property(SOURCE ${STK_N64_PHYSICS_SOURCES} APPEND PROPERTY
        COMPILE_OPTIONS ${STK_N64_PHYSICS_OPT})
endif()
target_link_options(supertuxkart PRIVATE
    "-Wl,-Map=${CMAKE_BINARY_DIR}/supertuxkart.map")
target_link_options(supertuxkart PRIVATE "-Wl,--wrap=gettimeofday")
target_link_options(supertuxkart PRIVATE "-Wl,--wrap=abort" "-Wl,--wrap=_exit")
target_link_options(supertuxkart PRIVATE "-Wl,--wrap=stat")   # romfs_index.c
if(STK_N64_LOG_DMA)
    target_link_options(supertuxkart PRIVATE "-Wl,--wrap=dma_read")
endif()
# libdragon implements thread-local storage with an assembler macro that
# rewrites `rdhwr` (not a VR4300 instruction) -- injected into every file by
# -include ktls.h. With LTO the macro and the code using it must end up in the
# same assembly output, i.e. a single LTO partition.
if(CMAKE_INTERPROCEDURAL_OPTIMIZATION)
    target_link_options(supertuxkart PRIVATE "-flto-partition=one")
endif()
# see n64/compat/src/n64_diag.cpp, "Exception pointers on the o64 ABI"
target_link_options(supertuxkart PRIVATE
    "-Wl,--wrap=_Unwind_Resume" "-Wl,--wrap=__cxa_begin_catch"
    "-Wl,--wrap=__cxa_get_exception_ptr" "-Wl,--wrap=__cxa_call_unexpected")
