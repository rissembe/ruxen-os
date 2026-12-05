# Intelligence artificielle et Machines virtuelles dans Ruxen OS

Ce document décrit l’architecture, l’utilisation et l’assemblage des composants d’**intelligence artificielle** (Assistant Ruxen, page Paramètres, moteur d’IA locale optionnel) et de **machines virtuelles** dans Ruxen OS.

Conformément au principe de légèreté de Ruxen OS (système installé ≤ 3 Go), seules les interfaces natives légères (`ruxen-assistant`, `ruxen-vms` et la page Paramètres) font partie de l’image de base. Les moteurs lourds (`llama.cpp` et QEMU + firmwares UEFI) sont fournis sous forme de **paquets `.rpk` optionnels** installés depuis la Boutique.

---

## 1. Assistant Ruxen (`ruxen-assistant`)

### Modes d’ouverture et intégration
- **Grande fenêtre** : `ruxen-assistant` (depuis le lanceur ou le dock), avec historique latéral des conversations.
- **Panneau flottant rapide** : `ruxen-assistant --panel` (raccourci clavier **Super+Espace**). Une nouvelle pression sur Super+Espace masque le panneau ; la touche Échap le ferme ; un bouton dans l’en-tête permet de basculer en grande fenêtre.
- **Depuis Fichiers (clic droit « Demander à l’assistant »)** : `ruxen-assistant --file <chemin>` ouvre l’assistant avec le fichier joint (texte, code, PDF extrait nativement via `poppler-glib`, ou image PNG/JPEG/WebP encodée en base64).
- **Depuis le Terminal ou un script** :
  - `ruxen-assistant --ask "Résume les différences entre TCP et UDP"`
  - `ruxen-assistant --error "<message d’erreur>"`

### Fournisseurs et confidentialité
- **IA locale** : communique uniquement avec `http://127.0.0.1:11434/v1/chat/completions` (compatible avec le moteur natif `llama-server` comme avec Ollama). Aucune donnée ne quitte l’ordinateur.
- **Services en ligne** : OpenAI, Anthropic (Claude), Mistral AI, Google Gemini et serveur compatible OpenAI personnalisé.
  - Les réponses arrivent en flux continu (streaming SSE via `libcurl` dans un fil de travail dédié, sans jamais bloquer l’interface GTK).
  - Les clés personnelles sont saisies dans **Paramètres → Intelligence artificielle**, enregistrées en mode **`0600`** dans `~/.config/ruxen/ai/<fournisseur>.key`, effacées de la mémoire après usage (`explicit_bzero`) et **jamais journalisées ni passées dans les arguments de ligne de commande**.
  - Un bandeau permanent rappelle si la discussion est locale (« Vos conversations restent sur cet ordinateur ») ou transmise à un fournisseur en ligne.
- **Historique** : enregistré localement en JSON dans `~/.local/share/ruxen/assistant/` (droits `0600`).

### Actions système sûres
- **Expliquer une erreur du terminal**, **Résumer un document**, **Rédiger un texte**, **Proposer une commande**.
- Chaque bloc de code possède un bouton **« Copier »**.
- Les blocs shell (`sh`, `bash`, `zsh`, `shell`) affichent un bouton **« Exécuter dans le Terminal »** qui ouvre toujours une boîte de confirmation montrant la commande exacte avant d’ouvrir le terminal : l’assistant n’exécute jamais rien de lui-même.

---

## 2. IA locale optionnelle (`userland/ai/`)

### Paquet Boutique `ruxen-ai-local.rpk`
Le script `userland/ai/build.sh` compile `llama-server` (projet `llama.cpp`, cible portable `aarch64`) dans Docker et produit :
- `build/ai/ruxen-ai-local.rpk` (format `rpk-1`, relocalisable dans `/` ou `/data/apps/rpk`) ;
- `build/ai/ruxen-ai-local.manifest`, `.sha256` et `.sig` (si la clé locale existe).

Il embarque :
- `llama-server` (enveloppe relocalisable + binaire dans `/usr/lib/ruxen-ai/`) ;
- `ruxen-ai-service` : lance `llama-server` à la demande sur `http://127.0.0.1:11434`, surveille l’activité (`ruxen-ai-service touch`) et arrête automatiquement le serveur après **10 minutes d’inactivité** pour libérer la RAM ;
- `ruxen-ai-model` : utilitaire CLI (`list`, `download <id>`, `remove <id>`, `disk-usage`) avec reprise (`curl -C -`) et vérification SHA-256 ;
- `models.json` (`/usr/share/ruxen/ai/models.json`) : catalogue de 5 modèles libres quantifiés Q4_K_M (Qwen 2.5 0.5B / 1.5B, Llama 3.2 1B / 3B, Mistral 7B v0.3) indiquant taille, RAM minimale et licence.

Les modèles téléchargés sont stockés dans `~/.local/share/ruxen/ai/models/`.

### Environnement développeurs IA (Python, pip, Ollama, PyTorch)

