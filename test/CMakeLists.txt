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
target_compile_definitions(entry_test PRIVATE
    WRITTEN_ENTRY_PATH="${PROJECT_SOURCE_DIR}/src/__snapshots__/entry.written.json")
claude_test(fitting_lines_test)
claude_test(session_file_test)

foreach(environment_part address awaited models other_ways own_header session_settings settings_layers uncounted_settings unheld_start users_address variables warnings window)
    claude_test(${environment_part}_test)
endforeach()

claude_test(model_choices_test)
target_link_libraries(model_choices_test PRIVATE forebay_objects runtime_objects runtime_secret_store
    runtime_path_entry)

add_executable(launch_out_of_memory_test launch_out_of_memory_test.c ${PROJECT_SOURCE_DIR}/src/current_folder.c
    ${PROJECT_SOURCE_DIR}/src/launch_providers.c ${PROJECT_SOURCE_DIR}/src/launch_settings.c)
target_link_libraries(launch_out_of_memory_test PRIVATE claude_objects forebay_objects runtime_objects runtime_secret_store
    runtime_path_entry spisor_allocator_counting)
target_include_directories(launch_out_of_memory_test PRIVATE ${spisor_library_SOURCE_DIR}/test ${spisor_library_SOURCE_DIR}/src)
target_compile_definitions(launch_out_of_memory_test PRIVATE SCRATCH_PATH="${CMAKE_CURRENT_BINARY_DIR}")
set_target_properties(launch_out_of_memory_test PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(launch_out_of_memory_test)
add_test(NAME launch_out_of_memory_test COMMAND launch_out_of_memory_test)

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

add_executable(claude-code-loader-stopped ${PROJECT_SOURCE_DIR}/src/layers.c
    ${PROJECT_SOURCE_DIR}/src/managed_here.c)
target_link_libraries(claude-code-loader-stopped PRIVATE spisor_program_test_hooks claude_start_objects claude_objects spisor_allocator)
set_target_properties(claude-code-loader-stopped PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(claude-code-loader-stopped)

add_executable(claude-code-loader-launching stand_in_layers.c $<TARGET_OBJECTS:cli_terminal_attached_test_hook>)
target_link_libraries(claude-code-loader-launching PRIVATE claude_start_objects claude_objects spisor_allocator)
target_include_directories(claude-code-loader-launching PRIVATE ${spisor_library_SOURCE_DIR}/src ${spisor_library_SOURCE_DIR}/runtime/src)
set_target_properties(claude-code-loader-launching PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(claude-code-loader-launching)

add_executable(stand-in-claude stand_in_claude.c)
target_link_libraries(stand-in-claude PRIVATE spisor_program spisor_allocator)
target_include_directories(stand-in-claude PRIVATE ${spisor_library_SOURCE_DIR}/src ${spisor_library_SOURCE_DIR}/runtime/src)
set_target_properties(stand-in-claude PROPERTIES SPISOR_TEST_ONLY TRUE)
spisor_strict_warnings(stand-in-claude)

function(claude_install_proof name)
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
        FOREBAY_LIBRARY_PATH="$<TARGET_FILE:forebay_library>" FOREBAY_LIBRARY_NAME="$<TARGET_FILE_NAME:forebay_library>"
        FOREBAY_LIBRARY_DECLARATION_PATH="${forebay_library_SOURCE_DIR}/library.json")
    add_dependencies(${name} claude-code-loader claude-code-loader-stopped claude-code-loader-launching stand-in-claude
        weivel_core_shared runtime forebay_library)
endfunction()

claude_install_proof(register_test)
claude_install_proof(launch_test)
set_tests_properties(register_test PROPERTIES TIMEOUT 1200)
