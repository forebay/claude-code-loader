spisor_bound_tests()

function(claude_test name)
    add_executable(${name} ${name}.c)
    target_link_libraries(${name} PRIVATE claude_objects spisor_allocator)
    target_include_directories(${name} PRIVATE ${spisor_library_SOURCE_DIR}/test)
    target_compile_definitions(${name} PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}")
    set_target_properties(${name} PROPERTIES SPISOR_TEST_ONLY TRUE)
    spisor_strict_warnings(${name})
    add_test(NAME ${name} COMMAND ${name})
endfunction()

claude_test(find_claude_test)
claude_test(claude_options_test)
target_compile_definitions(claude_options_test PRIVATE
    RECORDED_WORDS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/recorded/claude-2.1.358/words.txt"
    RECORDED_DOCUMENTED_WORDS_PATH="${CMAKE_CURRENT_SOURCE_DIR}/recorded/claude-2.1.358/documented-words.txt"
    RECORDED_VARIABLES_PATH="${CMAKE_CURRENT_SOURCE_DIR}/recorded/claude-2.1.358/variables.txt"
    RECORDED_PATH="${CMAKE_CURRENT_SOURCE_DIR}/recorded/claude-2.1.358/options.txt")
claude_test(entry_test)
claude_test(hook_input_test)
claude_test(hook_limit_test)
target_compile_definitions(hook_limit_test PRIVATE SELF_PATH="$<TARGET_FILE:hook_limit_test>" FAKE_CLAUDE_PATH=""
    RECORDED_FOLDER="")
target_compile_definitions(entry_test PRIVATE
    WRITTEN_ENTRY_PATH="${PROJECT_SOURCE_DIR}/src/__snapshots__/entry.written.json")
claude_test(fitting_lines_test)
claude_test(session_file_test)
target_include_directories(session_file_test PRIVATE ${spisor_library_SOURCE_DIR}/runtime/src)

foreach(environment_part address awaited models other_ways own_header session_settings settings_layers uncounted_settings unheld_start users_address
    variables warnings window)
    claude_test(${environment_part}_test)
endforeach()

claude_test(model_choices_test)
target_link_libraries(model_choices_test PRIVATE forebay_objects runtime_objects runtime_secret_store
    runtime_path_entry)

# The services of the runtime by their ids (runtime_service.h), and a Claude Code that answers what a test wrote.
function(claude_draws_with_runtime name)
    target_compile_definitions(${name} PRIVATE RUNTIME_PATH="$<TARGET_FILE:runtime>"
        RUNTIME_DECLARATION_PATH="${spisor_library_SOURCE_DIR}/runtime/library.json"
        WEIVEL_CORE_PATH="$<TARGET_FILE:weivel_core_shared>" FAKE_CLAUDE_PATH="$<TARGET_FILE:fake_claude>")
    target_link_libraries(${name} PRIVATE weivel_c_standard ${CMAKE_DL_LIBS})
    add_dependencies(${name} runtime weivel_core_shared fake_claude)
endfunction()

function(claude_pages_test name)
    claude_test(${name})
    target_link_libraries(${name} PRIVATE forebay_objects runtime_objects runtime_secret_store runtime_path_entry)
    target_include_directories(${name} PRIVATE ${spisor_library_SOURCE_DIR}/runtime/test ${spisor_library_SOURCE_DIR}/runtime/src)
    claude_draws_with_runtime(${name})
endfunction()

claude_pages_test(pages_test)

# The library that draws is no part of this build, so only a build told where it stands sees the pages in a terminal.
set(SPISOR_TERMINAL_LIBRARY "" CACHE FILEPATH "The library answering terminal.pages.0, for pages_terminal_test")
if(SPISOR_TERMINAL_LIBRARY)
    claude_pages_test(pages_terminal_test)
    target_compile_definitions(pages_terminal_test PRIVATE TERMINAL_LIBRARY_PATH="${SPISOR_TERMINAL_LIBRARY}")
endif()

add_executable(launch_out_of_memory_test launch_out_of_memory_test.c ${PROJECT_SOURCE_DIR}/src/current_folder.c
    ${PROJECT_SOURCE_DIR}/src/launch_providers.c ${PROJECT_SOURCE_DIR}/src/launch_settings.c
    ${PROJECT_SOURCE_DIR}/src/users_environment.c)
target_link_libraries(launch_out_of_memory_test PRIVATE claude_objects forebay_objects runtime_objects runtime_secret_store
    runtime_path_entry spisor_allocator_counting)
