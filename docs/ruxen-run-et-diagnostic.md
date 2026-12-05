# Lancement surveillé et diagnostic

Interface du dock/lanceur : `/usr/bin/ruxen-run PROGRAMME [ARGUMENT...]`.
`PROGRAMME` est transmis à `execvp` (chemin absolu conseillé), les arguments sans shell.
Le processus hérite de l'environnement et du répertoire courant ; aucune variable spéciale n'est requise.
Code retour : code de l'application, `128 + signal` si signal, `125` si échec interne,
`126` ou `127` si l'exécutable ne peut pas être lancé.
Un code non nul crée un JSON privé dans `/data/log/crash/`, puis ouvre
`ruxen-diagnostic` si la session GTK est disponible. Le rapport contient
programme, code, signal, heure, version OS, noyau, mémoire, stderr et journaux
d'erreurs. La capture stderr est temporaire dans `/tmp`.

L'appel depuis le dock et le lanceur doit être intégré par le développeur de
l'interface dans ses fichiers en cours de modification. Le wrapper est prêt,
mais ces appels ne sont pas encore branchés. Un `core_pattern` n'est pas
configuré : les signaux sont détectés pour les programmes lancés par le wrapper.

`/usr/bin/ruxen-crash-outbox queue /data/log/crash/NOM.json` est une interface
locale de préparation. Elle refuse sans `/data/system/crash-report-consent`
contenant exactement `yes`. Aucun expéditeur ni endpoint n'est implémenté :
aucun rapport ne part sur le réseau.
