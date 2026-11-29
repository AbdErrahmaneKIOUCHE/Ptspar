# Checks that two edge lists contain the same lines, in any order.
# Variables: A, B.
file(STRINGS "${A}" lines_a)
file(STRINGS "${B}" lines_b)
list(SORT lines_a)
list(SORT lines_b)
if(NOT lines_a STREQUAL lines_b)
  message(FATAL_ERROR "${A} and ${B} differ")
endif()
