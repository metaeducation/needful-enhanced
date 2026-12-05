# CMakeLists.txt for needful-enhanced tests
#
# Covers both positive tests (compile + run, must exit 0) and negative tests
# (must FAIL to compile -- enforced via CTest's WILL_FAIL property).
#
# By convention, needful.h lives one directory above needful-enhanced/.
# From tests/, that means ../.. (tests/ -> needful-enhanced/ -> parent).
#
# Usage:
#   cd needful-enhanced/tests
#   cmake -B build && cmake --build build && ctest --test-dir build -V
#
# To point at a needful.h that is not in the default location:
#   cmake -B build -DNEEDFUL_H_DIR=/path/to/dir/containing/needful.h
#

cmake_minimum_required(VERSION 3.14)
if(POLICY CMP0092)
    # Let the strict-warning targets select /W4 without CMake adding /W3.
    cmake_policy(SET CMP0092 NEW)
endif()
project(needful_tests C CXX)  # C too: needful.h must build as plain C

# CI builds the suite once per standard (see ci.yml).  11 is the floor.
#
set(NEEDFUL_TEST_CXX_STANDARD 11
    CACHE STRING "C++ standard for the compiled tests (11, 17, 20...)")
set(CMAKE_CXX_STANDARD ${NEEDFUL_TEST_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

set(NEEDFUL_H_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.."
    CACHE PATH "Path to directory containing needful.h")

if(NOT EXISTS "${NEEDFUL_H_DIR}/needful.h")
    message(FATAL_ERROR
        "needful.h not found at '${NEEDFUL_H_DIR}/needful.h'.\n"
        "Set -DNEEDFUL_H_DIR=<path> to the directory containing needful.h."
    )
endif()

message(STATUS "Using needful.h from: ${NEEDFUL_H_DIR}")


#=[ DOCTEST EXTRACTION ]=======================================================
#
# Extract positive and negative tests embedded in docs/*.md into
# <build-dir>/doctest-extracted/{positive,negative}/.  The extractor runs at
# CMake configure time so the generated files are present before compilation.
# They go in the build directory, not the source tree, so a build directory
# placed elsewhere (e.g. a temp dir) leaves the checkout untouched.
#
# To skip extraction (e.g. when iterating on test code only), pass:
#   cmake -B build -DNEEDFUL_EXTRACT_DOCTESTS=OFF

option(NEEDFUL_EXTRACT_DOCTESTS "Extract tests embedded in docs/*.md" ON)

set(DOCTEST_OUT "${CMAKE_CURRENT_BINARY_DIR}/doctest-extracted")

if(NEEDFUL_EXTRACT_DOCTESTS)
    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_FOUND)
        set(EXTRACTOR "${CMAKE_CURRENT_SOURCE_DIR}/../tools/extract-doctests.py")
        set(DOCS_DIR  "${CMAKE_CURRENT_SOURCE_DIR}/../docs")
        execute_process(
            COMMAND "${Python3_EXECUTABLE}" "${EXTRACTOR}"
                    --docs-dir "${DOCS_DIR}"
                    --out-dir  "${DOCTEST_OUT}"
            RESULT_VARIABLE _extract_result
            OUTPUT_VARIABLE _extract_output
            ERROR_VARIABLE  _extract_error
        )
        if(NOT _extract_result EQUAL 0)
            message(WARNING
                "extract-doctests.py failed (exit ${_extract_result}):\n"
                "${_extract_error}"
            )
        else()
            message(STATUS "Doctest extraction:\n${_extract_output}")
        endif()
    else()
        message(STATUS "Python3 not found; skipping doctest extraction")
    endif()
endif()

enable_testing()


#=[ READY-MADE Result(T) HOOKS ]==============================================
#
# Result(T) needs four hooks for its failure storage.  The needful repository
# ships two ready-made .h/.c pairs next to needful.h, which the tests use (and
# so also check).  They're compiled as C, which exercises their extern "C"
# linkage when linked into the C++ tests.
#
# Static libraries, so a test that never touches Result(T) pulls in nothing.

add_library(needful-result-hooks-singlethreaded STATIC
    "${NEEDFUL_H_DIR}/needful-result-hooks-singlethreaded.c"
)
target_include_directories(needful-result-hooks-singlethreaded
    PUBLIC "${NEEDFUL_H_DIR}"
)

add_library(needful-result-hooks-threadlocal STATIC
    "${NEEDFUL_H_DIR}/needful-result-hooks-threadlocal.c"
)
target_include_directories(needful-result-hooks-threadlocal
    PUBLIC "${NEEDFUL_H_DIR}"
)

find_package(Threads REQUIRED)


#=[ STRICT WARNINGS FOR POSITIVE TESTS ]======================================
#
# Positive tests build with warnings as errors, so that anything a strict
# client (like Revolt, at MSVC /Wall /WX) would reject fails here first.
#
# /W4 rather than /Wall, since Microsoft's own headers aren't /Wall-clean.
# The /Wall-only warnings worth having are opted into individually:
#
#   C4623 "default constructor was implicitly defined as deleted": the
#         downcast and nocast holders must stay aggregates (C++20), so a held
#         type with no default constructor trips this.  Needful silences it
#         with a pragma, and this checks that the pragma keeps working.
#         (See /setup#c4623)
#
# Applied to C++ sources only: C builds have their own sweep in CI.

add_library(needful-strict-warnings INTERFACE)
if(MSVC)
    target_compile_options(needful-strict-warnings INTERFACE
        "$<$<COMPILE_LANGUAGE:CXX>:/W4>"
        "$<$<COMPILE_LANGUAGE:CXX>:/WX>"
        "$<$<COMPILE_LANGUAGE:CXX>:/w44623>"
    )
else()
    target_compile_options(needful-strict-warnings INTERFACE
        "$<$<COMPILE_LANGUAGE:CXX>:-Wall>"
        "$<$<COMPILE_LANGUAGE:CXX>:-Wextra>"
        "$<$<COMPILE_LANGUAGE:CXX>:-Werror>"
    )
endif()


#=[ INSTALLATION SMOKE TESTS ]===============================================
#
# These verify the intended consumer layout in a temporary directory:
#
# * standalone header-only use without needful-enhanced/
# * matching needful.h + needful-enhanced/
# * checked build requested but companion directory missing
# * checked build with an intentional version mismatch

set(NEEDFUL_SMOKE_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/run-install-smoke.cmake")
set(NEEDFUL_ENHANCED_DIR "${CMAKE_CURRENT_SOURCE_DIR}/..")

function(add_needful_smoke_test test_name smoke_mode)
    add_test(
        NAME "${test_name}"
        COMMAND
            "${CMAKE_COMMAND}"
            -DSMOKE_MODE=${smoke_mode}
            -DNEEDFUL_H_DIR=${NEEDFUL_H_DIR}
            -DNEEDFUL_ENHANCED_DIR=${NEEDFUL_ENHANCED_DIR}
            -DCXX_COMPILER=${CMAKE_CXX_COMPILER}
            -DMSVC_COMPILER=$<BOOL:${MSVC}>
            -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}
            -P "${NEEDFUL_SMOKE_SCRIPT}"
    )
endfunction()

add_needful_smoke_test("smoke-standalone-header-only" "standalone")
add_needful_smoke_test("smoke-enhanced-matching" "matching")
add_needful_smoke_test("smoke-enhanced-missing" "missing")
add_needful_smoke_test("smoke-enhanced-mismatched-version" "mismatched")


#=[ HEADER INTEGRITY ]========================================================
#
# needful.h is hand-copied from where it is authored to the repository that
# publishes it, and a shared-folder copy once produced a file of exactly the
# right length whose tail was NUL padding.  Because the length matched, it was
# committed, served, and only noticed as several hundred lines of compiler
# "null character ignored" warnings.  See run-header-integrity.cmake.
#
# Registered first so a mangled header is reported as one clear line rather
# than as fallout in every other test.

add_test(
    NAME header-integrity
    COMMAND
        "${CMAKE_COMMAND}"
        -DNEEDFUL_H_DIR=${NEEDFUL_H_DIR}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/run-header-integrity.cmake"
)


#=[ SOURCE AND DOCUMENTATION LINTS ]==========================================
#
# Two conventions that no compiler enforces, so nothing would otherwise notice
# them breaking:
#
# * comment-style -- needful.h uses slash-star for its own comments; `//`
#   appears only *inside* block comments.  A stray `// like this` in a macro
#   compiles fine everywhere Needful is built, which is exactly the problem.
#
# * doc-links -- needful.h stays short by pointing at
#   needful.metaeducation.com instead of explaining in place.  That trade only
#   works while the pointers resolve, and a renamed heading breaks them
#   silently.  Checks the header, the .hpp files, and the docs against the
#   permalinks and anchors that docs/*.md actually declares.

add_test(
    NAME comment-style
    COMMAND
        "${CMAKE_COMMAND}"
        -DNEEDFUL_H_DIR=${NEEDFUL_H_DIR}
        -P "${CMAKE_CURRENT_SOURCE_DIR}/run-comment-style.cmake"
)

add_test(
    NAME doc-links
    COMMAND
        "${CMAKE_COMMAND}"
        -DDOCS_DIR=${CMAKE_CURRENT_SOURCE_DIR}/../docs
        "-DSCAN_DIRS=${NEEDFUL_H_DIR};${CMAKE_CURRENT_SOURCE_DIR}/.."
        -P "${CMAKE_CURRENT_SOURCE_DIR}/run-doc-links.cmake"
)

add_test(
    NAME no-tabs
    COMMAND
        "${CMAKE_COMMAND}"
        "-DROOTS=${NEEDFUL_H_DIR}/needful.h;${CMAKE_CURRENT_SOURCE_DIR}/.."
        -P "${CMAKE_CURRENT_SOURCE_DIR}/run-no-tabs.cmake"
)


#=[ C BUILD TESTS ]===========================================================
#
# Every other test here compiles as C++ with NEEDFUL_CPP_ENHANCED=1.  These
# compile needful.h as plain C, with no enhancement layer at all -- which is
# the mode that actually ships, and the half of the promise that was
# previously unverified.
#
# * test-needful-c-sweep names every public macro once and runs the ones with
#   runtime behavior.  Must build and exit 0.
#
# * test-corrupt-assert-fires is a "must abort" test: it asserts that a clean
#   variable is corrupt, which has to fail.  Guards a regression where the
#   assertion could never fire at all.
#
#   Deliberately NOT registered WILL_FAIL.  That property inverts a non-zero
#   exit *code* and does not cover abnormal termination -- a POSIX abort()
#   raises SIGABRT, which CTest reports as "Subprocess aborted" regardless.
#   (A WILL_FAIL version of this passed on Windows and failed on Linux, because
#   _set_abort_behavior() makes Windows abort() return a plain exit code.)
#   The test catches its own SIGABRT and exits 0, so it is an ordinary test.

add_executable(test-needful-c-sweep c/test-needful-c-sweep.c)
target_include_directories(test-needful-c-sweep PRIVATE "${NEEDFUL_H_DIR}")
target_link_libraries(test-needful-c-sweep
    PRIVATE needful-result-hooks-singlethreaded
)
add_test(NAME test-needful-c-sweep COMMAND test-needful-c-sweep)

add_executable(test-corrupt-assert-fires c/test-corrupt-assert-fires.c)
target_include_directories(test-corrupt-assert-fires PRIVATE "${NEEDFUL_H_DIR}")
add_test(NAME test-corrupt-assert-fires COMMAND test-corrupt-assert-fires)
set_tests_properties(test-corrupt-assert-fires PROPERTIES
    TIMEOUT 30  # a must-abort test that hangs means a dialog got through
)

# * static-assert-pre-c11 checks the STATIC_ASSERT shim used where C has no
#   _Static_assert.  The file must compile clean with no case selected, and
#   must FAIL to compile for each numbered case.  Cases 3 to 5 pass a
#   non-constant condition, which an array-typedef shim would wave through
#   as a variable-length array.
#
#   The compiler is invoked directly so the standard is pinned below C11
#   whatever CMAKE_C_STANDARD says.  MSVC's default C mode is the pre-C11 one
#   (it defines no __STDC_VERSION__), so it takes no standard flag.

if(MSVC)
    set(NEEDFUL_PRE_C11_FLAGS /nologo /TC /W4 /WX /Zs)
    set(NEEDFUL_PRE_C11_INCLUDE "/I")
else()
    set(NEEDFUL_PRE_C11_FLAGS
        -std=c99 -Wall -Wextra -Wpedantic -Werror -fsyntax-only)
    set(NEEDFUL_PRE_C11_INCLUDE "-I")
endif()

add_test(
    NAME static-assert-pre-c11
    COMMAND
        "${CMAKE_C_COMPILER}" ${NEEDFUL_PRE_C11_FLAGS}
        "${NEEDFUL_PRE_C11_INCLUDE}${NEEDFUL_H_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/c/test-static-assert-pre-c11.c"
)

foreach(sa_case 1 2 3 4 5)
    add_test(
        NAME "negative-static-assert-pre-c11-${sa_case}"
        COMMAND
            "${CMAKE_C_COMPILER}" ${NEEDFUL_PRE_C11_FLAGS}
            "${NEEDFUL_PRE_C11_INCLUDE}${NEEDFUL_H_DIR}"
            "-DNEEDFUL_SA_CASE=${sa_case}"
            "${CMAKE_CURRENT_SOURCE_DIR}/c/test-static-assert-pre-c11.c"
    )
    set_tests_properties("negative-static-assert-pre-c11-${sa_case}"
        PROPERTIES WILL_FAIL TRUE)
endforeach()


#=[ POSITIVE TESTS ]==========================================================
#
# Compiled as normal targets; the resulting binary is run by CTest and must
# exit 0.

set(POSITIVE_TESTS
    test-needful-casts
    test-needful-const
    test-needful-option
    test-needful-need
    test-needful-result
    test-needful-known
    test-needful-comments
    test-needful-contra
    test-needful-nocast
)

foreach(test_name ${POSITIVE_TESTS})
    add_executable(${test_name} positive/${test_name}.cpp)
    target_compile_definitions(${test_name} PRIVATE NEEDFUL_CPP_ENHANCED=1)
    target_include_directories(${test_name} PRIVATE "${NEEDFUL_H_DIR}")
    target_link_libraries(${test_name}
        PRIVATE needful-result-hooks-singlethreaded needful-strict-warnings
    )
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()

# Linked separately: it needs the thread-local pair (whose symbols clash with
# the single-threaded one) and a threads library.
#
add_executable(test-needful-result-hooks-threadlocal
    positive/test-needful-result-hooks-threadlocal.cpp
)
target_compile_definitions(test-needful-result-hooks-threadlocal
    PRIVATE NEEDFUL_CPP_ENHANCED=1
)
target_link_libraries(test-needful-result-hooks-threadlocal
    PRIVATE needful-result-hooks-threadlocal Threads::Threads
        needful-strict-warnings
)
add_test(NAME test-needful-result-hooks-threadlocal
    COMMAND test-needful-result-hooks-threadlocal
)


#=[ NEGATIVE TESTS ]===========================================================
#
# Each file in negative/ must FAIL to compile.  We invoke the compiler
# directly as a CTest command and mark the test WILL_FAIL so CTest considers
# a non-zero exit (i.e. compile error) a pass.
#
# MSVC uses /Fe: for the output file; everyone else uses -o.  We write the
# (never-reached) output into the binary dir so parallel runs don't collide.

# Negative tests build with warnings-as-errors.  Some of what Needful promises
# to reject is rejected by *warning* rather than by error -- [[nodiscard]] is
# the clear case: discarding a Fallible(T) produces GCC/Clang
# "ignoring return value" or MSVC C4834 "discarding return value", and the
# compiler then exits 0.  Without -Werror those tests can never fail, so they
# can never pass their WILL_FAIL gate, and the guarantee goes unverified.
#
# This is safe for the other negative tests: they already fail with hard
# errors, and MATCH-ERROR-TEXT still confirms each failed for its own reason.
# The headers themselves are warning-clean at /W4 /WX and -Wall -Wextra.
#
# Both branches below must name the SAME language level.  They did not once:
# GCC/Clang were raised to c++17 so that NEEDFUL_NODISCARD would exist, while
# MSVC stayed at c++14, where it expands to nothing.  The negative doctest for
# Fallible(T)'s must-use property therefore compiled cleanly under MSVC and
# failed its WILL_FAIL gate -- a test that could never have passed on that
# compiler.  It went unnoticed only because the MSVC CI row was silently
# running GCC until the build matrix was corrected.
#
# Running these at the c++11 floor instead is not the fix: below c++17 the
# must-use guarantee genuinely does not exist, so the test would be asserting
# something untrue.  Floor coverage comes from run-negative-tests.py, which CI
# runs at both c++11 and c++17 and which honors each test's `REQUIRES-STD`
# marker by skipping rather than failing.  CTest registration does not read
# that marker, which is exactly why the two branches have to agree here.
#
if(MSVC)
    set(NEEDFUL_CPP_STD_FLAG "/std:c++17")  # must match the else() branch
    set(NEEDFUL_INCLUDE_FLAG "/I")
    set(NEEDFUL_WERROR_FLAG  "/WX")
    set(NEEDFUL_DEFINE_FLAG  "/DNEEDFUL_CPP_ENHANCED=1")
    function(needful_output_flag test_name out_var)
        set(${out_var}
            "/Fe:${CMAKE_CURRENT_BINARY_DIR}/neg-${test_name}.exe"
            PARENT_SCOPE)
    endfunction()
else()
    set(NEEDFUL_CPP_STD_FLAG "-std=c++17")  # must match the if(MSVC) branch
    set(NEEDFUL_INCLUDE_FLAG "-I")
    set(NEEDFUL_WERROR_FLAG  "-Werror")
    set(NEEDFUL_DEFINE_FLAG  "-DNEEDFUL_CPP_ENHANCED=1")
    function(needful_output_flag test_name out_var)
        set(${out_var}
            "-o" "${CMAKE_CURRENT_BINARY_DIR}/neg-${test_name}"
            PARENT_SCOPE)
    endfunction()
endif()

set(NEGATIVE_TESTS
    # All negative tests live in docs/*.md as tagged fenced blocks:
    #
    #   <!-- doctest: negative-test -->
    #   ```cpp
    #   ...
    #   ```
    #
    # They are extracted at configure time by extract-doctests.py and
    # registered below via file(GLOB ...).  To add a new negative test,
    # add a tagged block to the appropriate docs page rather than creating
    # a standalone file here.
)

foreach(test_name ${NEGATIVE_TESTS})
    needful_output_flag(${test_name} output_flag)
    add_test(
        NAME "negative-${test_name}"
        COMMAND
            "${CMAKE_CXX_COMPILER}"
            "${NEEDFUL_CPP_STD_FLAG}"
            "${NEEDFUL_WERROR_FLAG}"
            "${NEEDFUL_DEFINE_FLAG}"
            "${NEEDFUL_INCLUDE_FLAG}${NEEDFUL_H_DIR}"
            "${CMAKE_CURRENT_SOURCE_DIR}/negative/${test_name}.cpp"
            ${output_flag}
    )
    set_tests_properties("negative-${test_name}" PROPERTIES WILL_FAIL TRUE)
endforeach()


#=[ DOCTEST-EXTRACTED POSITIVE TESTS ]========================================
#
# Pick up any positive tests extracted from docs/*.md.  The extraction runs
# at configure time above; the glob is evaluated at configure time too, so
# re-run cmake if docs change.

file(GLOB DOCTEST_POSITIVE_SOURCES
    "${DOCTEST_OUT}/positive/*.cpp"
)

foreach(src ${DOCTEST_POSITIVE_SOURCES})
    get_filename_component(test_name "${src}" NAME_WE)
    set(target_name "doctest-pos-${test_name}")
    add_executable(${target_name} "${src}")
    target_compile_definitions(${target_name} PRIVATE NEEDFUL_CPP_ENHANCED=1)
    target_include_directories(${target_name} PRIVATE "${NEEDFUL_H_DIR}")
    target_link_libraries(${target_name}
        PRIVATE needful-result-hooks-singlethreaded needful-strict-warnings
    )
    add_test(NAME "${target_name}" COMMAND ${target_name})
endforeach()


#=[ DOCTEST-EXTRACTED NEGATIVE TESTS ]========================================
#
# Negative doctests must fail to compile.  run-negative-tests.py handles the
# MATCH-ERROR-TEXT checking, so we don't duplicate that here -- but we do
# register WILL_FAIL tests in CTest so basic "did it fail?" is tracked.

file(GLOB DOCTEST_NEGATIVE_SOURCES
    "${DOCTEST_OUT}/negative/*.cpp"
)

foreach(src ${DOCTEST_NEGATIVE_SOURCES})
    get_filename_component(test_name "${src}" NAME_WE)
    needful_output_flag("dt-${test_name}" output_flag)
    add_test(
        NAME "negative-doctest-${test_name}"
        COMMAND
            "${CMAKE_CXX_COMPILER}"
            "${NEEDFUL_CPP_STD_FLAG}"
            "${NEEDFUL_WERROR_FLAG}"
            "${NEEDFUL_DEFINE_FLAG}"
            "${NEEDFUL_INCLUDE_FLAG}${NEEDFUL_H_DIR}"
            "${src}"
            ${output_flag}
    )
    set_tests_properties("negative-doctest-${test_name}" PROPERTIES WILL_FAIL TRUE)
endforeach()
