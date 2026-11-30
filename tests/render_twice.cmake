# Step 5: rendering one input recording twice gives the same pixels, frame by frame.
# cmake -DFARM2=<farm2> -DINPUT=<input.json> -DWORK=<dir> -P render_twice.cmake
foreach(run 1 2)
  execute_process(COMMAND ${FARM2} --render ${INPUT} - --frame-hashes ${WORK}/render_hashes_${run}.txt
                  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc EQUAL 0)
    message(FATAL_ERROR "render ${run} failed (${rc}): ${out}${err}")
  endif()
  string(REGEX MATCH "rendered [0-9]+ frames[^\n]*" line "${out}")
  message(STATUS "run ${run}: ${line}")
endforeach()
file(READ ${WORK}/render_hashes_1.txt a)
file(READ ${WORK}/render_hashes_2.txt b)
if(NOT a STREQUAL b)
  message(FATAL_ERROR "the two renders differ")
endif()
string(REGEX MATCHALL "\n" lines "${a}")
list(LENGTH lines n)
message(STATUS "render twice: ${n} frames, every frame hash identical")