target_include_directories(launch_out_of_memory_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/src)
target_compile_definitions(launch_out_of_memory_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}")
set_target_properties(launch_out_of_memory_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(launch_out_of_memory_test)
add_test(NAME launch_out_of_memory_test COMMAND launch_out_of_memory_test)

add_executable(pages_out_of_memory_test pages_out_of_memory_test.c)
target_link_libraries(pages_out_of_memory_test PRIVATE claude_objects forebay_objects runtime_objects runtime_secret_store
    runtime_path_entry spisor_allocator_counting)
target_include_directories(pages_out_of_memory_test PRIVATE ${spisor_library_SOURCE_DIR}/test
    ${spisor_library_SOURCE_DIR}/src ${spisor_library_SOURCE_DIR}/runtime/test ${spisor_library_SOURCE_DIR}/runtime/src)
target_compile_definitions(pages_out_of_memory_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}")
claude_draws_with_runtime(pages_out_of_memory_test)
set_target_properties(pages_out_of_memory_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(pages_out_of_memory_test)
add_test(NAME pages_out_of_memory_test COMMAND pages_out_of_memory_test)

function(claude_front_door_test name)
    claude_test(${name})
    target_sources(${name} PRIVATE ${spisor_library_SOURCE_DIR}/runtime/test/http_fixture.c)
    target_include_directories(${name} PRIVATE ${spisor_library_SOURCE_DIR}/runtime/test
        ${spisor_library_SOURCE_DIR}/runtime/src)
endfunction()

claude_front_door_test(tiers_test)
claude_front_door_test(environment_test)
target_compile_definitions(environment_test PRIVATE
    RECORDED_PATH="${CMAKE_CURRENT_SOURCE_DIR}/recorded/environments.json")

add_executable(claude-code-loader-stopped ${PROJECT_SOURCE_DIR}/src/main.c ${PROJECT_SOURCE_DIR}/src/managed_here.c)
target_link_libraries(claude-code-loader-stopped PRIVATE spisor_program_test_hooks claude_start_objects claude_objects spisor_allocator)
set_target_properties(claude-code-loader-stopped PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(claude-code-loader-stopped)

add_executable(claude-code-loader-launching ${PROJECT_SOURCE_DIR}/src/main.c stand_in_layers.c $<TARGET_OBJECTS:cli_terminal_attached_test_hook>)
target_link_libraries(claude-code-loader-launching PRIVATE claude_start_objects claude_objects spisor_allocator)
target_include_directories(claude-code-loader-launching PRIVATE ${spisor_library_SOURCE_DIR}/src ${spisor_library_SOURCE_DIR}/runtime/src)
set_target_properties(claude-code-loader-launching PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(claude-code-loader-launching)

add_executable(stand-in-claude stand_in_claude.c)
target_link_libraries(stand-in-claude PRIVATE spisor_program spisor_allocator)
target_include_directories(stand-in-claude PRIVATE ${spisor_library_SOURCE_DIR}/src ${spisor_library_SOURCE_DIR}/runtime/src)
target_compile_definitions(stand-in-claude PRIVATE STAND_IN_CLAUDE_PATH="$<TARGET_FILE:stand-in-claude>")
set_target_properties(stand-in-claude PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(stand-in-claude)

# What the test with the real plugins installs and starts: the loader as a catalog lists it, the terminal library it
# names, and the stand-in under the name of Claude Code.
set(LOADER_BUNDLES ${CMAKE_CURRENT_BINARY_DIR}/bundles)
add_custom_target(loader_bundles
    COMMAND stage_bundle native-host ${LOADER_BUNDLES}/claude-code-loader ${PROJECT_SOURCE_DIR}/host.json
        $<TARGET_FILE:claude-code-loader> $<TARGET_FILE:weivel_core_shared> $<TARGET_FILE:weivel_standard_shared>
    COMMAND stage_bundle library ${LOADER_BUNDLES}/terminal-pages
        ${spisor_library_SOURCE_DIR}/host/test/stand_in_terminal.json $<TARGET_FILE:stand_in_terminal>
    COMMAND ${CMAKE_COMMAND} -E make_directory ${LOADER_BUNDLES}/application
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:stand-in-claude>
        ${LOADER_BUNDLES}/application/claude${CMAKE_EXECUTABLE_SUFFIX}
    VERBATIM)
add_dependencies(loader_bundles stage_bundle claude-code-loader stand-in-claude stand_in_terminal weivel_core_shared
    weivel_standard_shared)

# The stand-in for Claude Code: the application of the library that answers what a test wrote down, under its name.
add_executable(fake_claude ${spisor_library_SOURCE_DIR}/program/test/told_application.c)
set_target_properties(fake_claude PROPERTIES OUTPUT_NAME claude RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/fake
    SPISOR_TEST_ONLY TRUE)
target_compile_definitions(fake_claude PRIVATE $<$<C_COMPILER_ID:MSVC>:_CRT_SECURE_NO_WARNINGS>)
spisor_strict_warnings(fake_claude)

function(claude_asking_test name)
    claude_test(${name})
    target_compile_definitions(${name} PRIVATE FAKE_CLAUDE_PATH="$<TARGET_FILE:fake_claude>"
        RECORDED_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}/recorded/claude-2.1.358")
    add_dependencies(${name} fake_claude)
endfunction()

claude_asking_test(ask_test)
claude_asking_test(login_test)
claude_asking_test(sessions_test)
claude_asking_test(plugins_test)
claude_asking_test(sessions_seen_test)
claude_asking_test(sessions_waiting_test)
claude_asking_test(shown_address_test)
claude_asking_test(servers_test)
set_tests_properties(servers_test PROPERTIES SKIP_RETURN_CODE 77)
claude_asking_test(server_sign_in_test)
claude_asking_test(auto_mode_test)
target_link_libraries(auto_mode_test PRIVATE forebay_objects runtime_objects runtime_secret_store runtime_path_entry)
claude_asking_test(start_settings_test)
claude_asking_test(start_overruled_test)
claude_asking_test(application_test)

add_executable(out_of_memory_test out_of_memory_test.c)
target_link_libraries(out_of_memory_test PRIVATE claude_objects spisor_allocator_counting)
target_include_directories(out_of_memory_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/src)
target_compile_definitions(out_of_memory_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}"
    FAKE_CLAUDE_PATH="$<TARGET_FILE:fake_claude>"
    RECORDED_FOLDER="${CMAKE_CURRENT_SOURCE_DIR}/recorded/claude-2.1.358")
set_target_properties(out_of_memory_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(out_of_memory_test)
add_test(NAME out_of_memory_test COMMAND out_of_memory_test)

target_include_directories(sessions_seen_test PRIVATE ${spisor_library_SOURCE_DIR}/runtime/src)
target_include_directories(sessions_waiting_test PRIVATE ${spisor_library_SOURCE_DIR}/runtime/src)

function(claude_installed_test name)
    spisor_add_host_proof(NAME ${name} SOURCES ${name}.c)
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src)
    target_compile_definitions(${name} PRIVATE LOADER_PATH="$<TARGET_FILE:claude-code-loader>"
        LOADER_STOPPED_PATH="$<TARGET_FILE:claude-code-loader-stopped>"
        LAUNCHING_LOADER_PATH="$<TARGET_FILE:claude-code-loader-launching>"
        STAND_IN_CLAUDE_PATH="$<TARGET_FILE:stand-in-claude>"
        LOADER_MANIFEST_PATH="${PROJECT_SOURCE_DIR}/host.json" LOADER_STANDARD_PATH="${PROJECT_SOURCE_DIR}/standard.json"
        WEIVEL_CORE_PATH="$<TARGET_FILE:weivel_core_shared>" WEIVEL_CORE_NAME="$<TARGET_FILE_NAME:weivel_core_shared>"
        RUNTIME_PATH="$<TARGET_FILE:runtime>"
        RUNTIME_DECLARATION_PATH="${spisor_library_SOURCE_DIR}/runtime/library.json"
        FOREBAY_LIBRARY_PATH="$<TARGET_FILE:forebay_library>"
        FOREBAY_LIBRARY_NAME="$<TARGET_FILE_NAME:forebay_library>"
        FOREBAY_LIBRARY_DECLARATION_PATH="${forebay_library_SOURCE_DIR}/library.json")
    add_dependencies(${name} claude-code-loader claude-code-loader-stopped claude-code-loader-launching
        stand-in-claude weivel_core_shared runtime forebay_library)
endfunction()

claude_installed_test(register_test)
set_tests_properties(register_test PROPERTIES TIMEOUT 1200)
claude_installed_test(hook_test)
claude_installed_test(launch_test)

add_library(loader_main OBJECT ${PROJECT_SOURCE_DIR}/src/main.c)
target_link_libraries(loader_main PRIVATE claude_objects)
target_compile_definitions(loader_main PRIVATE main=loader_main wmain=loader_main)
set_target_properties(loader_main PROPERTIES SPISOR_TEST_ONLY TRUE)

add_executable(main_test main_test.c ${PROJECT_SOURCE_DIR}/src/managed_here.c
    $<TARGET_OBJECTS:loader_main>)
target_link_libraries(main_test PRIVATE claude_start_objects claude_objects spisor_allocator_counting)
target_include_directories(main_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/src)
set_target_properties(main_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(main_test)
add_test(NAME main_test COMMAND main_test)
