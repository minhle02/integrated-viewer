# The Python code of a schema beside the example helper is what flatc
# makes of the schema now. Run with -D FLATC, SCHEMA, KEPT and WORK.
get_filename_component(name ${KEPT} NAME)
file(REMOVE_RECURSE ${WORK})
execute_process(
  COMMAND ${FLATC} --python --gen-onefile -o ${WORK} ${SCHEMA}
  COMMAND_ERROR_IS_FATAL ANY)
execute_process(
  COMMAND ${CMAKE_COMMAND} -E compare_files --ignore-eol
    ${WORK}/${name} ${KEPT}
  RESULT_VARIABLE differ)
if(differ)
  message(FATAL_ERROR
    "${KEPT} is not what flatc makes of ${SCHEMA}. Copy "
    "${WORK}/${name} over it.")
endif()
