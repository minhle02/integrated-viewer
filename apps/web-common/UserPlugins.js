// The plugins that a site offers, for both web pages.
(() => {
  'use strict';
  // A site may offer plugins with window.ivPlugins: a list of folder URLs,
  // and of pack URLs (a name that ends in .ivplugin). Each folder has a
  // plugin.toml, which names its Lua files as
  // files = ["panel.lua", "gen/schema.lua"]: a web server cannot list a
  // folder. The entry_point is one of them. They are fetched before the
  // viewer starts, and written to /user-plugins in its file system. A pack
  // is fetched whole, and written there as a file: the viewer unpacks it. A
  // folder or a pack that cannot be fetched is skipped, and logged.
  const PART_NAME = /^[A-Za-z0-9_.-]+$/;
  const goodPath = (path) => path.split('/').every(
      (part) => PART_NAME.test(part) && part !== '.' && part !== '..');
  const fileNames = (toml) => {
    const list = /^\s*files\s*=\s*\[([^\]]*)\]/m.exec(toml);
    if (!list) return [];
    return [...list[1].matchAll(/"([^"]*)"|'([^']*)'/g)]
        .map((match) => match[1] ?? match[2])
        .filter(goodPath);
  };
  // Makes each folder of a path in the file system, if it is not there.
  const makeFolders = (folder, path) => {
    const parts = path.split('/').slice(0, -1);
    let at = folder;
    for (const part of parts) {
      at += '/' + part;
      if (!FS.analyzePath(at).exists) FS.mkdir(at);
    }
  };
  // What a site gives to each plugin with window.ivPluginArgs, by the name of
  // the plugin: {'remote-logs': {ticket: 'T-1'}}. Each value is written to
  // /plugin-args/<plugin>/<name>, which the viewer reads. One that breaks a
  // rule is skipped, and logged without its value.
  const PLUGIN_NAME = /^[a-z0-9-]+$/;
  const ARGUMENT_NAME = /^[A-Za-z0-9_-]{1,64}$/;
  const MOST_ARGUMENTS = 32;
  const MOST_BYTES = 4096;
  const readArguments = () => {
    const given = [];
    const all = window.ivPluginArgs;
    if (all === undefined) return given;
    if (all === null || typeof all !== 'object') {
      console.warn('window.ivPluginArgs is not an object.');
      return given;
    }
    for (const [plugin, values] of Object.entries(all)) {
      if (!PLUGIN_NAME.test(plugin) || values === null ||
          typeof values !== 'object') {
        console.warn('The arguments of a plugin were skipped: ' + plugin);
        continue;
      }
      let count = 0;
      for (const [name, value] of Object.entries(values)) {
        const bytes =
            typeof value === 'string' ? new TextEncoder().encode(value) : null;
        if (!ARGUMENT_NAME.test(name) || !bytes || bytes.length > MOST_BYTES ||
            count === MOST_ARGUMENTS) {
          console.warn(
              'An argument of ' + plugin + ' was skipped: ' + name + '. It ' +
              'must be a string of at most ' + MOST_BYTES + ' bytes, and one ' +
              'of at most ' + MOST_ARGUMENTS + '.');
          continue;
        }
        count += 1;
        given.push({plugin, name, bytes});
      }
    }
    return given;
  };
  const loadArguments = () => {
    const given = readArguments();
    if (!given.length) return;
    Module.preRun = [...(Module.preRun ?? []), () => {
      FS.mkdir('/plugin-args');
      for (const {plugin, name, bytes} of given) {
        makeFolders('/plugin-args', plugin + '/' + name);
        FS.writeFile('/plugin-args/' + plugin + '/' + name, bytes);
      }
    }];
  };
  const fetchBytes = async (url) => {
    const response = await fetch(url);
    if (!response.ok) throw new Error(url + ': ' + response.status);
    return new Uint8Array(await response.arrayBuffer());
  };
  const loadUserPlugins = async () => {
    if (window.ivRemote !== undefined) {
      console.error('window.ivRemote does nothing now. A plugin adds the logs ' +
          'of a server: see sdk/lua/examples/remote-logs.');
    }
    const urls = Array.isArray(window.ivPlugins) ? window.ivPlugins : [];
    const folders = [];
    const packs = [];
    for (const url of urls) {
      try {
        const base = String(url).replace(/\/+$/, '');
        if (base.endsWith('.ivplugin')) {
          const name = base.split('/').pop();
          if (!PART_NAME.test(name)) throw new Error(url + ': a bad name');
          packs.push({name, bytes: await fetchBytes(base)});
          continue;
        }
        const manifest = await fetchBytes(base + '/plugin.toml');
        const files = {'plugin.toml': manifest};
        for (const name of fileNames(new TextDecoder().decode(manifest))) {
          files[name] = await fetchBytes(base + '/' + name);
        }
        folders.push({base, files});
      } catch (error) {
        console.warn('A plugin folder was skipped.', error);
      }
    }
    if (!folders.length && !packs.length) return;
    Module.preRun = [...(Module.preRun ?? []), () => {
      FS.mkdir('/user-plugins');
      // The declared assets come later, from the plugin's URL.
      Module.ivPluginUrls = {};
      folders.forEach(({base, files}, index) => {
        const folder = '/user-plugins/p' + index;
        Module.ivPluginUrls[folder] = base;
        FS.mkdir(folder);
        for (const [name, bytes] of Object.entries(files)) {
          makeFolders(folder, name);
          FS.writeFile(folder + '/' + name, bytes);
        }
      });
      for (const {name, bytes} of packs) {
        FS.writeFile('/user-plugins/' + name, bytes);
      }
    }];
  };

  // Module is the page's: the files are written before main.
  window.ivLoadUserPlugins = () => {
    loadArguments();
    return loadUserPlugins();
  };
})();
