// Contrat interface ↔ moteur pour la fenêtre du navigateur (ui/index.html).
// L'interface n'a accès qu'à window.ruxen. Tous les appels renvoient des promesses.
//
// État diffusé par onState(cb) à chaque changement :
//   { tabs: [Tab], activeId, spaces: [Space], activeSpace, split: {left, right} | null,
//     maximized, fullscreen, theme: 'clair'|'sombre', adblock: {enabled, total} }
// Tab : { id, title, url, favicon, loading, canGoBack, canGoForward, pinned, space,
//         audible, muted, secure, blocked, zoom, internal }
// Space : { id, name, color }
const { contextBridge, ipcRenderer } = require('electron');
const { injectBrowserAction } = require('electron-chrome-extensions/browser-action');

// Élément <browser-action-list> : icônes et fenêtres surgissantes des extensions.
injectBrowserAction();

const call = (name, ...args) => ipcRenderer.invoke('ruxen:' + name, ...args);
const listen = (channel) => (cb) => {
  const handler = (_e, value) => cb(value);
  ipcRenderer.on(channel, handler);
  return () => ipcRenderer.removeListener(channel, handler);
};

contextBridge.exposeInMainWorld('ruxen', {
  // Zone où le moteur place le contenu web, en pixels CSS de la fenêtre.
  // À appeler à chaque changement de mise en page (ResizeObserver).
  setContentBounds: (rect) => ipcRenderer.send('ruxen:bounds', rect),
  // true tant qu'un menu, panneau ou palette de l'interface doit passer
  // au-dessus du contenu web (l'interface est alors placée au premier plan ;
  // sa zone de contenu doit rester transparente).
  setOverlay: (on) => ipcRenderer.send('ruxen:overlay', !!on),
  // Pendant une surimpression, le contenu web réel est masqué : le moteur
  // envoie une capture à afficher à sa place dans #content
  // ([{x, y, width, height, src}] en pixels CSS de la fenêtre), puis null à la fin.
  onSnapshot: listen('ruxen:snapshot'),

  state: () => call('state'),
  onState: listen('ruxen:state'),
  // Raccourcis captés dans les pages et transmis à l'interface :
  // 'command' (Ctrl+K/L), 'find' (Ctrl+F), 'history', 'downloads', 'bookmarks',
  // 'toggle-rail' (Ctrl+B), 'settings'.
  onCommand: listen('ruxen:command'),

  tabs: {
    create: (opts) => call('tabs.create', opts || {}),       // {url?, active?=true, space?}
    close: (id) => call('tabs.close', id),
    activate: (id) => call('tabs.activate', id),
    move: (id, index) => call('tabs.move', id, index),
    pin: (id, pinned) => call('tabs.pin', id, pinned),
    mute: (id, muted) => call('tabs.mute', id, muted),
    setSpace: (id, spaceId) => call('tabs.setSpace', id, spaceId),
    duplicate: (id) => call('tabs.duplicate', id),
    reopenClosed: () => call('tabs.reopenClosed'),
  },
  spaces: {
    create: (name, color) => call('spaces.create', name, color),
    rename: (id, name, color) => call('spaces.rename', id, name, color),
    remove: (id) => call('spaces.remove', id),
    activate: (id) => call('spaces.activate', id),
  },
  nav: {
    // Texte libre : adresse complète, domaine ou recherche (moteur choisi).
    go: (input, id) => call('nav.go', input, id),
    back: () => call('nav.back'),
    forward: () => call('nav.forward'),
    reload: (ignoreCache) => call('nav.reload', !!ignoreCache),
    stop: () => call('nav.stop'),
    home: () => call('nav.home'),
    zoom: (step) => call('nav.zoom', step),                   // +1, -1, 0 (réinitialise)
    find: (text, opts) => call('nav.find', text, opts || {}), // {forward, findNext}
    stopFind: () => call('nav.stopFind'),
    onFound: listen('ruxen:found'),                           // {active, matches}
  },
  // Suggestions de la barre de commande : onglets, historique, favoris.
  suggest: (text) => call('suggest', text),                   // [{kind, title, url, tabId?}]
  split: { toggle: (otherId) => call('split.toggle', otherId) },
  devtools: () => call('devtools'),
  print: () => call('print'),
  window: {
    minimize: () => call('window.minimize'),
    maximize: () => call('window.maximize'),                  // bascule
    close: () => call('window.close'),
  },
  adblock: {
    get: () => call('adblock.get'),                           // {enabled, total, onTab, siteAllowed}
    set: (enabled) => call('adblock.set', enabled),
    allowSite: (allowed) => call('adblock.allowSite', allowed), // site de l'onglet actif
  },
  extensions: {
    list: () => call('extensions.list'),                      // [{id, name, version, icon, enabled}]
    remove: (id) => call('extensions.remove', id),
    openStore: () => call('extensions.openStore'),
  },
  downloads: {
    list: () => call('downloads.list'),   // [{id, name, path, state, received, total}]
    open: (id) => call('downloads.open', id),
    show: (id) => call('downloads.show', id),
    cancel: (id) => call('downloads.cancel', id),
    onChange: listen('ruxen:downloads'),
  },
  history: {
    search: (text) => call('history.search', text),           // [{title, url, time}]
    clear: () => call('history.clear'),
  },
  bookmarks: {
    list: () => call('bookmarks.list'),                       // [{id, title, url}]
    toggle: () => call('bookmarks.toggle'),                   // onglet actif
    remove: (id) => call('bookmarks.remove', id),
  },
  settings: {
    get: () => call('settings.get'),
    set: (key, value) => call('settings.set', key, value),
  },
  // Ouvre une page interne dans un onglet : 'nouvel-onglet', 'parametres',
  // 'historique', 'telechargements', 'favoris', 'extensions', 'a-propos'.
  openInternal: (page) => call('openInternal', page),
});
