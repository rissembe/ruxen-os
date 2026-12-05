// Navigateur Ruxen : moteur (processus principal Electron).
// Interface : ui/ (page principale de la fenêtre, servie par ruxen://ui/).
// Onglets : WebContentsView posées au-dessus de l'interface, session persist:ruxen.
// Contrat avec l'interface : preload-ui.js et preload-pages.js.
'use strict';

const {
  app, BrowserWindow, WebContentsView, Menu, MenuItem, clipboard, dialog, ipcMain,
  nativeImage, nativeTheme, protocol, session, shell, net,
} = require('electron');
const fs = require('fs');
const path = require('path');
const os = require('os');

app.setName('ruxen-navigateur');
app.commandLine.appendSwitch('class', 'ruxen-navigateur');

protocol.registerSchemesAsPrivileged([{
  scheme: 'ruxen',
  privileges: { standard: true, secure: true, supportFetchAPI: true, corsEnabled: true, stream: true },
}]);

const UI_DIR = path.join(__dirname, 'ui');
const PAGES_DIR = path.join(UI_DIR, 'pages');
const ASSETS_DIR = path.join(__dirname, 'assets');
const PARTITION = 'persist:ruxen';
const NEW_TAB = 'ruxen://nouvel-onglet';
const INTERNAL_PAGES = ['nouvel-onglet', 'parametres', 'historique', 'telechargements',
  'favoris', 'extensions', 'a-propos'];

if (!app.requestSingleInstanceLock()) { app.quit(); process.exit(0); }

// ---------------------------------------------------------------- stockage
const dataDir = () => app.getPath('userData');
function readJSON(name, fallback) {
  try { return JSON.parse(fs.readFileSync(path.join(dataDir(), name), 'utf8')); } catch { return fallback; }
}
const pendingWrites = new Map();
function writeJSON(name, value, now) {
  const run = () => {
    pendingWrites.delete(name);
    const file = path.join(dataDir(), name);
    try {
      fs.mkdirSync(dataDir(), { recursive: true });
      fs.writeFileSync(file + '.tmp', JSON.stringify(value));
      fs.renameSync(file + '.tmp', file);
    } catch (e) { console.error('écriture', name, e.message); }
  };
  clearTimeout(pendingWrites.get(name));
  if (now) run(); else pendingWrites.set(name, setTimeout(run, 400));
}

function downloadsDir() {
  for (const name of ['Téléchargements', 'Downloads']) {
    const d = path.join(os.homedir(), name);
    if (fs.existsSync(d)) return d;
  }
  try { return app.getPath('downloads'); } catch { return os.homedir(); }
}

const DEFAULT_SETTINGS = {
  searchEngine: 'duckduckgo',
  homepage: NEW_TAB,
  theme: 'auto',              // 'auto' | 'clair' | 'sombre'
  adblock: true,
  allowedSites: [],           // sites sans bloqueur
  restoreSession: true,
  downloadDir: '',            // vide : ~/Téléchargements
  askDownload: false,
  railCollapsed: false,
  permissions: {},            // {hôte: {permission: true|false}}
  blockedTotal: 0,
};
let settings = { ...DEFAULT_SETTINGS, ...readJSON('settings.json', {}) };
let history = readJSON('history.json', []);          // [{url, title, time, favicon}]
let bookmarks = readJSON('bookmarks.json', []);      // [{id, title, url, favicon}]
let downloadsDone = readJSON('downloads.json', []);
const saveSettings = () => writeJSON('settings.json', settings);
const saveHistory = () => writeJSON('history.json', history);
const saveBookmarks = () => writeJSON('bookmarks.json', bookmarks);

