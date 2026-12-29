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
    src/application.c
    src/auto_mode.c
    src/background_jobs.c
    src/checkout.c
    src/claude.c
    src/entry.c
    src/environment/address.c
    src/environment/awaited.c
    src/environment/carried_settings.c
    src/environment/compaction.c
    src/environment/environment.c
    src/environment/full_id.c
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
    src/hook.c
    src/hook_input.c
    src/hook_limit.c
    src/login.c
    src/model_answers.c
    src/model_choices.c
    src/model_words.c
    src/nothing_started.c
    src/now.c
    src/own_login.c
    src/pages/ago.c
    src/pages/application_page.c
    src/pages/claude_pages.c
    src/pages/claude_state.c
    src/pages/facts.c
    src/pages/home.c
    src/pages/login_words.c
    src/pages/model_rows.c
    src/pages/models.c
    src/pages/paint.c
    src/pages/programs.c
    src/pages/questions.c
    src/pages/plugin_pages.c
    src/pages/plugin_rows.c
    src/pages/plugin_work.c
    src/pages/plugins_page.c
    src/pages/question.c
    src/pages/auto_mode_page.c
    src/pages/settings_page.c
    src/pages/settings_rows.c
    src/pages/server_rows.c
    src/pages/servers_page.c
    src/pages/session_rows.c
    src/pages/sessions_page.c
    src/pages/texts.c
    src/path_in.c
    src/plugins.c
    src/real_folder.c
    src/register.c
    src/said.c
    src/server_address.c
    src/server_check.c
    src/server_sign_in.c
    src/servers.c
    src/sessions.c
    src/plain_file.c
    src/sessions_seen.c
    src/sessions_waiting.c
    src/shown_address.c
    src/settings_edit.c
    src/settings_file.c
    src/settled_changes.c
    src/login_method.c
    src/settled_login.c
    src/start_overruled.c
    src/start_settings.c
    src/stoppable_fetch.c
    src/temporary_folder.c
    src/woken_session.c
    src/text.c
    src/told_at_launch.c
    src/version.c
    src/visible_text.c)
target_include_directories(claude_objects PUBLIC src ${forebay_library_SOURCE_DIR}/include)
target_link_libraries(claude_objects PUBLIC spisor_program naula download forebay_model_map)
spisor_strict_warnings(claude_objects)
# The form Windows takes a long path in, which no public header offers yet.
set_property(SOURCE src/folder_names.c src/plain_file.c APPEND PROPERTY INCLUDE_DIRECTORIES ${spisor_library_SOURCE_DIR}/src)
# The threads, the random source, the removal of a file and the JSON editor of runtime, and the reader of this process's
# environment, which spisor_program holds and no public header offers yet.
set_property(SOURCE src/hook_limit.c src/session_file.c src/start_settings.c src/stoppable_fetch.c APPEND PROPERTY
    INCLUDE_DIRECTORIES ${spisor_library_SOURCE_DIR}/runtime/src)
set_property(SOURCE src/hook.c APPEND PROPERTY INCLUDE_DIRECTORIES ${spisor_library_SOURCE_DIR}/src)

# What starts Claude Code, apart from the two files a test puts a stand-in for: what forms the layers, and where an
# organization keeps its settings.
add_library(claude_start_objects OBJECT
    src/current_folder.c
    src/launch.c
    src/launch_providers.c
    src/launch_settings.c
    src/open.c
    src/open_pages.c
    src/settings_sources.c
    src/users_environment.c)
target_link_libraries(claude_start_objects PUBLIC claude_objects)
spisor_strict_warnings(claude_start_objects)

add_executable(claude-code-loader src/main.c src/layers.c src/managed_here.c)
target_link_libraries(claude-code-loader PRIVATE claude_start_objects claude_objects spisor_allocator)
spisor_strict_warnings(claude-code-loader)

if(CLAUDE_CODE_LOADER_TESTS)
    enable_testing()
    include(${spisor_library_SOURCE_DIR}/cmake/test_timeouts.cmake)
    spisor_refuse_unbounded_tests("${CMAKE_CURRENT_SOURCE_DIR}")
    add_subdirectory(test)
endif()

spisor_refuse_test_only_links("${CMAKE_CURRENT_SOURCE_DIR}")
