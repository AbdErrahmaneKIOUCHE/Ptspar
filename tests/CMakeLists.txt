set(KARATE "${PROJECT_SOURCE_DIR}/examples/karate.txt")
set(DATA "${CMAKE_CURRENT_SOURCE_DIR}/data")
set(WORK "${CMAKE_CURRENT_BINARY_DIR}")

add_test(NAME help COMMAND ptspar --help)
add_test(NAME version COMMAND ptspar --version)

# Every ordering must produce a valid (p, t)-sparsification (--verify exits
# with code 3 otherwise).
foreach(algorithm random centrality annealing)
  add_test(NAME verify_${algorithm}_t2
           COMMAND ptspar -i ${KARATE} -o ${WORK}/${algorithm}_t2.txt -t 2 -p 0.5 1.0
                   -a ${algorithm} --trials 3 --sa-iterations 100 --verify -q)
  add_test(NAME verify_${algorithm}_t3
           COMMAND ptspar -i ${KARATE} -o ${WORK}/${algorithm}_t3.txt -t 3 -p 0.0 0.5 1.0
                   -a ${algorithm} --trials 3 --sa-iterations 100 --verify -q)
  add_test(NAME verify_${algorithm}_directed
           COMMAND ptspar -i ${DATA}/directed_small.txt -o ${WORK}/${algorithm}_directed.txt --directed
                   -t 2 -p 0.5 1.0 -a ${algorithm} --trials 3 --sa-iterations 100 --verify -q)
  add_test(NAME determinism_${algorithm}
           COMMAND ${CMAKE_COMMAND} -DPTSPAR=$<TARGET_FILE:ptspar> -DINPUT=${KARATE} -DWORKDIR=${WORK}
                   -DALGORITHM=${algorithm} -P ${CMAKE_CURRENT_SOURCE_DIR}/determinism.cmake)
endforeach()

# Replaying a saved order with --algorithm score gives the same result.
add_test(NAME save_order
         COMMAND ptspar -i ${KARATE} -o ${WORK}/saved.txt -t 2 -p 0.5 1.0 --seed 7
                 --save-order ${WORK}/saved_order.txt -q)
add_test(NAME replay_order
         COMMAND ptspar -i ${WORK}/saved_order.txt -o ${WORK}/replayed.txt -t 2 -p 0.5 1.0 -a score -q)
add_test(NAME replay_identical
         COMMAND ${CMAKE_COMMAND} -DA=${WORK}/saved.txt -DB=${WORK}/replayed.txt
                 -P ${CMAKE_CURRENT_SOURCE_DIR}/compare_sorted.cmake)
set_tests_properties(replay_order PROPERTIES DEPENDS save_order)
set_tests_properties(replay_identical PROPERTIES DEPENDS replay_order)

# Input cleaning (comments, commas, self-loops, duplicates, extra columns)
# and the legacy proportion format of the first version (p(0) p(1) ... p(t)).
add_test(NAME messy_input_legacy_proportions
         COMMAND ptspar -i ${DATA}/messy.txt -o ${WORK}/messy_out.txt --depth 2 --proportions 0 0.5 1.0 --verify -q)

# Errors.
add_test(NAME error_missing_input COMMAND ptspar -o ${WORK}/x.txt -t 2 -p 0.5 1.0)
add_test(NAME error_bad_proportions COMMAND ptspar -i ${KARATE} -o ${WORK}/x.txt -t 2 -p 0.5 1.0 1.0 1.0)
add_test(NAME error_score_column_missing COMMAND ptspar -i ${KARATE} -o ${WORK}/x.txt -t 2 -p 0.5 1.0 -a score -q)
add_test(NAME error_unknown_algorithm COMMAND ptspar -i ${KARATE} -o ${WORK}/x.txt -t 2 -p 0.5 1.0 -a foo)
set_tests_properties(error_missing_input error_bad_proportions error_score_column_missing error_unknown_algorithm
                     PROPERTIES WILL_FAIL TRUE)

# Python tools (exact ILP, evaluation), if NumPy and SciPy are available.
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  execute_process(COMMAND ${Python3_EXECUTABLE} -c "import numpy, scipy.optimize; scipy.optimize.milp"
                  RESULT_VARIABLE python_deps OUTPUT_QUIET ERROR_QUIET)
  if(python_deps EQUAL 0)
    add_test(NAME python_tools
             COMMAND ${Python3_EXECUTABLE} -m unittest -v test_python_tools
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(python_tools PROPERTIES ENVIRONMENT "PTSPAR=$<TARGET_FILE:ptspar>")
  else()
    message(STATUS "NumPy/SciPy (>= 1.9) not found: Python tests disabled")
  endif()
endif()
