# Runs ptspar twice with a different number of threads and checks that the
# outputs are byte-identical. Variables: PTSPAR, INPUT, WORKDIR, ALGORITHM.
foreach(threads 1 4)
  execute_process(
    COMMAND "${PTSPAR}" -i "${INPUT}" -o "${WORKDIR}/det_${ALGORITHM}_${threads}.txt"
            -t 3 -p 0.2 0.5 1.0 -a "${ALGORITHM}" --trials 3 --threads ${threads}
            --seed 2024 --sa-iterations 50 -q
    RESULT_VARIABLE rc)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "ptspar failed (${rc}) with ${threads} threads")
  endif()
endforeach()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files
                "${WORKDIR}/det_${ALGORITHM}_1.txt" "${WORKDIR}/det_${ALGORITHM}_4.txt"
                RESULT_VARIABLE same)
if(NOT same EQUAL 0)
  message(FATAL_ERROR "different outputs with 1 and 4 threads for ${ALGORITHM}")
endif()