const SEARCH = {
  duckduckgo: 'https://duckduckgo.com/?q=',
  google: 'https://www.google.com/search?q=',
  bing: 'https://www.bing.com/search?q=',
  qwant: 'https://www.qwant.com/?q=',
  ecosia: 'https://www.ecosia.org/search?q=',
  startpage: 'https://www.startpage.com/sp/search?query=',
  brave: 'https://search.brave.com/search?q=',
};
function searchURL(text) {
  return (SEARCH[settings.searchEngine] || SEARCH.duckduckgo) + encodeURIComponent(text);
}
function resolveInput(input) {
  const text = String(input || '').trim();
  if (!text) return settings.homepage || NEW_TAB;
  if (/^(https?|file|ruxen|about|view-source|chrome-extension|data):/i.test(text)) return text;
  if (INTERNAL_PAGES.includes(text)) return 'ruxen://' + text;
  if (/^(localhost|127\.0\.0\.1|\[::1\])(:\d+)?(\/.*)?$/i.test(text)) return 'http://' + text;
  if (/^\d{1,3}(\.\d{1,3}){3}(:\d+)?(\/.*)?$/.test(text)) return 'http://' + text;
  if (!/\s/.test(text) && /^[^\s/]+\.[a-z¡-￿]{2,}(:\d+)?([/?#].*)?$/i.test(text)) return 'https://' + text;
  return searchURL(text);
}
const hostOf = (url) => { try { return new URL(url).hostname; } catch { return ''; } };

// ---------------------------------------------------------------- état
let win = null;
let ui = null;                     // webContents de l'interface
let tabsSession = null;
let extensions = null;
let blocker = null;
const tabs = new Map();            // id → tab
let order = [];                    // ordre global des identifiants
let activeId = null;
let spaces = [{ id: 'perso', name: 'Perso', color: '#3fb34a' }];
let activeSpace = 'perso';
let split = null;                  // {left, right}
let contentBounds = { x: 0, y: 0, width: 0, height: 0 };
let overlay = false;
let overlayGen = 0;
let fullscreenTab = null;
const closedTabs = [];
let nextId = 1;
const lastActiveInSpace = {};

function tabByWebContents(wc) {
  for (const t of tabs.values()) if (t.view.webContents === wc) return t;
  return null;
}
const isInternal = (url) => /^ruxen:/i.test(url || '');

function serializeTab(t) {
  const wc = t.view.webContents;
  const destroyed = wc.isDestroyed();
  const url = t.errorUrl || (destroyed ? t.url : wc.getURL()) || t.url || '';
  const nav = destroyed ? null : wc.navigationHistory;
  return {
    id: t.id,
    title: t.title || (isInternal(url) ? internalTitle(url) : url) || 'Nouvel onglet',
    url,
    favicon: t.favicon || (isInternal(url) ? 'ruxen://assets/logo-64.png' : ''),
    loading: !destroyed && wc.isLoading(),
    canGoBack: !!nav && nav.canGoBack(),
    canGoForward: !!nav && nav.canGoForward(),
    pinned: t.pinned,
    space: t.space,
    audible: !destroyed && wc.isCurrentlyAudible(),
    muted: !destroyed && wc.isAudioMuted(),
    secure: /^(https|ruxen):/i.test(url),
    blocked: t.blocked,
    zoom: destroyed ? 100 : Math.round(wc.getZoomFactor() * 100),
    internal: isInternal(url),
  };
}
function internalTitle(url) {
  const titles = {
    'nouvel-onglet': 'Nouvel onglet', parametres: 'Paramètres', historique: 'Historique',
    telechargements: 'Téléchargements', favoris: 'Favoris', extensions: 'Extensions',
    'a-propos': 'À propos', erreur: 'Page inaccessible',
  };
  return titles[hostOf(url)] || 'Ruxen';
}

function getState() {
  return {
    tabs: order.map((id) => tabs.get(id)).filter(Boolean).map(serializeTab),
    activeId,
    spaces,
    activeSpace,
    split,
    maximized: !!win && win.isMaximized(),
    fullscreen: !!win && win.isFullScreen(),
    theme: nativeTheme.shouldUseDarkColors ? 'sombre' : 'clair',
    themeSetting: settings.theme,
    railCollapsed: settings.railCollapsed,
    adblock: { enabled: settings.adblock, total: settings.blockedTotal },
  };
}
let stateQueued = false;
function pushState() {
  if (stateQueued) return;
  stateQueued = true;
  setTimeout(() => {
    stateQueued = false;
    if (ui && !ui.isDestroyed()) ui.send('ruxen:state', getState());
    saveSession();
  }, 16);
}

function saveSession() {
  const data = {
    spaces, activeSpace,
    tabs: order.map((id) => tabs.get(id)).filter(Boolean).map((t) => ({
      url: t.errorUrl || (t.view.webContents.isDestroyed() ? t.url : t.view.webContents.getURL()) || t.url,
      title: t.title, pinned: t.pinned, space: t.space, active: t.id === activeId,
    })),
  };
  writeJSON('session.json', data);
}

// ---------------------------------------------------------------- disposition
function visibleTabs() {
  if (fullscreenTab && tabs.has(fullscreenTab)) return [tabs.get(fullscreenTab)];
  if (split && tabs.has(split.left) && tabs.has(split.right)) return [tabs.get(split.left), tabs.get(split.right)];
  const t = tabs.get(activeId);
  return t ? [t] : [];
}
function boundsFor(list) {
  if (fullscreenTab) {
    const [w, h] = win.getContentSize();
    return [{ x: 0, y: 0, width: w, height: h }];
  }
  const b = contentBounds;
  if (list.length === 2) {
    const gap = 6;
    const lw = Math.floor((b.width - gap) / 2);
    return [
      { x: b.x, y: b.y, width: lw, height: b.height },
      { x: b.x + lw + gap, y: b.y, width: b.width - lw - gap, height: b.height },
    ];
  }
  return [{ ...b }];
}
function place(view, r) {
  view.setBounds({
    x: Math.round(r.x), y: Math.round(r.y),
    width: Math.max(0, Math.round(r.width)), height: Math.max(0, Math.round(r.height)),
  });
  if (!win.contentView.children.includes(view)) win.contentView.addChildView(view);
}
function layout() {
  if (!win || win.isDestroyed()) return;
  const show = overlay ? [] : visibleTabs();
  const children = win.contentView.children;
  for (const t of tabs.values()) {
    if (!show.includes(t) && children.includes(t.view)) win.contentView.removeChildView(t.view);
    if (t.devtools && !(show.length === 1 && show[0] === t && !fullscreenTab) && children.includes(t.devtools)) {
      win.contentView.removeChildView(t.devtools);
    }
  }
  const rects = boundsFor(show);
  show.forEach((t, i) => {
    const r = rects[i];
    if (t.devtools && show.length === 1 && !fullscreenTab) {
      // Outils de développement intégrés sous la page (pas de fenêtre séparée).
      const gap = 6;
      const top = Math.round(r.height * 0.56);
      place(t.view, { x: r.x, y: r.y, width: r.width, height: top });
      place(t.devtools, { x: r.x, y: r.y + top + gap, width: r.width, height: r.height - top - gap });
    } else {
      place(t.view, r);
    }
  });
}

async function setOverlay(on) {
  if (on === overlay) return;
  const gen = ++overlayGen;
  if (on) {
    const show = visibleTabs();
    const rects = boundsFor(show);
    const shots = await Promise.all(show.map(async (t, i) => {
      try {
        const img = await t.view.webContents.capturePage();
        return { ...rects[i], src: 'data:image/jpeg;base64,' + img.toJPEG(88).toString('base64') };
      } catch { return null; }
    }));
    if (gen !== overlayGen) return;
    if (ui && !ui.isDestroyed()) ui.send('ruxen:snapshot', shots.filter(Boolean));
    overlay = true;
    // Laisse à l'interface le temps d'afficher la capture avant de retirer la page.
    setTimeout(() => { if (gen === overlayGen) layout(); }, 30);
  } else {
    overlay = false;
    layout();
    setTimeout(() => {
      if (gen === overlayGen && ui && !ui.isDestroyed()) ui.send('ruxen:snapshot', null);
    }, 30);
  }
}

// ---------------------------------------------------------------- onglets
const tabWebPreferences = () => ({
  session: tabsSession,
  preload: path.join(__dirname, 'preload-pages.js'),
  contextIsolation: true,
  sandbox: true,
  nodeIntegration: false,
  spellcheck: true,
  scrollBounce: false,
});

function createTab(opts = {}) {
  const view = new WebContentsView(opts.webContents
    ? { webContents: opts.webContents }
    : { webPreferences: tabWebPreferences() });
  view.setBackgroundColor('#ffffff');
  const t = {
    id: nextId++,
    view,
    title: opts.title || '',
    url: opts.url || '',
    favicon: '',
    pinned: !!opts.pinned,
    space: opts.space && spaces.some((s) => s.id === opts.space) ? opts.space : activeSpace,
    blocked: 0,
    errorUrl: null,
  };
  tabs.set(t.id, t);
  // Placement : après l'onglet d'origine, sinon en fin de liste.
  const afterId = opts.after;
  const at = afterId != null ? order.indexOf(afterId) : -1;
  if (at >= 0) order.splice(at + 1, 0, t.id); else order.push(t.id);

  wireTab(t);
  if (extensions) extensions.addTab(view.webContents, win);
  if (!opts.webContents) {
    view.webContents.loadURL(resolveInput(opts.url || settings.homepage || NEW_TAB)).catch(() => {});
  }
  if (opts.active !== false) activateTab(t.id);
  else pushState();
  return t;
}

function wireTab(t) {
  const wc = t.view.webContents;
  wc.setWindowOpenHandler(({ url, disposition }) => {
    if (isInternal(url) && !isInternal(wc.getURL())) return { action: 'deny' };
    return {
      action: 'allow',
      outlivesOpener: true,
      createWindow: (options) => {
        const nt = createTab({
          webContents: options.webContents,
          url,
          after: t.id,
          space: t.space,
          active: disposition !== 'background-tab',
        });
        return nt.view.webContents;
      },
    };
  });
  const update = () => pushState();
  wc.on('page-title-updated', (_e, title) => {
    t.title = title;
    const h = history.find((x) => x.url === wc.getURL());
    if (h && !isInternal(h.url)) { h.title = title; saveHistory(); }
    update();
  });
  wc.on('page-favicon-updated', (_e, favicons) => {
    t.favicon = favicons && favicons[0] || '';
    const h = history.find((x) => x.url === wc.getURL());
    if (h) { h.favicon = t.favicon; saveHistory(); }
    update();
  });
  wc.on('did-start-loading', update);
  wc.on('did-stop-loading', update);
  wc.on('did-start-navigation', (details) => {
    if (details.isMainFrame && !details.isSameDocument) {
      t.blocked = 0;
      if (!/^ruxen:\/\/erreur/i.test(details.url)) t.errorUrl = null;
      t.favicon = '';
      update();
    }
  });
  wc.on('did-navigate', (_e, url) => {
    t.url = url;
    if (!isInternal(url)) addHistory(url, wc.getTitle());
    update();
  });
  wc.on('did-navigate-in-page', (_e, url, isMainFrame) => {
    if (isMainFrame) { t.url = url; if (!isInternal(url)) addHistory(url, wc.getTitle()); }
    update();
  });
  wc.on('did-fail-load', (_e, code, desc, url, isMainFrame) => {
    if (!isMainFrame || code === -3 || isInternal(url)) return;
    t.errorUrl = url;
    wc.loadURL('ruxen://erreur/?code=' + encodeURIComponent(code) + '&desc=' +
      encodeURIComponent(desc) + '&url=' + encodeURIComponent(url)).catch(() => {});
  });
  wc.on('will-navigate', (e) => {
    // Un site ne peut pas ouvrir les pages internes.
    if (isInternal(e.url) && !isInternal(wc.getURL())) e.preventDefault();
  });
  wc.on('audio-state-changed', update);
  wc.on('zoom-changed', (_e, dir) => { zoomTab(t, dir === 'in' ? 1 : -1); });
  wc.on('found-in-page', (_e, r) => {
    if (t.id === activeId && ui) ui.send('ruxen:found', { active: r.activeMatchOrdinal, matches: r.matches });
  });
  wc.on('enter-html-full-screen', () => { fullscreenTab = t.id; win.setFullScreen(true); layout(); pushState(); });
  wc.on('leave-html-full-screen', () => { fullscreenTab = null; win.setFullScreen(false); layout(); pushState(); });
  wc.on('context-menu', (_e, params) => showContextMenu(t, params));
  wc.on('before-input-event', (e, input) => handleShortcut(e, input));
  wc.on('destroyed', () => { if (tabs.has(t.id)) dropTab(t.id, false); });
}

function addHistory(url, title) {
  if (!/^https?:/i.test(url)) return;
  const now = Date.now();
  const last = history[history.length - 1];
  if (last && last.url === url) { last.time = now; if (title) last.title = title; }
  else history.push({ url, title: title || url, time: now });
  if (history.length > 10000) history = history.slice(-8000);
  saveHistory();
}

function tabsOfSpace(space) {
  return order.map((id) => tabs.get(id)).filter((t) => t && t.space === space);
}

function activateTab(id) {
  const t = tabs.get(id);
  if (!t) return;
  if (t.space !== activeSpace) activeSpace = t.space;
  activeId = id;
  lastActiveInSpace[t.space] = id;
  if (split && split.left !== id && split.right !== id) split = null;
  layout();
  if (!overlay) t.view.webContents.focus();
  if (extensions) extensions.selectTab(t.view.webContents);
  pushState();
}

function dropTab(id, destroy) {
  const t = tabs.get(id);
  if (!t) return;
  const wc = t.view.webContents;
  if (!wc.isDestroyed()) {
    const url = t.errorUrl || wc.getURL();
    if (url) {
      closedTabs.push({ url, title: t.title, space: t.space, index: order.indexOf(id), pinned: t.pinned });
      if (closedTabs.length > 25) closedTabs.shift();
    }
  }
  const spaceTabs = tabsOfSpace(t.space);
  const pos = spaceTabs.indexOf(t);
  tabs.delete(id);
  order = order.filter((x) => x !== id);
  if (split && (split.left === id || split.right === id)) split = null;
  if (fullscreenTab === id) { fullscreenTab = null; if (win && !win.isDestroyed()) win.setFullScreen(false); }
  if (t.devtools) closeDevTools(t);
  if (win && !win.isDestroyed() && win.contentView.children.includes(t.view)) win.contentView.removeChildView(t.view);
  if (destroy && !wc.isDestroyed()) {
    if (extensions) { try { extensions.removeTab(wc); } catch { /* déjà retiré */ } }
    wc.close();
  }
  if (activeId === id) {
    const rest = tabsOfSpace(t.space);
    const next = rest[Math.min(pos, rest.length - 1)];
    if (next) activateTab(next.id);
    else { activeId = null; createTab({ space: t.space }); }
  } else {
    layout();
    pushState();
  }
}

function zoomTab(t, step) {
  const levels = [0.25, 0.33, 0.5, 0.67, 0.75, 0.8, 0.9, 1, 1.1, 1.25, 1.5, 1.75, 2, 2.5, 3, 4, 5];
  const wc = t.view.webContents;
  if (step === 0) wc.setZoomFactor(1);
  else {
    const z = wc.getZoomFactor();
    const next = step > 0 ? levels.find((l) => l > z + 0.001) : [...levels].reverse().find((l) => l < z - 0.001);
    if (next) wc.setZoomFactor(next);
  }
  pushState();
}

function activeTab() { return tabs.get(activeId) || null; }
function activeWC() { const t = activeTab(); return t ? t.view.webContents : null; }

function openInternal(page) {
  const url = 'ruxen://' + page;
  for (const t of tabs.values()) {
    const u = t.view.webContents.isDestroyed() ? '' : t.view.webContents.getURL();
    if (u.replace(/\/$/, '') === url) { activateTab(t.id); return t.id; }
  }
  const cur = activeTab();
  const curUrl = cur ? cur.view.webContents.getURL() : '';
  if (cur && /^ruxen:\/\/nouvel-onglet\/?$/.test(curUrl)) {
    cur.view.webContents.loadURL(url).catch(() => {});
    return cur.id;
  }
  return createTab({ url, after: activeId }).id;
}

function sendCommand(cmd) {
  if (!ui || ui.isDestroyed()) return;
  ui.focus();
  ui.send('ruxen:command', cmd);
}

// ---------------------------------------------------------------- raccourcis
function handleShortcut(e, input) {
  if (input.type !== 'keyDown') return;
  const ctrl = input.control || input.meta;
  const key = input.key.length === 1 ? input.key.toLowerCase() : input.key;
  const t = activeTab();
  const wc = t && t.view.webContents;
  let done = true;
  if (ctrl && !input.shift && key === 't') createTab({ after: activeId });
  else if (ctrl && input.shift && key === 't') reopenClosed();
  else if (ctrl && key === 'w') { if (t) dropTab(t.id, true); }
  else if (ctrl && key === 'l') sendCommand('address');
  else if (ctrl && key === 'k') sendCommand('command');
  else if (input.key === 'F6') sendCommand('command');
  else if (ctrl && key === 'f') sendCommand('find');
  else if (ctrl && !input.shift && key === 'b') sendCommand('toggle-rail');
  else if (ctrl && key === 'h') sendCommand('history');
  else if (ctrl && key === 'j') sendCommand('downloads');
  else if (ctrl && input.shift && key === 'o') sendCommand('bookmarks');
  else if (ctrl && key === ',') sendCommand('settings');
  else if (ctrl && key === 'd') toggleBookmark();
  else if (ctrl && key === 'p') { if (wc) wc.print({}); }
  else if (ctrl && key === 'u') { if (wc) createTab({ url: 'view-source:' + wc.getURL(), after: activeId }); }
  else if (ctrl && input.shift && key === 's') toggleSplit();
  else if (ctrl && key === 'tab') cycleTab(input.shift ? -1 : 1);
  else if (ctrl && (input.key === 'PageDown' || input.key === 'PageUp')) cycleTab(input.key === 'PageDown' ? 1 : -1);
  else if (ctrl && /^[1-9]$/.test(key)) {
    const list = tabsOfSpace(activeSpace);
    const target = key === '9' ? list[list.length - 1] : list[Number(key) - 1];
    if (target) activateTab(target.id);
  }
  else if (ctrl && (key === '=' || key === '+')) { if (t) zoomTab(t, 1); }
  else if (ctrl && key === '-') { if (t) zoomTab(t, -1); }
  else if (ctrl && key === '0') { if (t) zoomTab(t, 0); }
  else if (input.key === 'F5' || (ctrl && key === 'r')) {
    if (t) reloadTab(t, input.shift || (ctrl && input.key === 'F5'));
  }
  else if (input.key === 'F12' || (ctrl && input.shift && (key === 'i' || key === 'j' || key === 'c'))) openDevTools();
  else if (input.key === 'F11') win.setFullScreen(!win.isFullScreen());
  else if (input.alt && input.key === 'ArrowLeft') { if (wc && wc.navigationHistory.canGoBack()) wc.navigationHistory.goBack(); }
  else if (input.alt && input.key === 'ArrowRight') { if (wc && wc.navigationHistory.canGoForward()) wc.navigationHistory.goForward(); }
  else if (input.alt && input.key === 'Home') { if (wc) wc.loadURL(resolveInput(settings.homepage)); }
  else if (input.key === 'Escape' && wc && wc.isLoading() && e.sender === wc) wc.stop();
  else done = false;
  if (done) e.preventDefault();
}

function cycleTab(dir) {
  const list = tabsOfSpace(activeSpace);
  if (list.length < 2) return;
  const i = list.findIndex((t) => t.id === activeId);
  activateTab(list[(i + dir + list.length) % list.length].id);
}
function reloadTab(t, ignoreCache) {
  const wc = t.view.webContents;
  if (t.errorUrl) { const u = t.errorUrl; t.errorUrl = null; wc.loadURL(u).catch(() => {}); return; }
  if (ignoreCache) wc.reloadIgnoringCache(); else wc.reload();
}
function reopenClosed() {
  const c = closedTabs.pop();
  if (!c) return null;
  const space = spaces.some((s) => s.id === c.space) ? c.space : activeSpace;
  const t = createTab({ url: c.url, space, pinned: c.pinned });
  order = order.filter((x) => x !== t.id);
  order.splice(Math.min(c.index, order.length), 0, t.id);
  pushState();
  return t.id;
}
function openDevTools(forceOpen) {
  const t = activeTab();
  if (!t) return;
  const wc = t.view.webContents;
  if (t.devtools) { if (!forceOpen) closeDevTools(t); return; }
  const dv = new WebContentsView();
  dv.setBackgroundColor(nativeTheme.shouldUseDarkColors ? '#202124' : '#ffffff');
  t.devtools = dv;
  wc.setDevToolsWebContents(dv.webContents);
  wc.openDevTools({ mode: 'detach', activate: false });
  dv.webContents.on('before-input-event', (e, input) => {
    if (input.type !== 'keyDown') return;
    const ctrl = input.control || input.meta;
    const k = input.key.length === 1 ? input.key.toLowerCase() : input.key;
    if (input.key === 'F12' || (ctrl && input.shift && (k === 'i' || k === 'j' || k === 'c'))) { e.preventDefault(); closeDevTools(t); }
    else if (ctrl && ['t', 'w', 'l', 'k'].includes(k) && !input.shift) handleShortcut(e, input);
  });
  wc.once('devtools-closed', () => { if (t.devtools === dv) closeDevTools(t, true); });
  layout();
}
function closeDevTools(t, already) {
  const dv = t.devtools;
  if (!dv) return;
  t.devtools = null;
  const wc = t.view.webContents;
  if (!already && !wc.isDestroyed() && wc.isDevToolsOpened()) wc.closeDevTools();
  if (win && !win.isDestroyed() && win.contentView.children.includes(dv)) win.contentView.removeChildView(dv);
  if (!dv.webContents.isDestroyed()) dv.webContents.close();
  layout();
  if (!wc.isDestroyed() && t.id === activeId && !overlay) wc.focus();
}
function toggleSplit(otherId) {
  if (split) { split = null; layout(); pushState(); return null; }
  const cur = activeTab();
  if (!cur) return null;
  let other = otherId != null ? tabs.get(otherId) : null;
  if (!other || other === cur) {
    other = tabsOfSpace(activeSpace).filter((t) => t !== cur).pop() || createTab({ active: false, after: cur.id });
  }
  split = { left: cur.id, right: other.id };
  layout();
  pushState();
  return split;
}
function toggleBookmark() {
  const wc = activeWC();
  if (!wc) return false;
  const url = wc.getURL();
  const i = bookmarks.findIndex((b) => b.url === url);
  if (i >= 0) bookmarks.splice(i, 1);
  else bookmarks.unshift({ id: Date.now().toString(36), title: wc.getTitle() || url, url, favicon: activeTab().favicon });
  saveBookmarks();
  pushState();
  return i < 0;
}

// ---------------------------------------------------------------- menu contextuel
function showContextMenu(t, params) {
  const wc = t.view.webContents;
  const m = new Menu();
  const add = (label, click, opts = {}) => m.append(new MenuItem({ label, click, ...opts }));
  const sep = () => { if (m.items.length && m.items[m.items.length - 1].type !== 'separator') m.append(new MenuItem({ type: 'separator' })); };
  const f = params.editFlags;

  if (params.isEditable && params.misspelledWord) {
    for (const s of params.dictionarySuggestions.slice(0, 5)) add(s, () => wc.replaceMisspelling(s), { accelerator: undefined });
    if (!params.dictionarySuggestions.length) add('Aucune suggestion', null, { enabled: false });
    add('Ajouter au dictionnaire', () => wc.session.addWordToSpellCheckerDictionary(params.misspelledWord));
    sep();
  }
  if (params.linkURL) {
    add('Ouvrir le lien dans un nouvel onglet', () => createTab({ url: params.linkURL, after: t.id, space: t.space }));
    add('Ouvrir le lien en arrière-plan', () => createTab({ url: params.linkURL, after: t.id, space: t.space, active: false }));
    add('Ouvrir le lien dans l\'écran partagé', () => {
      const nt = createTab({ url: params.linkURL, after: t.id, space: t.space, active: false });
      split = null; activateTab(t.id); toggleSplit(nt.id);
    });
    sep();
    add('Copier l\'adresse du lien', () => clipboard.writeText(params.linkURL));
    if (params.linkText) add('Copier le texte du lien', () => clipboard.writeText(params.linkText));
    add('Enregistrer le lien sous…', () => saveAs(wc, params.linkURL));
    sep();
  }
  if (params.mediaType === 'image' && params.srcURL) {
    add('Ouvrir l\'image dans un nouvel onglet', () => createTab({ url: params.srcURL, after: t.id, space: t.space }));
    add('Enregistrer l\'image sous…', () => saveAs(wc, params.srcURL));
    add('Copier l\'image', () => wc.copyImageAt(params.x, params.y));
    add('Copier l\'adresse de l\'image', () => clipboard.writeText(params.srcURL));
    sep();
  } else if ((params.mediaType === 'video' || params.mediaType === 'audio') && params.srcURL) {
    const ms = params.mediaFlags || {};
    const exec = (js) => wc.executeJavaScript(`(() => { const el = document.elementFromPoint(${params.x}, ${params.y}); const m = el && (el.closest('video,audio') || el.querySelector && el.querySelector('video,audio')); if (m) { ${js} } })()`).catch(() => {});
    add(ms.isPaused ? 'Lecture' : 'Pause', () => exec(ms.isPaused ? 'm.play()' : 'm.pause()'));
    add(ms.isMuted ? 'Rétablir le son' : 'Couper le son', () => exec('m.muted = !m.muted'));
    add('Lire en boucle', () => exec('m.loop = !m.loop'), { type: 'checkbox', checked: !!ms.isLooping });
    add('Afficher les commandes', () => exec('m.controls = !m.controls'), { type: 'checkbox', checked: !!ms.hasControls });
    if (params.mediaType === 'video' && ms.canPictureInPicture !== false) add('Image dans l\'image', () => exec('m.requestPictureInPicture()'));
    add(params.mediaType === 'video' ? 'Enregistrer la vidéo sous…' : 'Enregistrer l\'audio sous…', () => saveAs(wc, params.srcURL));
    add('Copier l\'adresse du média', () => clipboard.writeText(params.srcURL));
    sep();
  }
  if (params.isEditable) {
    add('Annuler', () => wc.undo(), { enabled: f.canUndo });
    add('Rétablir', () => wc.redo(), { enabled: f.canRedo });
    sep();
    add('Couper', () => wc.cut(), { enabled: f.canCut });
    add('Copier', () => wc.copy(), { enabled: f.canCopy });
    add('Coller', () => wc.paste(), { enabled: f.canPaste });
    add('Coller sans mise en forme', () => wc.pasteAndMatchStyle(), { enabled: f.canPaste });
    add('Supprimer', () => wc.delete(), { enabled: f.canDelete });
    sep();
    add('Tout sélectionner', () => wc.selectAll(), { enabled: f.canSelectAll });
    sep();
  } else if (params.selectionText && params.selectionText.trim()) {
    const sel = params.selectionText.trim();
    const short = sel.length > 24 ? sel.slice(0, 24) + '…' : sel;
    add('Copier', () => wc.copy());
    add(`Rechercher « ${short} »`, () => createTab({ url: searchURL(sel), after: t.id, space: t.space }));
    if (/^\S+\.\S{2,}$/.test(sel)) add(`Ouvrir « ${short} »`, () => createTab({ url: resolveInput(sel), after: t.id, space: t.space }));
    sep();
  }
  if (!params.linkURL && !params.mediaType.match(/image|video|audio/) && !params.isEditable && !params.selectionText) {
    const nav = wc.navigationHistory;
    add('Précédent', () => nav.goBack(), { enabled: nav.canGoBack() });
    add('Suivant', () => nav.goForward(), { enabled: nav.canGoForward() });
    add('Actualiser', () => reloadTab(t, false));
    sep();
    const marked = bookmarks.some((b) => b.url === wc.getURL());
    add(marked ? 'Retirer des favoris' : 'Ajouter aux favoris', () => { activateTab(t.id); toggleBookmark(); });
    add('Enregistrer la page sous…', () => savePage(wc));
    add('Imprimer…', () => wc.print({}));
    add('Copier l\'adresse de la page', () => clipboard.writeText(t.errorUrl || wc.getURL()));
    sep();
    add('Afficher le code source', () => createTab({ url: 'view-source:' + wc.getURL(), after: t.id, space: t.space }));
  }
  if (extensions) {
    const items = extensions.getContextMenuItems(wc, params);
    if (items.length) { sep(); items.forEach((it) => m.append(it)); }
  }
  sep();
  add('Inspecter', () => {
    if (t.id !== activeId) activateTab(t.id);
    openDevTools(true);
    wc.inspectElement(params.x, params.y);
  });
  m.popup({ window: win });
}

const saveAsURLs = new Set();
function saveAs(wc, url) { saveAsURLs.add(url); wc.downloadURL(url); }
async function savePage(wc) {
  const name = (wc.getTitle() || 'page').replace(/[\\/:*?"<>|]+/g, '_').slice(0, 120) + '.html';
  const r = await dialog.showSaveDialog(win, {
    title: 'Enregistrer la page', defaultPath: path.join(downloadsTarget(), name),
    filters: [{ name: 'Page web complète', extensions: ['html'] }],
  });
  if (!r.canceled && r.filePath) wc.savePage(r.filePath, 'HTMLComplete').catch((e) => console.error(e));
}

// ---------------------------------------------------------------- téléchargements
const liveDownloads = new Map();     // id → {item, info}
let downloadSeq = Date.now();
function downloadsTarget() {
  const d = settings.downloadDir || downloadsDir();
  try { fs.mkdirSync(d, { recursive: true }); } catch { /* répertoire existant */ }
  return d;
}
function uniquePath(dir, name) {
  const ext = path.extname(name);
  const base = path.basename(name, ext) || 'fichier';
  let p = path.join(dir, base + ext);
  for (let i = 1; fs.existsSync(p); i++) p = path.join(dir, `${base} (${i})${ext}`);
  return p;
}
function downloadsList() {
  const live = [...liveDownloads.values()].map((d) => d.info);
  return [...live, ...downloadsDone.filter((d) => !liveDownloads.has(d.id))].sort((a, b) => b.time - a.time);
}
function pushDownloads() {
  if (ui && !ui.isDestroyed()) ui.send('ruxen:downloads', downloadsList());
}
function onWillDownload(_e, item) {
  const id = String(downloadSeq++);
  const url = item.getURL();
  if (saveAsURLs.has(url) || settings.askDownload) {
    saveAsURLs.delete(url);
    item.setSaveDialogOptions({ title: 'Enregistrer sous', defaultPath: path.join(downloadsTarget(), item.getFilename()) });
  } else {
    item.setSavePath(uniquePath(downloadsTarget(), item.getFilename()));
  }
  const info = {
    id, url, name: item.getFilename(), path: item.getSavePath(),
    state: 'progressing', received: 0, total: item.getTotalBytes(), time: Date.now(),
  };
  liveDownloads.set(id, { item, info });
  item.on('updated', (_ev, state) => {
    info.state = state === 'interrupted' ? 'interrupted' : (item.isPaused() ? 'paused' : 'progressing');
    info.received = item.getReceivedBytes();
    info.total = item.getTotalBytes();
    info.path = item.getSavePath();
    info.name = path.basename(info.path) || info.name;
    pushDownloads();
  });
  item.once('done', (_ev, state) => {
    info.state = state;
    info.received = item.getReceivedBytes();
    info.path = item.getSavePath();
    info.name = path.basename(info.path) || info.name;
    liveDownloads.delete(id);
    if (info.path) {
      downloadsDone.unshift({ ...info });
      downloadsDone = downloadsDone.slice(0, 300);
      writeJSON('downloads.json', downloadsDone);
    }
    pushDownloads();
  });
  pushDownloads();
  sendCommand('downloads-started');
}

// ---------------------------------------------------------------- bloqueur
function siteAllowed(host) {
  return !!host && settings.allowedSites.some((s) => host === s || host.endsWith('.' + s));
}
function tabForRequest(details) {
  if (details.webContentsId != null) {
    for (const t of tabs.values()) {
      if (!t.view.webContents.isDestroyed() && t.view.webContents.id === details.webContentsId) return t;
    }
  }
  return null;
}
async function setupAdblock() {
  const { ElectronBlocker } = require('@ghostery/adblocker-electron');
  const engineFile = path.join(__dirname, 'adblock-engine.bin');
  const cacheFile = path.join(dataDir(), 'adblock-engine.bin');
  try {
    const file = fs.existsSync(cacheFile) && fs.statSync(cacheFile).mtimeMs > (fs.existsSync(engineFile) ? fs.statSync(engineFile).mtimeMs : 0)
      ? cacheFile : engineFile;
    blocker = ElectronBlocker.deserialize(new Uint8Array(fs.readFileSync(file)));
  } catch {
    try {
      blocker = await ElectronBlocker.fromPrebuiltAdsAndTracking((u, o) => net.fetch(u, o));
      fs.writeFileSync(cacheFile, blocker.serialize());
    } catch (e) {
      console.error('bloqueur indisponible :', e.message);
      return;
    }
  }
  // Exceptions par site et compteurs, autour des fonctions du moteur.
  const before = blocker.onBeforeRequest;
  blocker.onBeforeRequest = (details, cb) => {
    const t = tabForRequest(details);
    const pageHost = hostOf(t ? (t.view.webContents.getURL() || t.url) : details.referrer);
    if (!settings.adblock || siteAllowed(pageHost) || isInternal(details.url)) return cb({});
    before(details, (res) => {
      if (res && (res.cancel || res.redirectURL)) {
        settings.blockedTotal++;
        if (t) t.blocked++;
        saveSettings();
        pushState();
      }
      cb(res);
    });
  };
  const headers = blocker.onHeadersReceived;
  blocker.onHeadersReceived = (details, cb) => {
    const t = tabForRequest(details);
    const pageHost = hostOf(t ? t.view.webContents.getURL() : details.referrer);
    if (!settings.adblock || siteAllowed(pageHost)) return cb({});
    headers(details, cb);
  };
  const cosmetic = blocker.onInjectCosmeticFilters;
  blocker.onInjectCosmeticFilters = async (event, url, msg) => {
    const t = tabByWebContents(event.sender);
    const pageHost = hostOf(t ? t.view.webContents.getURL() : url);
    if (!settings.adblock || siteAllowed(pageHost)) return;
    return cosmetic(event, url, msg);
  };
  blocker.enableBlockingInSession(tabsSession);
  // Mise à jour des listes en arrière-plan (au plus une fois par jour).
  setTimeout(async () => {
    try {
      const age = fs.existsSync(cacheFile) ? Date.now() - fs.statSync(cacheFile).mtimeMs : Infinity;
      if (age < 86400e3) return;
      const { FiltersEngine } = require('@ghostery/adblocker');
      const fresh = await FiltersEngine.fromPrebuiltAdsAndTracking((u, o) => net.fetch(u, o));
      fs.writeFileSync(cacheFile, fresh.serialize());
    } catch { /* hors ligne : la liste embarquée reste utilisée */ }
  }, 60e3);
}

// ---------------------------------------------------------------- permissions
const PERMISSION_LABELS = {
  media: 'utiliser votre caméra ou votre micro',
  geolocation: 'connaître votre position',
  notifications: 'afficher des notifications',
  midi: 'accéder à vos appareils MIDI',
  midiSysex: 'accéder à vos appareils MIDI',
  'clipboard-read': 'lire le presse-papiers',
  'display-capture': 'capturer votre écran',
  hid: 'accéder à des périphériques',
  serial: 'accéder à des ports série',
  usb: 'accéder à des périphériques USB',
  'idle-detection': 'savoir quand vous êtes inactif',
  'storage-access': 'accéder à ses cookies sur d\'autres sites',
  'top-level-storage-access': 'accéder à ses cookies sur d\'autres sites',
};
const ALWAYS_ALLOWED = new Set(['fullscreen', 'clipboard-sanitized-write', 'pointerLock', 'keyboardLock',
  'speaker-selection', 'window-management', 'persistent-storage']);
function setupPermissions(ses) {
  const originHost = (wc, details) => hostOf((details && (details.requestingUrl || details.securityOrigin)) || (wc && wc.getURL()) || '');
  ses.setPermissionCheckHandler((wc, permission, origin) => {
    if (ALWAYS_ALLOWED.has(permission)) return true;
    if (isInternal(origin)) return true;
    const host = hostOf(origin);
    const saved = settings.permissions[host] && settings.permissions[host][permission];
    return saved === true;
  });
  ses.setPermissionRequestHandler(async (wc, permission, cb, details) => {
    if (ALWAYS_ALLOWED.has(permission) || (wc && isInternal(wc.getURL()))) return cb(true);
    const label = PERMISSION_LABELS[permission];
    if (!label) return cb(false);
    const host = originHost(wc, details) || 'Ce site';
    const saved = settings.permissions[host] && settings.permissions[host][permission];
    if (saved !== undefined) return cb(saved);
    let what = label;
    if (permission === 'media' && details && details.mediaTypes) {
      const v = details.mediaTypes.includes('video'); const a = details.mediaTypes.includes('audio');
      what = v && a ? 'utiliser votre caméra et votre micro' : v ? 'utiliser votre caméra' : 'utiliser votre micro';
    }
    const r = await dialog.showMessageBox(win, {
      type: 'question', buttons: ['Autoriser', 'Bloquer'], defaultId: 1, cancelId: 1,
      title: 'Autorisation', message: `${host} souhaite ${what}.`,
      checkboxLabel: 'Se souvenir de ce choix pour ce site', checkboxChecked: true,
    });
    const allow = r.response === 0;
    if (r.checkboxChecked) {
      settings.permissions[host] = { ...(settings.permissions[host] || {}), [permission]: allow };
      saveSettings();
    }
    cb(allow);
  });
}

// ---------------------------------------------------------------- protocole ruxen://
const MIME = {
  '.html': 'text/html; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.mjs': 'text/javascript; charset=utf-8',
  '.css': 'text/css; charset=utf-8', '.json': 'application/json', '.png': 'image/png', '.svg': 'image/svg+xml',
  '.jpg': 'image/jpeg', '.webp': 'image/webp', '.woff2': 'font/woff2', '.ttf': 'font/ttf', '.ico': 'image/x-icon',
};
const esc = (s) => String(s).replace(/[&<>"']/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;' }[c]));
function errorPage(u) {
  const code = Number(u.searchParams.get('code'));
  const target = u.searchParams.get('url') || '';
  const host = hostOf(target) || target;
  const reasons = {
    '-105': 'Le nom de domaine est introuvable. Vérifiez l\'adresse ou votre connexion.',
    '-106': 'Vous semblez hors ligne. Vérifiez votre connexion au réseau.',
    '-102': 'Le site a refusé la connexion.',
    '-118': 'Le site met trop de temps à répondre.',
    '-109': 'Le site est injoignable.',
    '-200': 'Le certificat de sécurité du site n\'est pas valide.',
    '-201': 'Le certificat de sécurité du site a expiré ou n\'est pas encore valide.',
    '-202': 'Le certificat de sécurité du site n\'est pas reconnu.',
  };
  const reason = reasons[String(code)] || (code <= -200 && code > -300
    ? 'La connexion à ce site n\'est pas sûre.' : 'La page n\'a pas pu être chargée.');
  return `<!doctype html><html lang="fr"><head><meta charset="utf-8"><title>Page inaccessible</title>
<style>:root{color-scheme:light dark;--bg:#f7f5f0;--ink:#14161f;--muted:#5e6070;--line:#e4e1d9}
@media (prefers-color-scheme:dark){:root{--bg:#17181f;--ink:#eceae4;--muted:#a3a3ad;--line:#2c2d36}}
body{margin:0;min-height:100vh;display:grid;place-items:center;background:var(--bg);color:var(--ink);font:15px/1.5 Inter,system-ui,sans-serif}
main{max-width:520px;padding:32px}img{width:56px;height:56px;opacity:.9}h1{font-size:24px;margin:18px 0 6px}
p{color:var(--muted);margin:0 0 6px}code{font-size:12px;color:var(--muted)}
button{margin-top:22px;border:0;border-radius:8px;padding:9px 18px;background:#1e6fd9;color:#fff;font:inherit;cursor:pointer}</style></head>
<body><main><img src="ruxen://assets/logo-128.png" alt=""><h1>${esc(host)} est inaccessible</h1><p>${esc(reason)}</p>
<code>${esc(u.searchParams.get('desc') || '')} (${code})</code><br>
<button onclick="location.replace(${esc(JSON.stringify(target))})">Réessayer</button></main></body></html>`;
}
function inside(base, file) {
  const rel = path.relative(base, file);
  return rel && !rel.startsWith('..') && !path.isAbsolute(rel);
}
function protocolHandler(forUi) {
  return async (req) => {
    const u = new URL(req.url);
    const host = u.hostname;
    const p = decodeURIComponent(u.pathname || '/');
    let base, file;
    if (host === 'erreur') return new Response(errorPage(u), { headers: { 'content-type': MIME['.html'] } });
    if (host === 'assets') { base = ASSETS_DIR; file = path.join(base, p); }
    else if (host === 'ui') {
      if (!forUi) return new Response('Interdit', { status: 403 });
      if (p.startsWith('/assets/')) { base = ASSETS_DIR; file = path.join(base, p.slice(8)); }
      else { base = UI_DIR; file = path.join(base, p === '/' ? 'index.html' : p); }
    } else if (INTERNAL_PAGES.includes(host)) {
      base = PAGES_DIR;
      file = path.join(base, p === '/' || p === '' ? host + '.html' : p);
    } else {
      return new Response('Page introuvable', { status: 404 });
    }
    if (!inside(base, file)) return new Response('Interdit', { status: 403 });
    try {
      const body = await fs.promises.readFile(file);
      return new Response(body, {
        headers: { 'content-type': MIME[path.extname(file).toLowerCase()] || 'application/octet-stream' },
      });
    } catch {
      return new Response('Page introuvable', { status: 404 });
    }
  };
}

// ---------------------------------------------------------------- IPC
// Appels autorisés : l'interface, et les pages internes ruxen:// (hors ruxen://ui).
function trusted(e) {
  if (ui && e.sender === ui) return 'ui';
  const url = (e.senderFrame && e.senderFrame.url) || '';
  if (/^ruxen:\/\//i.test(url) && hostOf(url) !== 'ui' && hostOf(url) !== 'erreur') return 'page';
  return null;
}
function handle(name, fn, pagesToo = false) {
  ipcMain.handle('ruxen:' + name, async (e, ...args) => {
    const who = trusted(e);
    if (!who || (who === 'page' && !pagesToo)) throw new Error('appel refusé');
    return fn(e, ...args);
  });
}
function senderTab(e) { return tabByWebContents(e.sender); }

function extensionsList() {
  if (!tabsSession) return [];
  return tabsSession.extensions.getAllExtensions().map((x) => {
    const icons = (x.manifest && x.manifest.icons) || {};
    const size = Object.keys(icons).map(Number).sort((a, b) => b - a)[0];
    let icon = '';
    if (size) {
      try { icon = nativeImage.createFromPath(path.join(x.path, icons[size])).resize({ width: 48 }).toDataURL(); } catch { /* sans icône */ }
    }
    return { id: x.id, name: x.name, version: x.version, icon, enabled: true, description: (x.manifest && x.manifest.description) || '' };
  });
}

function topSites() {
  const counts = new Map();
  for (const h of history) {
    const host = hostOf(h.url);
    if (!host) continue;
    const c = counts.get(host) || { n: 0, title: h.title, url: h.url, favicon: h.favicon || '' };
    c.n++;
    if (h.favicon) c.favicon = h.favicon;
    counts.set(host, c);
  }
  return [...counts.entries()].sort((a, b) => b[1].n - a[1].n).slice(0, 8)
    .map(([host, c]) => ({ title: c.title && c.title !== c.url ? c.title : host, url: 'https://' + host + '/', favicon: c.favicon }));
}

function suggest(text) {
  const q = String(text || '').trim().toLowerCase();
  if (!q) return [];
  const out = [];
  const seen = new Set();
  const match = (s) => (s || '').toLowerCase().includes(q);
  for (const t of tabs.values()) {
    const s = serializeTab(t);
    if (match(s.title) || match(s.url)) { out.push({ kind: 'tab', title: s.title, url: s.url, tabId: t.id, favicon: s.favicon }); seen.add(s.url); }
  }
  for (const b of bookmarks) {
    if ((match(b.title) || match(b.url)) && !seen.has(b.url)) { out.push({ kind: 'bookmark', title: b.title, url: b.url, favicon: b.favicon }); seen.add(b.url); }
  }
  const scored = new Map();
  for (let i = history.length - 1; i >= 0; i--) {
    const h = history[i];
    if (seen.has(h.url) || !(match(h.title) || match(h.url))) continue;
    const s = scored.get(h.url) || { kind: 'history', title: h.title, url: h.url, favicon: h.favicon || '', n: 0 };
    s.n++;
    scored.set(h.url, s);
  }
  out.push(...[...scored.values()].sort((a, b) => b.n - a.n).slice(0, 6).map(({ n, ...rest }) => rest));
  return out.slice(0, 10);
}

function registerIPC() {
  ipcMain.on('ruxen:bounds', (e, r) => {
    if (e.sender !== ui || !r) return;
    contentBounds = { x: +r.x || 0, y: +r.y || 0, width: +r.width || 0, height: +r.height || 0 };
    layout();
  });
  ipcMain.on('ruxen:overlay', (e, on) => { if (e.sender === ui) setOverlay(!!on); });

  handle('state', () => getState());
  handle('tabs.create', (_e, o = {}) => createTab({ url: o.url, active: o.active !== false, space: o.space, after: o.after ?? activeId }).id);
  handle('tabs.close', (_e, id) => dropTab(id ?? activeId, true));
  handle('tabs.activate', (_e, id) => activateTab(id));
  handle('tabs.move', (_e, id, index) => {
    const t = tabs.get(id);
    if (!t) return;
    const list = tabsOfSpace(t.space).filter((x) => x !== t);
    list.splice(Math.max(0, Math.min(index, list.length)), 0, t);
    const others = order.filter((x) => tabs.get(x).space !== t.space);
    order = [...others, ...list.map((x) => x.id)];
    pushState();
  });
  handle('tabs.pin', (_e, id, pinned) => {
    const t = tabs.get(id);
    if (!t) return;
    t.pinned = pinned === undefined ? !t.pinned : !!pinned;
    // Les onglets épinglés passent en tête de leur espace.
    const list = tabsOfSpace(t.space);
    const sorted = [...list.filter((x) => x.pinned), ...list.filter((x) => !x.pinned)];
    order = [...order.filter((x) => tabs.get(x).space !== t.space), ...sorted.map((x) => x.id)];
    pushState();
  });
  handle('tabs.mute', (_e, id, muted) => {
    const t = tabs.get(id);
    if (!t) return;
    const wc = t.view.webContents;
    wc.setAudioMuted(muted === undefined ? !wc.isAudioMuted() : !!muted);
    pushState();
  });
  handle('tabs.setSpace', (_e, id, spaceId) => {
    const t = tabs.get(id);
    if (!t || !spaces.some((s) => s.id === spaceId)) return;
    t.space = spaceId;
    if (id === activeId) activateTab(id); else pushState();
  });
  handle('tabs.duplicate', (_e, id) => {
    const t = tabs.get(id ?? activeId);
    if (!t) return null;
    return createTab({ url: t.errorUrl || t.view.webContents.getURL(), after: t.id, space: t.space }).id;
  });
  handle('tabs.reopenClosed', () => reopenClosed());

  handle('spaces.create', (_e, name, color) => {
    const id = 's' + Date.now().toString(36);
    spaces.push({ id, name: String(name || 'Espace').slice(0, 40), color: color || '#1e6fd9' });
    activateSpace(id);
    return id;
  });
  handle('spaces.rename', (_e, id, name, color) => {
    const s = spaces.find((x) => x.id === id);
    if (!s) return;
    if (name) s.name = String(name).slice(0, 40);
    if (color) s.color = color;
    pushState();
  });
  handle('spaces.remove', (_e, id) => {
    if (spaces.length < 2) return false;
    const i = spaces.findIndex((x) => x.id === id);
    if (i < 0) return false;
    spaces.splice(i, 1);
    const fallback = spaces[Math.max(0, i - 1)].id;
    for (const t of tabs.values()) if (t.space === id) t.space = fallback;
    activateSpace(fallback);
    return true;
  });
  handle('spaces.activate', (_e, id) => activateSpace(id));

  handle('nav.go', (e, input, id) => {
    const t = (id != null && tabs.get(id)) || senderTab(e) || activeTab();
    const url = resolveInput(input);
    if (!t) return createTab({ url }).id;
    if (isInternal(url) && trusted(e) === 'page' && !isInternal(t.view.webContents.getURL())) return null;
    t.errorUrl = null;
    t.view.webContents.loadURL(url).catch(() => {});
    if (t.id === activeId && !overlay) t.view.webContents.focus();
    return t.id;
  }, true);
  handle('nav.back', () => { const wc = activeWC(); if (wc && wc.navigationHistory.canGoBack()) wc.navigationHistory.goBack(); });
  handle('nav.forward', () => { const wc = activeWC(); if (wc && wc.navigationHistory.canGoForward()) wc.navigationHistory.goForward(); });
  handle('nav.reload', (_e, ignoreCache) => { const t = activeTab(); if (t) reloadTab(t, ignoreCache); });
  handle('nav.stop', () => { const wc = activeWC(); if (wc) wc.stop(); });
  handle('nav.home', () => { const wc = activeWC(); if (wc) wc.loadURL(resolveInput(settings.homepage)).catch(() => {}); });
  handle('nav.zoom', (_e, step) => { const t = activeTab(); if (t) zoomTab(t, Math.sign(Number(step) || 0)); });
  handle('nav.find', (_e, text, o = {}) => {
    const wc = activeWC();
    if (!wc) return;
    if (!text) { wc.stopFindInPage('clearSelection'); return; }
    wc.findInPage(String(text), { forward: o.forward !== false, findNext: !!o.findNext, matchCase: !!o.matchCase });
  });
  handle('nav.stopFind', () => { const wc = activeWC(); if (wc) wc.stopFindInPage('keepSelection'); });

  handle('suggest', (_e, text) => suggest(text));
  handle('split.toggle', (_e, otherId) => toggleSplit(otherId));
  handle('devtools', () => openDevTools());
  handle('print', () => { const wc = activeWC(); if (wc) wc.print({}); });
  handle('window.minimize', () => win.minimize());
  handle('window.maximize', () => { if (win.isMaximized()) win.unmaximize(); else win.maximize(); });
  handle('window.close', () => win.close());

  handle('adblock.get', () => {
    const t = activeTab();
    const host = t ? hostOf(t.view.webContents.getURL()) : '';
    return { enabled: settings.adblock, total: settings.blockedTotal, onTab: t ? t.blocked : 0, siteAllowed: siteAllowed(host), site: host, ready: !!blocker };
  }, true);
  handle('adblock.set', (_e, enabled) => {
    settings.adblock = !!enabled;
    saveSettings();
    const wc = activeWC();
    if (wc) wc.reload();
    pushState();
    return settings.adblock;
  }, true);
  handle('adblock.allowSite', (_e, allowed) => {
    const t = activeTab();
    const host = t ? hostOf(t.view.webContents.getURL()) : '';
    if (!host) return false;
    const set = new Set(settings.allowedSites);
    if (allowed) set.add(host); else { set.delete(host); for (const s of [...set]) if (host.endsWith('.' + s)) set.delete(s); }
    settings.allowedSites = [...set];
    saveSettings();
    t.view.webContents.reload();
    return siteAllowed(host);
  });

  handle('extensions.list', () => extensionsList(), true);
  handle('extensions.remove', async (_e, id) => {
    const { uninstallExtension } = require('electron-chrome-web-store');
    try { await uninstallExtension(id, { session: tabsSession }); } catch { tabsSession.extensions.removeExtension(id); }
    return extensionsList();
  }, true);
  handle('extensions.openStore', () => {
    createTab({ url: 'https://chromewebstore.google.com/category/extensions?hl=fr', after: activeId });
  }, true);

  handle('downloads.list', () => downloadsList(), true);
  handle('downloads.open', (_e, id) => { const d = downloadsList().find((x) => x.id === id); if (d && d.path) shell.openPath(d.path); }, true);
  handle('downloads.show', (_e, id) => { const d = downloadsList().find((x) => x.id === id); if (d && d.path) shell.showItemInFolder(d.path); }, true);
  handle('downloads.cancel', (_e, id) => { const d = liveDownloads.get(id); if (d) d.item.cancel(); }, true);

  handle('history.search', (_e, text) => {
    const q = String(text || '').trim().toLowerCase();
    const out = [];
    for (let i = history.length - 1; i >= 0 && out.length < 500; i--) {
      const h = history[i];
      if (!q || (h.title || '').toLowerCase().includes(q) || h.url.toLowerCase().includes(q)) out.push(h);
    }
    return out;
  }, true);
  handle('history.clear', () => { history = []; saveHistory(); return true; }, true);
  handle('history.remove', (_e, url) => { history = history.filter((h) => h.url !== url); saveHistory(); return true; }, true);

  handle('bookmarks.list', () => bookmarks, true);
  handle('bookmarks.toggle', () => toggleBookmark());
  handle('bookmarks.remove', (_e, id) => { bookmarks = bookmarks.filter((b) => b.id !== id); saveBookmarks(); pushState(); return bookmarks; }, true);

  handle('settings.get', () => {
    const { permissions, blockedTotal, ...rest } = settings;
    return { ...rest, downloadDir: settings.downloadDir || downloadsDir(), engines: Object.keys(SEARCH) };
  }, true);
  handle('settings.set', (_e, key, value) => {
    const allowed = ['searchEngine', 'homepage', 'theme', 'adblock', 'restoreSession', 'downloadDir', 'askDownload', 'railCollapsed', 'allowedSites'];
    if (!allowed.includes(key)) throw new Error('réglage inconnu : ' + key);
    if (key === 'searchEngine' && !SEARCH[value]) throw new Error('moteur inconnu');
    if (key === 'theme' && !['auto', 'clair', 'sombre'].includes(value)) throw new Error('thème inconnu');
    if (key === 'allowedSites' && !Array.isArray(value)) throw new Error('liste attendue');
    settings[key] = value;
    saveSettings();
    if (key === 'theme') applyTheme();
    pushState();
    return true;
  }, true);
  handle('openInternal', (_e, page) => {
    if (!INTERNAL_PAGES.includes(page)) throw new Error('page inconnue');
    return openInternal(page);
  });

  handle('page.topSites', () => topSites(), true);
  handle('page.clearData', async (_e, what = []) => {
    const list = Array.isArray(what) ? what : [what];
    if (list.includes('cache')) await tabsSession.clearCache();
    if (list.includes('cookies')) await tabsSession.clearStorageData({ storages: ['cookies', 'localstorage', 'indexdb', 'serviceworkers', 'cachestorage', 'websql', 'filesystem'] });
    if (list.includes('history')) { history = []; saveHistory(); }
    return true;
  }, true);
  handle('page.about', () => ({
    name: 'Navigateur Ruxen', version: app.getVersion(),
    chromium: process.versions.chrome, electron: process.versions.electron, node: process.versions.node,
  }), true);
}

function activateSpace(id) {
  if (!spaces.some((s) => s.id === id)) return;
  activeSpace = id;
  split = null;
  const remembered = tabs.get(lastActiveInSpace[id]);
  const list = tabsOfSpace(id);
  const target = remembered && remembered.space === id ? remembered : list[list.length - 1];
  if (target) activateTab(target.id);
  else createTab({ space: id });
}

function applyTheme() {
  nativeTheme.themeSource = settings.theme === 'sombre' ? 'dark' : settings.theme === 'clair' ? 'light' : 'system';
}

// ---------------------------------------------------------------- démarrage
function cleanUserAgent(ua) {
  return ua.replace(/\s(ruxen-navigateur|Navigateur Ruxen)\/[^\s]+/gi, '').replace(/\sElectron\/[^\s]+/, '');
}

function urlsFromArgv(argv) {
  return argv.slice(1).filter((a) => !a.startsWith('-') && a !== '.' && !a.endsWith('main.js') && /^(https?:|file:|ruxen:|[\w.-]+\.[a-z]{2,})/i.test(a));
}

async function start() {
  applyTheme();
  app.userAgentFallback = cleanUserAgent(app.userAgentFallback);

  tabsSession = session.fromPartition(PARTITION);
  tabsSession.setUserAgent(cleanUserAgent(tabsSession.getUserAgent()));
  tabsSession.protocol.handle('ruxen', protocolHandler(false));
  session.defaultSession.protocol.handle('ruxen', protocolHandler(true));
  try { tabsSession.setSpellCheckerLanguages(['fr', 'en-US']); } catch { /* dictionnaires absents */ }
  tabsSession.on('will-download', onWillDownload);
  setupPermissions(tabsSession);

  registerIPC();

  win = new BrowserWindow({
    width: 1280, height: 820, minWidth: 640, minHeight: 420,
    frame: false,
    show: false,
    title: 'Navigateur Ruxen',
    icon: path.join(ASSETS_DIR, 'logo-256.png'),
    backgroundColor: nativeTheme.shouldUseDarkColors ? '#17181f' : '#f7f5f0',
    webPreferences: {
      preload: path.join(__dirname, 'preload-ui.js'),
      contextIsolation: true,
      sandbox: false,
      nodeIntegration: false,
      spellcheck: false,
    },
  });
  ui = win.webContents;
  ui.setVisualZoomLevelLimits(1, 1);
  ui.on('before-input-event', (e, input) => {
    if ((input.control || input.meta) && ['=', '+', '-', '0'].includes(input.key)) {
      // Le zoom s'applique à la page, pas à l'interface.
      const t = activeTab();
      if (t && input.type === 'keyDown') zoomTab(t, input.key === '0' ? 0 : input.key === '-' ? -1 : 1);
      e.preventDefault();
      return;
    }
    handleShortcut(e, input);
  });
  ui.on('zoom-changed', () => ui.setZoomFactor(1));
  ui.setWindowOpenHandler(({ url }) => { createTab({ url, after: activeId }); return { action: 'deny' }; });
  ui.on('will-navigate', (e) => e.preventDefault());

  const ChromeExtensionsModule = require('electron-chrome-extensions');
  const { ElectronChromeExtensions } = ChromeExtensionsModule;
  extensions = new ElectronChromeExtensions({
    session: tabsSession,
    createTab: async (details) => {
      const t = createTab({ url: details.url || NEW_TAB, active: details.active !== false, after: activeId });
      return [t.view.webContents, win];
    },
    selectTab: (wc) => { const t = tabByWebContents(wc); if (t) activateTab(t.id); },
    removeTab: (wc) => { const t = tabByWebContents(wc); if (t) dropTab(t.id, true); },
    createWindow: async (details) => {
      const urls = [].concat(details.url || NEW_TAB);
      urls.forEach((u) => createTab({ url: u, after: activeId }));
      return win;
    },
    removeWindow: () => {},
  });
  ElectronChromeExtensions.handleCRXProtocol(session.defaultSession);
  extensions.on('browser-action-popup-created', () => {});
  extensions.on('url-overrides-updated', () => {});

  const { installChromeWebStore } = require('electron-chrome-web-store');
  try {
    await installChromeWebStore({ session: tabsSession, autoUpdate: true });
  } catch (e) { console.error('Chrome Web Store :', e.message); }

  setupAdblock();

  win.on('maximize', pushState);
  win.on('unmaximize', pushState);
  win.on('enter-full-screen', () => { layout(); pushState(); });
  win.on('leave-full-screen', () => { layout(); pushState(); });
  win.on('focus', () => { const wc = activeWC(); if (wc && !overlay) wc.focus(); });
  nativeTheme.on('updated', () => {
    win.setBackgroundColor(nativeTheme.shouldUseDarkColors ? '#17181f' : '#f7f5f0');
    pushState();
  });
  win.on('close', () => { saveSession(); for (const n of pendingWrites.keys()) writeJSON(n, ({ 'settings.json': settings, 'history.json': history, 'bookmarks.json': bookmarks, 'downloads.json': downloadsDone })[n] || readJSON(n, null), true); writeJSON('session.json', currentSessionData(), true); });
  win.once('ready-to-show', () => win.show());

  await ui.loadURL('ruxen://ui/index.html');

  // Restauration de la session précédente.
  const startUrls = urlsFromArgv(process.argv);
  const saved = settings.restoreSession ? readJSON('session.json', null) : null;
  if (saved && Array.isArray(saved.tabs) && saved.tabs.length) {
    if (Array.isArray(saved.spaces) && saved.spaces.length) spaces = saved.spaces;
    activeSpace = spaces.some((s) => s.id === saved.activeSpace) ? saved.activeSpace : spaces[0].id;
    let toActivate = null;
    for (const s of saved.tabs) {
      const t = createTab({ url: s.url, title: s.title, pinned: s.pinned, space: s.space, active: false });
      if (s.active) toActivate = t.id;
    }
    activateTab(toActivate || order[order.length - 1]);
  }
  startUrls.forEach((u) => createTab({ url: u }));
  if (!tabs.size) createTab({});
  pushState();
}

function currentSessionData() {
  return {
    spaces, activeSpace,
    tabs: order.map((id) => tabs.get(id)).filter(Boolean).map((t) => ({
      url: t.errorUrl || (t.view.webContents.isDestroyed() ? t.url : t.view.webContents.getURL()) || t.url,
      title: t.title, pinned: t.pinned, space: t.space, active: t.id === activeId,
    })),
  };
}

app.on('second-instance', (_e, argv) => {
  if (!win) return;
  const urls = urlsFromArgv(argv);
  if (urls.length) urls.forEach((u) => createTab({ url: u }));
  else createTab({});
  if (win.isMinimized()) win.restore();
  win.focus();
});
app.on('window-all-closed', () => app.quit());
process.on('unhandledRejection', (e) => console.error('promesse rejetée :', e && e.stack || e));
app.whenReady().then(start).catch((e) => { console.error(e); app.quit(); });
