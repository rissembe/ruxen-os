# Navigateur Ruxen

Navigateur propre à Ruxen OS. Le moteur de rendu est celui de Chromium, embarqué
par Electron ; **toute l'interface est à nous** (onglets, barre, icônes, pages
internes). Aucune interface ni icône de Chrome n'est reprise.

- Moteur, onglets, extensions Chrome, bloqueur, téléchargements : `main.js`.
- Interface de la fenêtre : `ui/` ; pages internes `ruxen://…` : `ui/pages/`.
- Contrat entre les deux : `preload-ui.js` (fenêtre) et `preload-pages.js`
  (pages internes). Ne changer un nom qu'en mettant à jour les deux côtés.

## Concept

Une seule surface, sans cadre plaqué : la fenêtre est sans bordure système et
c'est le compositeur (picom) qui arrondit ses coins.

```
┌───────────── rail (248 px, repliable à 56) ─┬──── barre (46 px) ─────────────────────┐
│ logo  · Espaces (pastilles de couleur)     │ ←  →  ⟳  [ barre de commande ]  ☆ ⧉ 🛡 ⋯ │ – □ ×
│ + Nouvel onglet                             ├────────────────────────────────────────┤
│ onglets épinglés (grille de favicons)       │                                        │
│ onglets verticaux de l'espace actif         │      contenu web (zone transparente     │
│   (glisser pour réordonner)                 │      côté interface, bords à bords)     │
│ …                                           │                                        │
│ extensions · téléchargements · historique   │                                        │
│ favoris · bloqueur · paramètres             │                                        │
└─────────────────────────────────────────────┴────────────────────────────────────────┘
```

- **Espaces** : groupes d'onglets nommés et colorés (Perso, Travail…). Le rail
  affiche les onglets de l'espace actif.
- **Barre de commande** (Ctrl+L / Ctrl+K) : adresse, recherche, onglets ouverts,
  historique, favoris et commandes (« Outils de développement », « Diviser
  l'écran », « Bloqueur »…).
- **Écran partagé** : deux onglets côte à côte (Ctrl+Maj+S).
- Boutons de fenêtre identiques à ceux de Ruxen : 40×30 px, rayon 6 px, traits
  de 1,5 px, fermeture rouge #e0392b au survol.
- Palette Ruxen : encre #14161f, surfaces #f7f5f0 / #fbfaf7 / #efece5, bordures
  #e4e1d9, ambre #e39b2d ; couleurs du logo (vert #3fb34a, bleu #1e6fd9) pour
  l'identité du navigateur. Thèmes clair, sombre, automatique. Police Inter.

## Construction

`userland/desktop/Dockerfile` installe les modules npm (Linux arm64), prépare
la liste du bloqueur (hors ligne) et installe le tout dans
`/usr/lib/ruxen-navigateur` ; lanceur `/usr/bin/ruxen-navigateur`.
