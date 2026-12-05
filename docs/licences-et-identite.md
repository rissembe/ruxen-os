# Identité, contributions et licences Ruxen

Orientation exprimée par Russel le 20 novembre 2026 : conserver une identité Ruxen distincte, permettre des contributions choisies et protéger les composants propres quand leurs dépendances le permettent. Cette orientation remplace l'ancienne supposition « toute la version Linux doit être ouverte » du plan.

Le noyau Linux reste GPL-2.0-only avec l'exception des appels système. Distribuer le noyau et d'autres composants GPL impose de respecter leurs licences et de fournir le code source correspondant selon leurs modalités. Cela n'impose pas de publier la distribution ni tout son code sur GitHub. Les destinataires des composants GPL conservent leurs droits de copie, de modification et de redistribution ; une protection technique ne peut pas servir à leur retirer ces droits.

Les applications indépendantes de Ruxen peuvent avoir une licence distincte, à choisir en tenant compte des bibliothèques utilisées. Les composants propres ne doivent pas être déclarés automatiquement sous GPL ni automatiquement propriétaires sans inventaire des dépendances. Le nom, les logos et les éléments visuels doivent être traités séparément des licences du code. Une distribution de binaires ne peut pas être rendue impossible à copier ou à analyser.

Les signatures .rpk servent à authentifier les paquets et à refuser les altérations ; elles ne sont pas une protection contre la reproduction. La clé privée de développement reste dans build/signing (non distribuée). Les images ne contiennent que la clé publique. Un canal de production et une politique de contributions restent à définir avant publication.

Sources officielles :
- https://www.kernel.org/doc/html/latest/process/license-rules.html
- https://www.gnu.org/licenses/gpl-faq.html#GPLRequireSourcePostedPublic
- https://www.gnu.org/licenses/gpl-faq.html#MereAggregation

## Décision du 1er décembre 2026

Russel a choisi la **GPL-3.0-or-later** pour le code de Ruxen, publié sur https://github.com/rissembe/ruxen-os. Le nom « Ruxen », le logo et l'identité visuelle restent réservés (`TRADEMARKS.md`). Les contributions sont acceptées sous la même licence, avec la signature DCO (`git commit -s`), voir `CONTRIBUTING.md`.

## Logo et couleurs (1er décembre 2026)

Logo officiel : la tête de félin bleu-violet (`userland/desktop/assets/logo-felin-source.png`, variantes produites par `scripts/gen-logo.sh`). Russel garde l'**accent ambre `#e39b2d`** pour l'interface : le félin bleu-violet ressort sur l'encre et l'ambre, sans changer la palette du système.
