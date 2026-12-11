cmake_minimum_required(VERSION 3.22)

if(NOT EXISTS "${BACKLANE_RUNTIME_ROOT}/backlane.ini")
    file(MAKE_DIRECTORY "${BACKLANE_RUNTIME_ROOT}")
    file(COPY "${CMAKE_CURRENT_LIST_DIR}/../config/backlane.ini"
        DESTINATION "${BACKLANE_RUNTIME_ROOT}")
endif()
