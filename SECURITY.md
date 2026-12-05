# Sécurité

Ruxen est en développement : n'utilisez pas encore ses images pour des données sensibles.

## Signaler une faille

Ne publiez pas de faille de sécurité dans une *issue* publique. Utilisez le bouton **« Report a vulnerability »** de l'onglet **Security** du dépôt GitHub (signalement privé). Indiquez la version, les étapes pour reproduire et l'impact.

Nous répondons dès que possible et vous créditons dans les notes de version si vous le souhaitez.

## Clés de signature

Les paquets `.rpk` et les mises à jour sont signés. La clé privée n'est **jamais** dans ce dépôt : chaque construction locale crée sa propre clé de développement dans `build/signing/`. Les images contiennent uniquement la clé publique correspondante.
