# Points de contrat à compléter côté moteur

L’interface n’invente aucun appel IPC. Tous les appels utilisés existent dans les deux preloads.

- **Dossier des téléchargements** : `settings.get()` n’a pas de schéma documenté pour le chemin du dossier. Documenter une propriété, ou ajouter une API dédiée dans les preloads. Pour l’instant, la page affiche explicitement que le chemin n’est pas fourni.
- **Identifiants des moteurs de recherche** : les clés de réglages sont fixées, mais les valeurs de `searchEngine` ne le sont pas. L’interface envoie `duckduckgo`, `qwant`, `startpage`, `brave`, `google`. À valider dans le moteur ; aucun nom de méthode supplémentaire n’est utilisé.
- **Fenêtres des extensions** : `<browser-action-list>` est intégré tel quel. Le preload ne fournit pas d’événement d’ouverture/fermeture de ses fenêtres. Le composant ou le moteur doit gérer leur premier plan, ou fournir un signal pour `setOverlay`. Les menus, panneaux, suggestions et palettes propres à Ruxen le font déjà.
- **Images** : les chemins demandés `../assets/logo-64.png`, `../assets/logo-128.png` et `ruxen://assets/logo-128.png` sont utilisés. Seul `assets/logo-source.png` était présent lors de la livraison. Générer les deux tailles côté assets/build ; l’interface présente un symbole local de secours en attendant.
- **Annuler un téléchargement depuis une page interne** : absent de `ruxenPage.downloads`, donc seule la fenêtre propose cette action avec `ruxen.downloads.cancel`. La page interne offre ouvrir / afficher dans le dossier conformément à son contrat.
- **Ctrl+L depuis le contenu web** : `onCommand` transmet uniquement `command` pour Ctrl+K et Ctrl+L. Ajouter une commande distincte pour focaliser l’adresse depuis les pages ; l’interface ne peut pas retrouver la combinaison d’origine avec le signal actuel.
