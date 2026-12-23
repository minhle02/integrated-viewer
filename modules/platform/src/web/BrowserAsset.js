// The declared files of the plugins that a site offers: the page fetches each
// one when a plugin first asks for it. The page names the URL of each plugin's
// folder in Module.ivPluginUrls, as { "/user-plugins/p0": "https://..." }.
// A plugin of a folder with no URL is in the app's own files.
//
// The bytes go into memory that malloc gave. The C++ side takes it with the
// first poll that sees it, and frees it.
addToLibrary({
  $ivAssets: {next: 1, jobs: new Map()},

  // Starts the fetch of path in the plugin folder. Gives its id, or 0 if the
  // folder has no URL.
  ivWebAssetStart__proxy: 'sync',
  ivWebAssetStart__sig: 'ipp',
  ivWebAssetStart__deps: ['$ivAssets', '$UTF8ToString', 'malloc'],
  ivWebAssetStart: (folder, path) => {
    const urls = Module['ivPluginUrls'] || {};
    const base = urls[UTF8ToString(folder)];
    if (typeof base !== 'string') return 0;
    const id = ivAssets.next++;
    // state: 0 loading, 1 ready, 2 not found, 3 failed.
    const job = {state: 0, address: 0, size: 0, dropped: false};
    ivAssets.jobs.set(id, job);
    const url = base.replace(/\/+$/, '') + '/' + UTF8ToString(path);
    fetch(url).then(async (response) => {
      if (!response.ok) {
        job.state = response.status === 404 ? 2 : 3;
        return;
      }
      const bytes = new Uint8Array(await response.arrayBuffer());
      if (job.dropped) return;
      const address = _malloc(Math.max(bytes.length, 1));
      if (!address) {
        job.state = 3;
        return;
      }
      HEAPU8.set(bytes, address);
      job.address = address;
      job.size = bytes.length;
      job.state = 1;
    }).catch((error) => {
      console.warn('A plugin file could not be fetched: ' + url, error);
      job.state = 3;
    }).finally(() => {
      if (job.dropped) ivAssets.jobs.delete(id);
    });
    return id;
  },

  // The state of a fetch. Once it is not 0, the job is gone: for 1, address
  // (a pointer) and size (a double) get the bytes, which the caller frees.
  ivWebAssetPoll__proxy: 'sync',
  ivWebAssetPoll__sig: 'iipp',
  ivWebAssetPoll__deps: ['$ivAssets'],
  ivWebAssetPoll: (id, address, size) => {
    const job = ivAssets.jobs.get(id);
    if (!job) return 3;
    if (job.state === 0) return 0;
    ivAssets.jobs.delete(id);
    if (job.state === 1) {
      HEAPU32[(address >>> 0) / 4] = job.address;
      HEAPF64[(size >>> 0) / 8] = job.size;
    }
    return job.state;
  },

  // The caller no longer wants a fetch that has not ended.
  ivWebAssetDrop__proxy: 'sync',
  ivWebAssetDrop__sig: 'vi',
  ivWebAssetDrop__deps: ['$ivAssets', 'free'],
  ivWebAssetDrop: (id) => {
    const job = ivAssets.jobs.get(id);
    if (!job) return;
    if (job.state === 0) {
      job.dropped = true;  // it goes when the fetch ends
      return;
    }
    if (job.state === 1) _free(job.address);
    ivAssets.jobs.delete(id);
  },
});
