# libFuzzer harnesses (built only when -DBUILD_FUZZERS=ON with Clang).
set(FUZZ_TARGETS
    fuzz_csv
    fuzz_strings
    fuzz_containers
    fuzz_filepath
)

foreach(target IN LISTS FUZZ_TARGETS)
    add_executable(${target} ${target}.c)
    target_link_libraries(${target} PRIVATE solidc)
    target_compile_options(${target} PRIVATE
        -fsanitize=fuzzer,address,undefined
        -fno-omit-frame-pointer
        -g
        -O1
    )
    target_link_options(${target} PRIVATE
        -fsanitize=fuzzer,address,undefined
    )
endforeach()
