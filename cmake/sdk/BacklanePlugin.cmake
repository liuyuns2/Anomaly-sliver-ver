include(CMakeParseArguments)

# backlane_add_plugin(<target>
#     SOURCES <source>...
#     MANIFEST <manifest.json>
#     [PACKAGE_NAME <name>] [OUTPUT_DIRECTORY <directory>]
#     [RESOURCE_DIRECTORIES <directory>...]
#     [BUNDLED_TARGETS <target>...]
#     [C_ONLY] [NO_RELEASE] [TEST_PLUGIN])
#
# Builds one plugin package and owns its packaging rules, so a package can never be
# missing from a runtime tree: `plugin.dll` and the manifest land in the package
# directory, and the same package directory is what gets installed.
#
#   - the package installs into `Backlane/plugins/<PACKAGE_NAME>` of the GameRuntime
#     component, and the `locales`, `assets` and `profile` directories next to the manifest are
#     mirrored into the package directory and installed with it;
#   - TEST_PLUGIN marks a developer test package: it is built and installed only when
#     BACKLANE_BUILD_TEST_PLUGINS is ON, and it then installs into the TestPlugins component
#     instead of GameRuntime;
#   - NO_RELEASE builds the package without installing it at all.
#   - RESOURCE_DIRECTORIES adds package data beside the standard resource folders;
#     BUNDLED_TARGETS adds companion executables/libraries to the same package.
function(backlane_add_plugin target)
    set(options C_ONLY NO_RELEASE TEST_PLUGIN)
    set(oneValueArgs MANIFEST PACKAGE_NAME OUTPUT_DIRECTORY)
    set(multiValueArgs SOURCES RESOURCE_DIRECTORIES BUNDLED_TARGETS)
    cmake_parse_arguments(BACKLANE "${options}" "${oneValueArgs}" "${multiValueArgs}" ${ARGN})
    # A test package is opt-in: without the switch it is not built at all, so nothing has to
    # depend on, install or validate a target that does not exist. BACKLANE_BUILD_TEST_PLUGINS
    # is declared by the Backlane build; a project that does not define it builds no test
    # package.
    if(BACKLANE_TEST_PLUGIN AND NOT BACKLANE_BUILD_TEST_PLUGINS)
        return()
    endif()
    if(NOT BACKLANE_SOURCES)
        message(FATAL_ERROR "backlane_add_plugin(${target}) requires SOURCES")
    endif()
    if(NOT BACKLANE_MANIFEST)
        message(FATAL_ERROR "backlane_add_plugin(${target}) requires MANIFEST")
    endif()
    if(NOT IS_ABSOLUTE "${BACKLANE_MANIFEST}")
        set(BACKLANE_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/${BACKLANE_MANIFEST}")
    endif()
    if(NOT EXISTS "${BACKLANE_MANIFEST}")
        message(FATAL_ERROR "plugin manifest does not exist: ${BACKLANE_MANIFEST}")
    endif()
    if(NOT BACKLANE_PACKAGE_NAME)
        set(BACKLANE_PACKAGE_NAME "${target}")
    endif()
    if(NOT BACKLANE_OUTPUT_DIRECTORY)
        set(BACKLANE_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/package/${BACKLANE_PACKAGE_NAME}")
    endif()
    add_library(${target} SHARED ${BACKLANE_SOURCES})
    target_link_libraries(${target} PRIVATE Backlane::sdk)
    set_target_properties(${target} PROPERTIES
        PREFIX ""
        OUTPUT_NAME "plugin"
        # Every plugin package produces `plugin.dll`, so the symbols are named after the
        # package instead: a shared PDB name would make the packages indistinguishable in
        # the Symbols component.
        PDB_NAME "${BACKLANE_PACKAGE_NAME}"
        RUNTIME_OUTPUT_DIRECTORY "$<1:${BACKLANE_OUTPUT_DIRECTORY}>"
        LIBRARY_OUTPUT_DIRECTORY "$<1:${BACKLANE_OUTPUT_DIRECTORY}>"
        ARCHIVE_OUTPUT_DIRECTORY "$<1:${BACKLANE_OUTPUT_DIRECTORY}>"
        PDB_OUTPUT_DIRECTORY "$<1:${BACKLANE_OUTPUT_DIRECTORY}>")
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 $<$<COMPILE_LANGUAGE:CXX>:/permissive->)
        if(NOT BACKLANE_C_ONLY)
            target_compile_options(${target} PRIVATE /EHsc)
        endif()
    endif()
    # Package data stays beside the manifest in both the build tree and installation.
    # Profiles hold plugin-owned signatures and layouts, separate from other assets.
    get_filename_component(backlane_package_source_directory "${BACKLANE_MANIFEST}" DIRECTORY)
    set(backlane_package_resource_directories locales assets profile ${BACKLANE_RESOURCE_DIRECTORIES})
    list(REMOVE_DUPLICATES backlane_package_resource_directories)
    set(backlane_existing_resource_directories)
    set(backlane_post_build_commands
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${BACKLANE_MANIFEST}" "$<TARGET_FILE_DIR:${target}>/manifest.json")
    if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.26")
        set(backlane_copy_dir_cmd copy_directory_if_different)
    else()
        set(backlane_copy_dir_cmd copy_directory)
    endif()
    foreach(backlane_resource_directory IN LISTS backlane_package_resource_directories)
        if(EXISTS "${backlane_package_source_directory}/${backlane_resource_directory}")
            list(APPEND backlane_existing_resource_directories "${backlane_resource_directory}")
            if(backlane_resource_directory STREQUAL "profile")
                list(APPEND backlane_post_build_commands
                    COMMAND "${CMAKE_COMMAND}" -E rm -rf "$<TARGET_FILE_DIR:${target}>/profile"
                    COMMAND "${CMAKE_COMMAND}" -E copy_directory
                            "${backlane_package_source_directory}/${backlane_resource_directory}"
                            "$<TARGET_FILE_DIR:${target}>/${backlane_resource_directory}")
            else()
                list(APPEND backlane_post_build_commands
                    COMMAND "${CMAKE_COMMAND}" -E ${backlane_copy_dir_cmd}
                            "${backlane_package_source_directory}/${backlane_resource_directory}"
                            "$<TARGET_FILE_DIR:${target}>/${backlane_resource_directory}")
            endif()
        endif()
    endforeach()
    set_property(TARGET ${target} PROPERTY BACKLANE_PACKAGE_DIRECTORY "${BACKLANE_OUTPUT_DIRECTORY}")
    set_target_properties(${target} PROPERTIES
        BACKLANE_PACKAGE_NAME "${BACKLANE_PACKAGE_NAME}"
        BACKLANE_PACKAGE_MANIFEST "${BACKLANE_MANIFEST}"
        BACKLANE_PACKAGE_RESOURCE_DIRECTORIES "${backlane_existing_resource_directories}"
        BACKLANE_PACKAGE_BUNDLED_TARGETS "${BACKLANE_BUNDLED_TARGETS}")
    foreach(backlane_bundled_target IN LISTS BACKLANE_BUNDLED_TARGETS)
        add_dependencies(${target} ${backlane_bundled_target})
        list(APPEND backlane_post_build_commands
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "$<TARGET_FILE:${backlane_bundled_target}>"
                    "$<TARGET_FILE_DIR:${target}>/$<TARGET_FILE_NAME:${backlane_bundled_target}>")
    endforeach()
    add_custom_command(TARGET ${target} POST_BUILD
        ${backlane_post_build_commands}
        VERBATIM)
    if(BACKLANE_NO_RELEASE)
        return()
    endif()
    set_property(GLOBAL APPEND PROPERTY BACKLANE_RELEASE_PLUGIN_TARGETS "${target}")
    if(BACKLANE_TEST_PLUGIN)
        set(backlane_package_component TestPlugins)
    else()
        set(backlane_package_component GameRuntime)
    endif()
    set_property(TARGET ${target} PROPERTY BACKLANE_PACKAGE_INSTALL_COMPONENT "${backlane_package_component}")
    set(backlane_package_directory "Backlane/plugins/${BACKLANE_PACKAGE_NAME}")
    install(TARGETS ${target}
        RUNTIME DESTINATION "${backlane_package_directory}" COMPONENT ${backlane_package_component}
        LIBRARY DESTINATION "${backlane_package_directory}" COMPONENT ${backlane_package_component})
    if(BACKLANE_BUNDLED_TARGETS)
        install(TARGETS ${BACKLANE_BUNDLED_TARGETS}
            RUNTIME DESTINATION "${backlane_package_directory}" COMPONENT ${backlane_package_component}
            LIBRARY DESTINATION "${backlane_package_directory}" COMPONENT ${backlane_package_component})
    endif()
    install(FILES "${BACKLANE_MANIFEST}"
        DESTINATION "${backlane_package_directory}" COMPONENT ${backlane_package_component})
    foreach(backlane_resource_directory IN LISTS backlane_package_resource_directories)
        if(EXISTS "${backlane_package_source_directory}/${backlane_resource_directory}")
            install(DIRECTORY "${backlane_package_source_directory}/${backlane_resource_directory}/"
                DESTINATION "${backlane_package_directory}/${backlane_resource_directory}"
                COMPONENT ${backlane_package_component})
        endif()
    endforeach()
endfunction()
