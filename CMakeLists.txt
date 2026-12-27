cmake_minimum_required(VERSION 3.19)
project(claude_code_loader C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(claude_forebay ${CMAKE_CURRENT_SOURCE_DIR}/siblings/forebay-library)
if(NOT EXISTS ${claude_forebay}/siblings/library/CMakeLists.txt)
    message(FATAL_ERROR "siblings/forebay-library and its nested library are missing: run naula siblings")
endif()

include(${claude_forebay}/siblings/library/cmake/sanitizers.cmake)

option(CLAUDE_CODE_LOADER_TESTS "Build the tests, and the host proof kit they run on" ON)
set(SPISOR_HOST_PROOF_KIT ${CLAUDE_CODE_LOADER_TESTS})
set(SPISOR_PROGRAM ON)
add_subdirectory(${claude_forebay} ${PROJECT_BINARY_DIR}/siblings/forebay-library EXCLUDE_FROM_ALL)
include(${claude_forebay}/siblings/library/cmake/allocation_check.cmake)
include(${claude_forebay}/siblings/library/cmake/link_graph.cmake)
spisor_refuse_plain_allocation(${CMAKE_CURRENT_SOURCE_DIR}/src)

add_library(claude_objects OBJECT
    src/address_text.c
    src/background_jobs.c
    src/claude.c
    src/entry.c
    src/environment/address.c
    src/environment/awaited.c
    src/environment/carried_settings.c
    src/environment/compaction.c
    src/environment/environment.c
    src/environment/gateway_sign_in.c
    src/environment/inner_claude.c
    src/environment/lines.c
    src/environment/layer_refusal.c
    src/environment/listing.c
    src/environment/managed_settings.c
    src/environment/models.c
    src/environment/no_front_door.c
    src/environment/other_service.c
    src/environment/own_header.c
    src/environment/own_proxy.c
    src/environment/sandbox_paths.c
    src/environment/session_settings.c
    src/environment/settings_files.c
    src/environment/settings_rules.c
    src/environment/settled_start.c
    src/environment/uncounted_settings.c
    src/environment/unheld_start.c
    src/environment/variable_names.c
    src/environment/emptied_token.c
    src/environment/settings_arguments.c
    src/environment/settings_layers.c
    src/environment/sizes.c
    src/environment/tiers.c
    src/environment/users_address.c
    src/environment/variables.c
    src/environment/warnings.c
    src/environment/window.c
    src/find_claude.c
    src/fitting_lines.c
    src/folder_names.c
    src/session_file.c
    src/model_answers.c
    src/model_choices.c
    src/model_words.c
    src/own_login.c
    src/register.c
    src/service_refusal.c
    src/settings_file.c
    src/settled_changes.c
    src/temporary_folder.c
    src/woken_session.c
    src/stoppable_fetch.c
    src/text.c)
target_include_directories(claude_objects PUBLIC src ${forebay_library_SOURCE_DIR}/include)
target_link_libraries(claude_objects PUBLIC spisor_program naula download forebay_model_map)
spisor_strict_warnings(claude_objects)
# What spisor_program holds of runtime and no public header offers yet: its threads, its random source, the removal of a file.
set_property(SOURCE src/stoppable_fetch.c src/session_file.c APPEND PROPERTY
    INCLUDE_DIRECTORIES ${spisor_library_SOURCE_DIR}/runtime/src)

# What starts Claude Code, apart from the two files a test puts a stand-in for: what forms the layers, and where an
# organization keeps its settings.
add_library(claude_start_objects OBJECT
    src/current_folder.c
    src/launch.c
    src/launch_providers.c
    src/launch_settings.c
    src/main.c
    src/open.c
    src/run_claude.c
    src/settings_sources.c)
target_link_libraries(claude_start_objects PUBLIC claude_objects)
spisor_strict_warnings(claude_start_objects)

add_executable(claude-code-loader src/layers.c src/managed_here.c)
target_link_libraries(claude-code-loader PRIVATE claude_start_objects claude_objects spisor_allocator)
spisor_strict_warnings(claude-code-loader)

if(CLAUDE_CODE_LOADER_TESTS)
    enable_testing()
    include(${spisor_library_SOURCE_DIR}/cmake/test_timeouts.cmake)
    spisor_refuse_unbounded_tests("${CMAKE_CURRENT_SOURCE_DIR}")
    add_subdirectory(test)
endif()

spisor_refuse_test_only_links("${CMAKE_CURRENT_SOURCE_DIR}")
