set(examples
        mapped
        multiset
        simple
        updates
        buffered
        compare_buffered
        buffer_size
        test111)

foreach (example ${examples})
    add_executable(example_${example} ${example}.cpp)
    target_link_libraries(example_${example} pgmindexlib)
endforeach (example)


# µ¥¶ÀµÄ hello target
add_executable(example_hello hello.cpp)
target_link_libraries(example_hello pgmindexlib)



set(_code "#include <immintrin.h>
           unsigned long long a;
           int main() { auto b = _pext_u64(a, a); return 0; }")
check_cxx_source_compiles("${_code}" HAS_BMI2)

if (${HAS_BMI2})
    add_executable(example_multidimensional multidimensional.cpp)
    target_link_libraries(example_multidimensional pgmindexlib)
endif ()