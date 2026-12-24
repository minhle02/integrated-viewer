# Tests cmake/WebStage.cmake, which gives the files of the web pages names with
# a hash of their content and writes the pages, on small files in FOLDER.
#
#   cmake -DSTAGE=<WebStage.cmake> -DFOLDER=<a folder to work in> -P WebStageTest.cmake
cmake_minimum_required(VERSION 3.28)
file(REMOVE_RECURSE "${FOLDER}")
file(MAKE_DIRECTORY "${FOLDER}/in")
set(stage "${FOLDER}/web")

# Stops the test with `text` unless `condition`, a condition of if(), holds.
function(check condition text)
  cmake_language(EVAL CODE "if(NOT (${condition}))
    message(FATAL_ERROR \"WebStageTest: \${text}\")
  endif()")
endfunction()

# Runs WebStage.cmake. Sets `code` and `out` to its result and its messages.
function(run_stage)
  execute_process(COMMAND "${CMAKE_COMMAND}" ${ARGN} -P "${STAGE}"
    RESULT_VARIABLE result ERROR_VARIABLE errors OUTPUT_QUIET)
  set(code "${result}" PARENT_SCOPE)
  set(out "${errors}" PARENT_SCOPE)
endfunction()

# The name that the design gives a file: the first 6 hex digits of its SHA-256.
function(expected_name path out_var)
  get_filename_component(name "${path}" NAME)
  string(FIND "${name}" "." dot)
  string(SUBSTRING "${name}" 0 ${dot} stem)
  string(SUBSTRING "${name}" ${dot} -1 tail)
  file(SHA256 "${path}" sum)
  string(SUBSTRING "${sum}" 0 6 hash)
  set(${out_var} "${stem}-${hash}${tail}" PARENT_SCOPE)
endfunction()

file(WRITE "${FOLDER}/in/app.js" "console.log('app');\n")
file(WRITE "${FOLDER}/in/app.wasm.xz" "wasm bytes")
file(WRITE "${FOLDER}/in/Shared.js" "globalThis.shared = 1;\n")
file(WRITE "${FOLDER}/page.html.in"
  "<script src=\"@IV_SHARED_JS@\"></script>\n"
  "<script>load({wasm: '@IV_APP_WASM@'}); const t = `\${x}`; add('@IV_APP_JS@');</script>\n")
set(files "APP_JS=${FOLDER}/in/app.js|APP_WASM=${FOLDER}/in/app.wasm.xz")

# The shared names, as apps/web-common writes them.
run_stage("-DFOLDER=${FOLDER}/common" "-DFILES=SHARED_JS=${FOLDER}/in/Shared.js"
  "-DNAMES=${FOLDER}/names.cmake")
check("code EQUAL 0" "the shared stage failed: ${out}")
expected_name("${FOLDER}/in/Shared.js" shared_name)
check("EXISTS \"${FOLDER}/common/${shared_name}\"" "no ${shared_name}")
include("${FOLDER}/names.cmake")
check("IV_SHARED_JS STREQUAL \"${shared_name}\"" "names.cmake gives ${IV_SHARED_JS}")

# A page.
run_stage("-DFOLDER=${stage}" "-DFILES=${files}" "-DCOMMON=${FOLDER}/names.cmake"
  "-DTEMPLATE=${FOLDER}/page.html.in" "-DPAGE=${stage}/page.html")
check("code EQUAL 0" "the page stage failed: ${out}")
expected_name("${FOLDER}/in/app.js" js_name)
expected_name("${FOLDER}/in/app.wasm.xz" wasm_name)
check("js_name MATCHES \"^app-[0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f][0-9a-f]\\\\.js$\""
  "the name ${js_name} is not stem-hash.tail")
check("wasm_name MATCHES \"^app-[0-9a-f]+\\\\.wasm\\\\.xz$\"" "the tail of ${wasm_name}")
file(GLOB staged RELATIVE "${stage}" "${stage}/*")
list(SORT staged)
set(expected ${js_name} ${wasm_name} page.html)
list(SORT expected)
check("staged STREQUAL expected" "the stage holds ${staged}, not ${expected}")
foreach(pair "app.js|${js_name}" "app.wasm.xz|${wasm_name}")
  string(REPLACE "|" ";" pair "${pair}")
  list(GET pair 0 source)
  list(GET pair 1 copy)
  file(SHA256 "${FOLDER}/in/${source}" a)
  file(SHA256 "${stage}/${copy}" b)
  check("a STREQUAL b" "${copy} is not a copy of ${source}")
endforeach()
file(READ "${stage}/page.html" page)
string(CONCAT expected_page
  "<script src=\"${shared_name}\"></script>\n"
  "<script>load({wasm: '${wasm_name}'}); const t = `\${x}`; add('${js_name}');</script>\n")
check("page STREQUAL expected_page" "the page is:\n${page}")

# The same bytes give the same name.
run_stage("-DFOLDER=${stage}" "-DFILES=${files}" "-DCOMMON=${FOLDER}/names.cmake"
  "-DTEMPLATE=${FOLDER}/page.html.in" "-DPAGE=${stage}/page.html")
check("EXISTS \"${stage}/${js_name}\"" "the same bytes gave another name")

# Other bytes give another name, and the stage keeps only the new file.
file(WRITE "${FOLDER}/in/app.js" "console.log('app 2');\n")
run_stage("-DFOLDER=${stage}" "-DFILES=${files}" "-DCOMMON=${FOLDER}/names.cmake"
  "-DTEMPLATE=${FOLDER}/page.html.in" "-DPAGE=${stage}/page.html")
expected_name("${FOLDER}/in/app.js" js_name_2)
check("NOT js_name_2 STREQUAL js_name" "other bytes gave the same name")
check("EXISTS \"${stage}/${js_name_2}\"" "no ${js_name_2}")
check("NOT EXISTS \"${stage}/${js_name}\"" "the stage still holds ${js_name}")

# A placeholder without a value stops the stage, with its name.
file(WRITE "${FOLDER}/bad.html.in" "<script src=\"@IV_NOT_GIVEN@\"></script>\n")
run_stage("-DFOLDER=${FOLDER}/bad" "-DFILES=${files}"
  "-DTEMPLATE=${FOLDER}/bad.html.in" "-DPAGE=${FOLDER}/bad/bad.html")
check("NOT code EQUAL 0" "a placeholder without a value did not stop the stage")
check("out MATCHES \"@IV_NOT_GIVEN@\"" "the message does not name the placeholder: ${out}")
check("NOT EXISTS \"${FOLDER}/bad/bad.html\"" "a page was written")

# A file name without a tail stops the stage.
file(WRITE "${FOLDER}/in/README" "text")
run_stage("-DFOLDER=${FOLDER}/bad" "-DFILES=README=${FOLDER}/in/README")
check("NOT code EQUAL 0" "a name without a tail did not stop the stage")
