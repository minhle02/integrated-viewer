# The Python code of the tunnel schema beside the example helper is what flatc
# makes of the schema now. Run with -D FLATC, SCHEMA, KEPT and WORK.
file(REMOVE_RECURSE ${WORK})
execute_process(
  COMMAND ${FLATC} --python --gen-onefile -o ${WORK} ${SCHEMA}
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(
  COMMAND ${CMAKE_COMMAND} -E compare_files --ignore-eol
    ${WORK}/tunnel_generated.py ${KEPT}
  RESULT_VARIABLE differ)
if(differ)
  message(FATAL_ERROR
    "${KEPT} is not what flatc makes of ${SCHEMA}. Copy "
    "${WORK}/tunnel_generated.py over it.")
endif()
