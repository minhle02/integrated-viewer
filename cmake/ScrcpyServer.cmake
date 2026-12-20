# The scrcpy server, a Java program that runs on the device: the file of the
# release that the app is made for. It is not in the repository. The build
# downloads it, checks its hash, and puts a copy beside each program that copies
# it to a device.
#
#   IV_SCRCPY_SERVER_FILE   the file
#   IV_SCRCPY_SERVER_NAME   its name, as the program looks for it
#   iv_copy_scrcpy_server(target)
#
# The web viewer preloads the file into its page: it does not copy it.
#
# scrcpy is Apache-2.0: assets/licenses/Scrcpy-Apache-2.0.txt.

set(IV_SCRCPY_SERVER_NAME scrcpy-server-v4.1)
set(IV_SCRCPY_SERVER_FILE
  ${CMAKE_BINARY_DIR}/_scrcpy-server-4.1/${IV_SCRCPY_SERVER_NAME})
file(DOWNLOAD
  https://github.com/Genymobile/scrcpy/releases/download/v4.1/scrcpy-server-v4.1
  ${IV_SCRCPY_SERVER_FILE}
  EXPECTED_HASH SHA256=deacb991ed2509715160ffdc7907e47b4160eb30d1566217e9047fd5b8850cae
  TLS_VERIFY ON)

function(iv_copy_scrcpy_server target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      ${IV_SCRCPY_SERVER_FILE}
      $<TARGET_FILE_DIR:${target}>/${IV_SCRCPY_SERVER_NAME}
    VERBATIM)
endfunction()
