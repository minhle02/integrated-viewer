# Writes a script that carries a WebAssembly module inside it: TEMPLATE, with
# @IV_WASM_BASE64@ replaced by WASM in base64. So a page loads one file.
#
#   cmake -DWASM=<module.wasm> -DTEMPLATE=<script.js.in> -DOUTPUT=<script.js>
#         -P EmbedWasm.cmake
file(READ "${WASM}" hex HEX)
set(alphabet "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/")

# Each 3 bytes, 6 hex digits, make 4 characters of 6 bits each. The last group
# may be 1 or 2 bytes: it is padded with zero bits, and with '=' for each byte
# it lacks.
string(LENGTH "${hex}" hex_length)
math(EXPR whole "${hex_length} / 6 * 6")
string(SUBSTRING "${hex}" ${whole} -1 rest)
string(SUBSTRING "${hex}" 0 ${whole} hex)
string(LENGTH "${rest}" rest_length)
set(padding "")
if(rest_length EQUAL 2)
  string(APPEND rest "0000")
  set(padding "==")
elseif(rest_length EQUAL 4)
  string(APPEND rest "00")
  set(padding "=")
endif()
string(REGEX MATCHALL "......" groups "${hex}${rest}")

set(IV_WASM_BASE64 "")
foreach(group IN LISTS groups)
  math(EXPR bits "0x${group}")
  foreach(shift 18 12 6 0)
    math(EXPR index "(${bits} >> ${shift}) & 63")
    string(SUBSTRING "${alphabet}" ${index} 1 character)
    string(APPEND IV_WASM_BASE64 "${character}")
  endforeach()
endforeach()
if(padding)
  string(LENGTH "${IV_WASM_BASE64}" length)
  string(LENGTH "${padding}" padding_length)
  math(EXPR length "${length} - ${padding_length}")
  string(SUBSTRING "${IV_WASM_BASE64}" 0 ${length} IV_WASM_BASE64)
  string(APPEND IV_WASM_BASE64 "${padding}")
endif()

configure_file("${TEMPLATE}" "${OUTPUT}" @ONLY)