#### Python 3, `venv` et `pip`
Dans le terminal Ruxen :
```sh
python3 -m venv ~/venv-ia
. ~/venv-ia/bin/activate
pip install --upgrade pip
pip install openai anthropic mistralai requests
```
*(Nécessite `python3-venv` et `python3-pip` dans l’image ou dans le paquet optionnel `ruxen-dev`, signalé dans les besoins d’intégration.)*

#### Installer PyTorch ou Ollama via la couche applicative isolée (`apt` / `ruxen-compat`)
La couche isolée se trouve dans `/data/compat/debian`. Les commandes suivantes s’exécutent en utilisateur normal (jamais en root natif) :

1. **Initialiser la couche (une seule fois)** :
   ```sh
   ruxen-compat init
   apt update
   ```
2. **PyTorch (CPU ARM64) dans un environnement virtuel Python** :
   ```sh
   apt install python3 python3-venv python3-pip
   ruxen-compat shell
   python3 -m venv ~/venv-torch
   . ~/venv-torch/bin/activate
   pip install torch torchvision --index-url https://download.pytorch.org/whl/cpu
   python3 -c "import torch; print(torch.__version__)"
   ```
3. **Ollama (serveur compatible avec l’Assistant Ruxen)** :
   ```sh
   apt install curl ca-certificates zstd
   ruxen-compat shell
   curl -fsSL https://ollama.com/install.sh | sh
   # Dans un onglet du terminal (pas de service systemd dans ruxen-compat) :
   ollama serve
   ```
   Dans un second onglet :
   ```sh
   ruxen-compat run ollama pull llama3.2:1b
   ```
   Ollama écoute par défaut sur `http://127.0.0.1:11434` : l’**Assistant Ruxen** (fournisseur « IA locale ») le détecte et l’utilise directement, sans configuration supplémentaire.

---

## 3. Machines virtuelles (`ruxen-vms` et `userland/vms/`)

### Stockage et modèles
Chaque machine vit dans son propre dossier sous `~/Machines virtuelles/<nom>/` :
- `config.json` : nom, modèle d’OS, architecture (`aarch64` ou `x86_64`), mémoire vive, processeurs, taille disque, ISO, réseau, dossier partagé ;
- `disk.qcow2` : disque virtuel à allocation dynamique (ne consomme sur le disque que l’espace réellement écrit) ;
- `efi-vars.fd` : copie locale des variables UEFI ;
- `preview.png` : capture miniature de la dernière session affichée sur la carte.

Modèles proposés dans l’assistant « Nouvelle machine » : **Ruxen OS**, **Debian**, **Ubuntu**, **Fedora**, **Windows 11 ARM**, **Autre système** (ARM 64 bits natif ou PC x86_64 émulé).

### Choix de l’affichage intégré : VNC (RFB 3.8) vs SPICE
**VNC (RFB 3.8)** a été retenu pour la légèreté :
- **VNC** : nativement géré par `qemu-system-*` (`-vnc 127.0.0.1:<N>`), zéro bibliothèque cliente externe grâce au client RFB 3.8 natif intégré directement dans `ruxen-vms.c` (~220 lignes de C sur GTK3/Cairo/GIO), avec mise à l’échelle, clavier/souris et **partage du presse-papiers** (`ClientCutText` / `ServerCutText`). Surcoût dans l’image de base : **0 Mo**.
- **SPICE** : exigerait `libspice-client-gtk-3.0-5` et ses dépendances (GStreamer/Opus/SASL/LZ4…), soit ~12 à 18 Mo de bibliothèques supplémentaires.

### Accélération matérielle, réseau, partage et instantanés
- **Virtualisation matérielle** : activée automatiquement (`-accel kvm -cpu host`) lorsque `/dev/kvm` est accessible en lecture/écriture et que la machine est `aarch64`. Sinon, QEMU bascule en émulation logicielle et l’interface affiche un bandeau clair : *« Plus lent : la virtualisation matérielle n’est pas disponible »*.
- **Réseau** : mode utilisateur QEMU (`-netdev user`, SLIRP), qui partage la connexion Internet de l’hôte **sans aucun privilège administrateur** ni pont réseau. Aucun verbe `ruxen-admin` n’est indispensable pour l’usage courant.
- **Dossier partagé** : VirtIO-9p (`-virtfs …,mount_tag=ruxen-share`). Dans un invité Linux :
  ```sh
  sudo mkdir -p /mnt/partage
  sudo mount -t 9p -o trans=virtio ruxen-share /mnt/partage
  ```
- **Contrôles et instantanés** : arrêt propre ACPI (`system_powerdown`), pause/reprise (`stop`/`cont`) et instantanés à chaud (`savevm`/`loadvm`/`delvm`) via QMP sur socket Unix privé (`qmp.sock`), et instantanés à froid via `qemu-img snapshot` asynchrone.

### Paquet Boutique `ruxen-vms.rpk`
Le script `userland/vms/build.sh` assemble `build/vms/ruxen-vms.rpk` (QEMU `aarch64` + `x86_64` + `qemu-img` + firmwares UEFI `AAVMF`/`QEMU_EFI` et `OVMF` + bibliothèques privées + enveloppes relocalisables compatibles `/data/apps/rpk`).
