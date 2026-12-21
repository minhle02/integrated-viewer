// The JavaScript side of WasmPort. Every call goes to Module.ivPort, which
// whoever makes the module gives it before the client is made. Bytes are copied
// out of the module's memory, which may move when it grows.
addToLibrary({
  ivPortState__sig: 'vpp',
  ivPortState: (bytes, size) => {
    Module['ivPort'].state(HEAPU8.slice(bytes, bytes + size));
  },
  ivPortToProgram__sig: 'vipp',
  ivPortToProgram: (kind, bytes, size) => {
    Module['ivPort'].toProgram(kind, HEAPU8.slice(bytes, bytes + size));
  },
  ivPortSchedulePump__sig: 'v',
  ivPortSchedulePump: () => {
    Module['ivPort'].schedulePump();
  },
  ivPortChooseFiles__sig: 'vi',
  ivPortChooseFiles: (request) => {
    Module['ivPort'].chooseFiles(request);
  },
  ivPortChooseSaveFile__sig: 'vip',
  ivPortChooseSaveFile__deps: ['$UTF8ToString'],
  ivPortChooseSaveFile: (request, suggestedName) => {
    Module['ivPort'].chooseSaveFile(request, UTF8ToString(suggestedName));
  },
  ivPortCopyFile__sig: 'vipp',
  ivPortCopyFile__deps: ['$UTF8ToString'],
  ivPortCopyFile: (request, source, destination) => {
    Module['ivPort'].copyFile(
        request, UTF8ToString(source), UTF8ToString(destination));
  },
  // The text of a settings section, or none if the section is gone.
  ivPortSetting__sig: 'vppp',
  ivPortSetting__deps: ['$UTF8ToString'],
  ivPortSetting: (section, bytes, size) => {
    Module['ivPort'].setting(
        UTF8ToString(section),
        bytes === 0 ? null : HEAPU8.slice(bytes, bytes + size));
  },
  ivPortSetClipboard__sig: 'vpp',
  ivPortSetClipboard: (bytes, size) => {
    Module['ivPort'].setClipboard(HEAPU8.slice(bytes, bytes + size));
  },
});
