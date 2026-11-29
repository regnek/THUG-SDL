cmake_minimum_required(VERSION 3.10)

set(PROJECT_NAME_VAR "THUG_SDL")
project(${PROJECT_NAME_VAR})

set(SRC "${CMAKE_SOURCE_DIR}/src")

set(SOURCE_FILES
	"${SRC}/main.cpp"
	"${SRC}/exports.def"
	"${SRC}/Resources/Resources.rc"
	"${SRC}/patch.cpp"
	"${SRC}/config.cpp"
	"${SRC}/input.cpp"
	"${SRC}/Flickit/flickit.cpp"
	"${SRC}/Flickit/flickit_game.cpp"
	"${SRC}/Flickit/frames_game.cpp"
	"${SRC}/Flickit/game.cpp"
	"${SRC}/Flickit/memory.cpp"
	"${SRC}/Flickit/bigworld.cpp"
	"${SRC}/Flickit/camrel_game.cpp"
	"${SRC}/Flickit/fardetail_game.cpp"
	"${SRC}/Flickit/areas_game.cpp"
	"${SRC}/Flickit/worldmap_game.cpp"
	"${SRC}/Flickit/drive_game.cpp"
	"${SRC}/Flickit/heli_game.cpp"
	"${SRC}/Flickit/players_game.cpp"
	"${SRC}/Flickit/daynight_game.cpp"
	"${SRC}/Flickit/guard_game.cpp"
	"${SRC}/script.cpp"
	"${SRC}/displayconfig.cpp"
	"${SRC}/observemenu.cpp"
	"${SRC}/Logger/Logger.cpp"
	"${SRC}/Logger/ErrorManager.cpp"
	"${SRC}/QB/LazyStruct.cpp"
	"${SRC}/QB/LazyArray.cpp"
	"${SRC}/QB/QB.cpp"
	"${SRC}/QB/QBKey.cpp"
	"${SRC}/QB/CFuncs.cpp"
	"${SRC}/Mod/mod_template.cpp"
	"${SRC}/modloader.cpp"
	"${SRC}/event.cpp"
	"${SRC}/Util/sb.cpp"
)

set(HEADER_FILES
	"${SRC}/Resources/Resources.h"
	"${SRC}/d3d9.h"
	"${SRC}/patch.h"
	"${SRC}/config.h"
	"${SRC}/input.h"
	"${SRC}/Flickit/flickit.h"
	"${SRC}/Flickit/flickit_game.h"
	"${SRC}/Flickit/flickit_pose.h"
	"${SRC}/Flickit/frames.h"
	"${SRC}/Flickit/frames_game.h"
	"${SRC}/Flickit/game.h"
	"${SRC}/Flickit/str.h"
	"${SRC}/Flickit/memory.h"
	"${SRC}/Flickit/bigworld.h"
	"${SRC}/Flickit/facelist.h"
	"${SRC}/Flickit/camrel.h"
	"${SRC}/Flickit/camrel_game.h"
	"${SRC}/Flickit/fardetail.h"
	"${SRC}/Flickit/fardetail_game.h"
	"${SRC}/Flickit/areas.h"
	"${SRC}/Flickit/areas_game.h"
	"${SRC}/Flickit/worldmap.h"
	"${SRC}/Flickit/worldmap_game.h"
	"${SRC}/Flickit/drive.h"
	"${SRC}/Flickit/drive_game.h"
	"${SRC}/Flickit/crash.h"
	"${SRC}/Flickit/peds.h"
	"${SRC}/Flickit/flickit_cars_qb.h"
	"${SRC}/Flickit/heli.h"
	"${SRC}/Flickit/heli_game.h"
	"${SRC}/Flickit/flickit_heli_qb.h"
	"${SRC}/Flickit/players.h"
	"${SRC}/Flickit/gamefiles.h"
	"${SRC}/Flickit/players_game.h"
	"${SRC}/Flickit/flickit_players_qb.h"
	"${SRC}/Flickit/daynight.h"
	"${SRC}/Flickit/daynight_game.h"
	"${SRC}/Flickit/flickit_daynight_qb.h"
	"${SRC}/Flickit/nodenames.h"
	"${SRC}/Flickit/autosave.h"
	"${SRC}/Flickit/watchdog.h"
	"${SRC}/Flickit/guard.h"
	"${SRC}/Flickit/guard_game.h"
	"${SRC}/displayconfig.h"
	"${SRC}/observemenu.h"
	"${SRC}/script.h"
	"${SRC}/keycodes.h"
	"${SRC}/Logger/Logger.h"
	"${SRC}/Logger/ErrorManager.h"
	"${SRC}/QB/LazyStruct.h"
	"${SRC}/QB/LazyArray.h"
	"${SRC}/QB/malloc.h"
	"${SRC}/QB/QB.h"
	"${SRC}/QB/QBKey.h"
	"${SRC}/QB/CFuncs.h"
	"${SRC}/QB/scriptcontent.h"
	"${SRC}/Mod/mod_template.h"
	"${SRC}/modloader.h"
	"${SRC}/event.h"
	"${SRC}/Util/sb.h"
)

