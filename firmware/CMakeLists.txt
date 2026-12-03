cmake_minimum_required(VERSION 3.16)

include($ENV{IDF_PATH}/tools/cmake/project.cmake)

# Verzija firmwarea: CI postavlja FW_VERSION (1.0.<broj builda>), lokalno "dev"
if(DEFINED ENV{FW_VERSION})
    set(PROJECT_VER "$ENV{FW_VERSION}")
else()
    set(PROJECT_VER "1.0.0-dev")
endif()

add_compile_options(-Wno-format -Wno-error=attributes)
project(tt_vent_display)
