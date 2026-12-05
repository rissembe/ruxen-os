// Prépare hors ligne le moteur du bloqueur (listes publicités + pisteurs de
// Ghostery), sérialisé dans adblock-engine.bin. Exécuté une fois à la
// construction (Dockerfile) ; le navigateur met ensuite la liste à jour
// lui-même au plus une fois par jour.
'use strict';
const fs = require('fs');
const path = require('path');
const { FiltersEngine } = require('@ghostery/adblocker');

(async () => {
  const engine = await FiltersEngine.fromPrebuiltAdsAndTracking(fetch);
  const out = path.join(__dirname, 'adblock-engine.bin');
  fs.writeFileSync(out, engine.serialize());
  console.log('bloqueur :', out, fs.statSync(out).size, 'octets');
})().catch((e) => { console.error(e); process.exit(1); });
