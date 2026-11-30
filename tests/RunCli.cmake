# Runs the command-line tool and checks its exit code, output and error output.
# A test property cannot check the exit code and the text at once.
#
# -DTOOL=<path> -DARGS=<a|b> -DCODE=<n> -DOUTPUT=<regex> -DERROR=<regex>
string(REPLACE "|" ";" arguments "${ARGS}")
execute_process(COMMAND "${TOOL}" ${arguments}
  RESULT_VARIABLE code OUTPUT_VARIABLE output ERROR_VARIABLE error)

set(report "exit code: ${code}\noutput:\n${output}\nerror output:\n${error}")
if(NOT code STREQUAL CODE)
  message(FATAL_ERROR "expected exit code ${CODE}\n${report}")
endif()
if(NOT output MATCHES "${OUTPUT}")
  message(FATAL_ERROR "output does not match '${OUTPUT}'\n${report}")
endif()
if(NOT error MATCHES "${ERROR}")
  message(FATAL_ERROR "error output does not match '${ERROR}'\n${report}")
endif()
