// API des pages internes ruxen://… (ui/pages/*.html), chargées dans un onglet.
// Exposée seulement sur le protocole ruxen: ; les sites web n'y ont pas accès.
const { contextBridge, ipcRenderer } = require('electron');

if (location.protocol === 'ruxen:') {
  const call = (name, ...args) => ipcRenderer.invoke('ruxen:' + name, ...args);
  contextBridge.exposeInMainWorld('ruxenPage', {
    topSites: () => call('page.topSites'),            // [{title, url, favicon}]
    go: (input) => call('nav.go', input),             // dans l'onglet courant
    settings: {
      get: () => call('settings.get'),
      set: (key, value) => call('settings.set', key, value),
    },
    history: {
      search: (text) => call('history.search', text),
      clear: () => call('history.clear'),
      remove: (url) => call('history.remove', url),
    },
    bookmarks: {
      list: () => call('bookmarks.list'),
      remove: (id) => call('bookmarks.remove', id),
    },
    downloads: {
      list: () => call('downloads.list'),
      open: (id) => call('downloads.open', id),
      show: (id) => call('downloads.show', id),
    },
    extensions: {
      list: () => call('extensions.list'),
      remove: (id) => call('extensions.remove', id),
      openStore: () => call('extensions.openStore'),
    },
    adblock: {
      get: () => call('adblock.get'),
      set: (enabled) => call('adblock.set', enabled),
    },
    clearData: (what) => call('page.clearData', what), // ['cache','cookies','history']
    about: () => call('page.about'),                  // {version, chromium, electron, node}
  });
}