find_package(SDL2 REQUIRED)
list(APPEND LIBS
	SDL2::SDL2
	SDL2::SDL2main
)
list(APPEND INCLUDES ${SDL2_INCLUDE_DIRS})

add_library(${PROJECT_NAME_VAR} SHARED)

target_sources(${PROJECT_NAME_VAR} PRIVATE
	${SOURCE_FILES}
	${HEADER_FILES}
)

target_link_libraries(${PROJECT_NAME_VAR} PUBLIC ${LIBS} dbghelp)

target_include_directories(${PROJECT_NAME_VAR} PUBLIC
	"${PROJECT_SOURCE_DIR}/src"
	${INCLUDES}
)

set_source_files_properties(exports.def PROPERTIES HEADER_FILE_ONLY TRUE)

# The commit it was built from (the CI passes -DFLICKIT_BUILD=<sha>): written at the head of each run in
# flickit_watchdog.txt, so that a report says which build it came from
if(DEFINED FLICKIT_BUILD AND NOT FLICKIT_BUILD STREQUAL "")
	target_compile_definitions(${PROJECT_NAME_VAR} PRIVATE FLICKIT_BUILD="${FLICKIT_BUILD}")
endif()

set_target_properties(
    ${PROJECT_NAME_VAR} 
    PROPERTIES 
        OUTPUT_NAME "thugsdl"
)

# A map of the DLL next to it (thugsdl.map), for telling which function an address in it is in
if(MSVC)
	set_property(TARGET ${PROJECT_NAME_VAR} APPEND_STRING PROPERTY LINK_FLAGS " /MAP")
endif()

# The guard's breakpoint tried on Windows itself, outside the game (the CI runs it): not part of the DLL
if(WIN32)
	add_executable(guard_windows_test EXCLUDE_FROM_ALL "${CMAKE_SOURCE_DIR}/tests/guard_windows_test.cpp")
	target_include_directories(guard_windows_test PRIVATE "${SRC}")
	# The watch on the frames, watching a program that plays the game's part (the CI runs it too)
	add_executable(frames_windows_test EXCLUDE_FROM_ALL "${CMAKE_SOURCE_DIR}/tests/frames_windows_test.cpp")
	target_include_directories(frames_windows_test PRIVATE "${SRC}")
	target_link_libraries(frames_windows_test PRIVATE winmm)
endif()

add_executable(tsdl-launcher)

set(LSRC "${CMAKE_SOURCE_DIR}/launcher")

set(LSOURCE_FILES
	"${LSRC}/main.c"
	"${LSRC}/pgui.c"
	"${LSRC}/pagegeneral.c"
	"${LSRC}/pagekeyboard.c"
	"${LSRC}/pagegamepad.c"
	"${LSRC}/pagecontrol.c"
	"${LSRC}/Resources.rc"
)

set (LHEADER_FILES
	"${LSRC}/pgui.h"
	"${LSRC}/pagegeneral.h"
	"${LSRC}/pagekeyboard.h"
	"${LSRC}/pagegamepad.h"
	"${LSRC}/pagecontrol.h"
	"${LSRC}/global.h"
	"${LSRC}/Resources.h"
)

target_sources(tsdl-launcher PUBLIC 
	${LSOURCE_FILES}
	${LHEADER_FILES}
)
target_link_libraries(tsdl-launcher PRIVATE 
	${LIBS}
	comctl32.lib
	UxTheme.lib
)
target_include_directories(tsdl-launcher PUBLIC
	"${PROJECT_SOURCE_DIR}/src"
	${INCLUDES}
)

set_target_properties(tsdl-launcher 
	PROPERTIES 
	    OUTPUT_NAME "THUG-SDL Launcher"
)

add_executable(thugsdlpatcher)

target_sources(thugsdlpatcher PUBLIC
	"${CMAKE_SOURCE_DIR}/patcher/main.c"
)

target_include_directories(thugsdlpatcher PUBLIC
	"${CMAKE_SOURCE_DIR}/src"
	${THIRDPARTY}
)