# Sécurité

Ruxen est en développement : n'utilisez pas encore ses images pour des données sensibles.

## Signaler une faille

Ne publiez pas de faille de sécurité dans une *issue* publique. Utilisez le bouton **« Report a vulnerability »** de l'onglet **Security** du dépôt GitHub (signalement privé). Indiquez la version, les étapes pour reproduire et l'impact.

Nous répondons dès que possible et vous créditons dans les notes de version si vous le souhaitez.

## Clés de signature

Les paquets `.rpk` et les mises à jour sont signés. La clé privée n'est **jamais** dans ce dépôt : chaque construction locale crée sa propre clé de développement dans `build/signing/`. Les images contiennent uniquement la clé publique correspondante.

---

## 🇬🇧 English version

# Security

Ruxen is in development: do not use its images for sensitive data yet.

## Reporting a vulnerability

Do not publish a security flaw in a public issue. Use the **"Report a vulnerability"** button in the repository's **Security** tab (private report). Include the version, steps to reproduce and the impact.

We answer as soon as possible and credit you in the release notes if you wish.

## Signing keys

`.rpk` packages and updates are signed. The private key is **never** in this repository: each local build creates its own development key in `build/signing/`. Images only contain the matching public key.
