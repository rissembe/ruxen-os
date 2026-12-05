# --- Navigateur Ruxen (Electron, interface Ruxen) ---
FROM node:22-bookworm AS navigateur
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends python3-pil ca-certificates && rm -rf /var/lib/apt/lists/*
COPY userland/browser/package.json userland/browser/package-lock.json /nav/
RUN cd /nav && npm ci --no-audit --no-fund && node node_modules/electron/install.js && test -x node_modules/electron/dist/electron && \
    mkdir -p /out/nav && cp -a node_modules/electron/dist/. /out/nav/ && \
    npm prune --omit=dev --no-audit --no-fund
# --- police des titres Ruxen (Manrope, licence OFL, dépôt Google Fonts) ---
RUN mkdir -p /out/fonts && curl -fsSL -o "/out/fonts/Manrope[wght].ttf" \
      "https://github.com/google/fonts/raw/main/ofl/manrope/Manrope%5Bwght%5D.ttf" && \
    curl -fsSL -o /out/fonts/OFL-Manrope.txt "https://github.com/google/fonts/raw/main/ofl/manrope/OFL.txt" && \
    test "$(head -c 4 "/out/fonts/Manrope[wght].ttf" | od -An -tx1 | tr -d ' ')" = 00010000
COPY userland/browser/prepare-adblock.js /nav/
RUN cd /nav && node prepare-adblock.js
COPY userland/browser/main.js userland/browser/preload-ui.js userland/browser/preload-pages.js /nav/
COPY userland/browser/ui /nav/ui
COPY userland/browser/assets/logo-source.png /src/logo-source.png
COPY scripts/gen-browser-logo.py /src/
RUN python3 /src/gen-browser-logo.py /src/logo-source.png /nav/assets && \
    app=/out/nav/resources/app && mkdir -p $app && \
    cp -a /nav/package.json /nav/main.js /nav/preload-ui.js /nav/preload-pages.js /nav/adblock-engine.bin /nav/ui /nav/assets /nav/node_modules $app/ && \
    rm -f $app/ui/NOTES.md $app/ui/BESOINS.md /out/nav/resources/default_app.asar && \
    rm -rf $app/node_modules/electron $app/node_modules/@types && \
    mv /out/nav/electron /out/nav/ruxen-navigateur && \
    for s in 512 256 128 64 48 32; do install -Dm644 /nav/assets/logo-$s.png /out/icons/hicolor/${s}x${s}/apps/ruxen-navigateur.png; done
# --- racine Debian de la couche de compatibilité apt ---
FROM debian:bookworm AS compat
RUN apt-get update && apt-get install -y --no-install-recommends debootstrap zstd ca-certificates && rm -rf /var/lib/apt/lists/*
COPY userland/compat/build-rootfs.sh /src/build-rootfs.sh
RUN sh /src/build-rootfs.sh /out
# --- fin ---
FROM debian:bookworm AS runtime
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends \
    xserver-xorg-core xserver-xorg-video-fbdev xserver-xorg-input-libinput xauth x11-utils x11-xserver-utils \
    gdisk dosfstools e2fsprogs openbox libgtk-3-0 libvte-2.91-0 adwaita-icon-theme librsvg2-common picom fonts-dejavu-core fonts-liberation \
    dbus dbus-x11 udev kmod pciutils usbutils ca-certificates curl iw wpasupplicant wireless-regdb efibootmgr sudo bash \
    vlc ffmpeg gstreamer1.0-plugins-base gstreamer1.0-plugins-good gstreamer1.0-plugins-bad gstreamer1.0-libav gstreamer1.0-gtk3 libreoffice-writer libreoffice-calc libreoffice-impress libreoffice-gtk3 libreoffice-style-colibre qt5-gtk-platformtheme fonts-inter evince \
    xdg-utils shared-mime-info alsa-utils util-linux procps zstd openssl jq \
    libwebkit2gtk-4.1-0 libgmime-3.0-0 flatpak bubblewrap i3lock libpam-modules libpam-runtime && rm -rf /var/lib/apt/lists/*
# --- curseur/affichage ---
# --- Réseau : Wi-Fi, VPN, Tor, Bluetooth, pare-feu ---
RUN apt-get update && apt-get install -y --no-install-recommends rfkill udhcpc wireguard-tools openvpn tor bluez nftables hostapd && \
    sed -i 's|^Exec=/bin/false$|Exec=/usr/libexec/bluetooth/bluetoothd|' /usr/share/dbus-1/system-services/org.bluez.service && \
    test -x /usr/libexec/bluetooth/bluetoothd && grep -qx 'Exec=/usr/libexec/bluetooth/bluetoothd' /usr/share/dbus-1/system-services/org.bluez.service && rm -rf /var/lib/apt/lists/*
# Micrologiciels Wi-Fi/Bluetooth ciblés (~24 Mo) ; firmware-misc-nonfree exclu (plusieurs centaines de Mo).
RUN sed -i 's/^Components: main$/Components: main non-free-firmware/' /etc/apt/sources.list.d/debian.sources && \
    apt-get update && apt-get install -y --no-install-recommends firmware-realtek firmware-atheros firmware-brcm80211 firmware-iwlwifi firmware-misc-nonfree && rm -rf /var/lib/apt/lists/* && \
    # firmware-misc-nonfree : on ne garde que MediaTek (mt76) ; le reste n'a pas de pilote dans le noyau Ruxen.
    mkdir -p /tmp/fw-keep && cp -a /lib/firmware/mediatek /lib/firmware/mt7601u.bin /tmp/fw-keep/ 2>/dev/null; \
    dpkg -L firmware-misc-nonfree | while read -r f; do [ -f "$f" ] && rm -f "$f"; done; \
    cp -a /tmp/fw-keep/. /lib/firmware/ && rm -rf /tmp/fw-keep && du -sh /lib/firmware
# --- Installateur v2 : fuseaux horaires et langues proposées ---
RUN apt-get update && apt-get install -y --no-install-recommends tzdata locales && rm -rf /var/lib/apt/lists/* && \
    for l in fr_FR en_US en_GB es_ES de_DE it_IT pt_PT nl_NL ar_SA sv_SE fr_BE fr_CH fr_CA de_CH; do \
      sed -i "s/^# *${l}.UTF-8 UTF-8/${l}.UTF-8 UTF-8/" /etc/locale.gen; done && locale-gen && du -sh /usr/lib/locale /usr/share/zoneinfo
# --- terminal complet (outils de base, complétion, Python) ---
RUN apt-get update && apt-get install -y --no-install-recommends nano vim-tiny htop git wget unzip zip xz-utils less man-db bash-completion tree file rsync openssh-client python3 && rm -rf /var/lib/apt/lists/*
RUN apt-get update && apt-get install -y --no-install-recommends fonts-jetbrains-mono fonts-noto-color-emoji fonts-cantarell fonts-firacode xsettingsd libnss3 libatk-bridge2.0-0 libgbm1 libasound2 libcups2 libxcomposite1 libxdamage1 libxrandr2 libxkbcommon0 libdrm2 libxss1 libxtst6 libxshmfence1 && rm -rf /var/lib/apt/lists/*
# --- Photos, Documents, Montage vidéo, Caméra, Disques, Mises à jour ---
RUN apt-get update && apt-get install -y --no-install-recommends libpoppler-glib8 libxml2 libarchive13 libges-1.0-0 libexif12 \
    gstreamer1.0-plugins-ugly heif-gdk-pixbuf webp-pixbuf-loader libnotify-bin libxss1 \
    cryptsetup exfatprogs ntfs-3g smartmontools libjson-glib-1.0-0 libjson-c5 libsqlite3-0 rsync && rm -rf /var/lib/apt/lists/*
RUN mkdir -p /payload /out && dpkg-query -W -f='${Package}\t${Version}\t${Architecture}\n' > /out/packages.tsv && \
    dpkg-query -L $(dpkg-query -W -f='${binary:Package}\n') > /out/package-files.txt && \
    cp -a /var/lib/dpkg /out/dpkg && cp -a /etc/apt /out/apt
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev libgtk-3-dev libvte-2.91-dev libcrypt-dev libwebkit2gtk-4.1-dev libcurl4-openssl-dev libgmime-3.0-dev libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev python3 \
    libpoppler-glib-dev libxml2-dev libarchive-dev libges-1.0-dev libexif-dev libxss-dev libjson-glib-dev libjson-c-dev libsqlite3-dev
RUN apt-get update && apt-get install -y --no-install-recommends g++ make gdb git pkg-config && rm -rf /var/lib/apt/lists/*
COPY userland/desktop/assemble-payload.py userland/desktop/package-rpk.py userland/desktop/build-devtools.py /src/
RUN python3 /src/build-devtools.py && python3 /src/assemble-payload.py && python3 /src/package-rpk.py ruxen-runtime ruxen-applications ruxen-dev
COPY userland/desktop/prepare-live-tools.py /src/
RUN python3 /src/prepare-live-tools.py
RUN mkdir -p /out/live-tools/usr/share && cp -a /usr/share/zoneinfo /out/live-tools/usr/share/zoneinfo
COPY userland/desktop/*.c userland/desktop/*.h /src/
# --- animation d'accueil (dessin partagé avec le splash) ---
COPY userland/gfx /gfx
RUN set -x && gcc -O2 -Wall -Wextra /src/ruxen-desktop.c /src/ruxen-rux-verify.c -o /out/ruxen-desktop $(pkg-config --cflags --libs gtk+-3.0 vte-2.91 x11 xi) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-snap.c -o /out/ruxen-snap $(pkg-config --cflags --libs gtk+-3.0 x11 xi) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-tasks.c -o /out/ruxen-tasks $(pkg-config --cflags --libs gtk+-3.0 x11) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-media.c -o /out/ruxen-media $(pkg-config --cflags --libs gtk+-3.0 gstreamer-1.0 gstreamer-video-1.0 gstreamer-pbutils-1.0 gstreamer-tag-1.0 x11) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-login.c -o /out/ruxen-login $(pkg-config --cflags --libs gtk+-3.0) -lcrypt -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-admin.c -o /out/ruxen-admin -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-run.c -o /out/ruxen-run -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-diagnostic.c -o /out/ruxen-diagnostic $(pkg-config --cflags --libs gtk+-3.0) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-browser.c -o /out/ruxen-browser $(pkg-config --cflags --libs gtk+-3.0 webkit2gtk-4.1 x11) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-calculator.c -o /out/ruxen-calculator $(pkg-config --cflags --libs gtk+-3.0 x11) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-welcome.c -o /out/ruxen-welcome $(pkg-config --cflags --libs gtk+-3.0) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-mail.c -o /out/ruxen-mail $(pkg-config --cflags --libs gtk+-3.0 gmime-3.0) -lcurl -lm && \
    gcc -std=gnu11 -O2 -Wall -Wextra -DRUXEN_HAVE_EXIF /src/ruxen-photos.c -o /out/ruxen-photos $(pkg-config --cflags --libs gtk+-3.0 libexif x11) -lm && \
    gcc -std=gnu11 -O2 -Wall -Wextra /src/ruxen-documents.c -o /out/ruxen-documents $(pkg-config --cflags --libs gtk+-3.0 poppler-glib libxml-2.0 libarchive x11) -lm && \
    gcc -std=gnu11 -O2 -Wall -Wextra /src/ruxen-video-editor.c -o /out/ruxen-video-editor $(pkg-config --cflags --libs gtk+-3.0 gst-editing-services-1.0 gstreamer-pbutils-1.0 gstreamer-app-1.0 gstreamer-video-1.0 gstreamer-controller-1.0 x11) -lm && \
    gcc -std=gnu11 -O2 -Wall -Wextra /src/ruxen-camera.c -o /out/ruxen-camera $(pkg-config --cflags --libs gtk+-3.0 gstreamer-1.0 gstreamer-app-1.0 gstreamer-video-1.0 x11) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-disks.c -o /out/ruxen-disks $(pkg-config --cflags --libs gtk+-3.0 x11 xi) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-focus.c -o /out/ruxen-focus $(pkg-config --cflags --libs gtk+-3.0 gio-2.0 x11 xscrnsaver) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-backup.c -o /out/ruxen-backup $(pkg-config --cflags --libs gtk+-3.0 gio-2.0) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-migrate.c -o /out/ruxen-migrate $(pkg-config --cflags --libs gtk+-3.0 gio-unix-2.0 json-c sqlite3 x11) -lm && \
    gcc -std=gnu11 -O2 -Wall -Wextra /src/ruxen-assistant.c -o /out/ruxen-assistant $(pkg-config --cflags --libs gtk+-3.0 libcurl json-glib-1.0 poppler-glib x11) -lm && \
    gcc -std=gnu11 -O2 -Wall -Wextra /src/ruxen-vms.c -o /out/ruxen-vms $(pkg-config --cflags --libs gtk+-3.0 json-glib-1.0 x11) -lm && \
    gcc -O2 -Wall -Wextra /src/ruxen-trust.c -o /out/ruxen-trust $(pkg-config --cflags --libs gtk+-3.0 x11) -lm
# --- Cartes, application native signée au format .rxapp ---
COPY userland/maps /src/maps
COPY scripts/build-rxapp.py /src/build-rxapp.py
RUN gcc -std=c11 -O2 -Wall -Wextra /src/maps/ruxen-maps.c -o /out/ruxen-maps $(pkg-config --cflags --libs gtk+-3.0 libcurl json-glib-1.0) -lm
RUN --mount=type=secret,id=ruxen_signing,required=true RUXEN_SIGNING_KEY=/run/secrets/ruxen_signing python3 /src/build-rxapp.py /src/maps /out/ruxen-maps /out/rxapp
COPY userland/desktop/config /src/config
# --- Navigateur Ruxen ---
COPY --from=navigateur /out/nav /src/navigateur
COPY --from=navigateur /out/icons /src/nav-icons
COPY --from=navigateur /out/fonts /src/fonts
COPY --from=compat /out /src/compat
COPY userland/compat/export.py /src/compat-export.py
COPY userland/desktop/assets /src/assets
RUN mkdir -p /desktop/usr/bin /desktop/usr/share/ruxen /desktop/etc && \
    install -Dm755 /out/ruxen-desktop /desktop/usr/bin/ruxen-desktop && \
    install -Dm755 /out/ruxen-mail /desktop/usr/bin/ruxen-mail && \
    install -Dm755 /out/ruxen-browser /desktop/usr/bin/ruxen-browser && \
    install -Dm755 /out/ruxen-calculator /desktop/usr/bin/ruxen-calculator && \
    install -Dm755 /out/ruxen-welcome /desktop/usr/bin/ruxen-welcome && \
    install -Dm755 /out/ruxen-media /desktop/usr/bin/ruxen-media && \
    ln -sf ruxen-media /desktop/usr/bin/ruxen-video && \
    install -Dm755 /out/ruxen-snap /desktop/usr/bin/ruxen-snap && \
    install -Dm644 "/src/compat/debian-bookworm-$(dpkg --print-architecture).tar.zst" "/desktop/usr/share/ruxen/compat/debian-bookworm-$(dpkg --print-architecture).tar.zst" && \
    install -Dm644 "/src/compat/debian-bookworm-$(dpkg --print-architecture).tar.zst.sha256" "/desktop/usr/share/ruxen/compat/debian-bookworm-$(dpkg --print-architecture).tar.zst.sha256" && \
    install -Dm755 /src/compat-export.py /desktop/usr/lib/ruxen/compat/export.py && \
    install -Dm755 /out/ruxen-tasks /desktop/usr/bin/ruxen-tasks && \
    mkdir -p /desktop/usr/lib/ruxen/apps && cp -a /out/rxapp/Cartes.rxapp /desktop/usr/lib/ruxen/apps/ && \
    for nom in ruxen-photos ruxen-documents ruxen-video-editor ruxen-camera ruxen-disks ruxen-focus ruxen-backup ruxen-migrate ruxen-assistant ruxen-vms ruxen-trust; do install -Dm755 /out/$nom /desktop/usr/bin/$nom; done && \
    for nom in ruxen-photos ruxen-documents ruxen-video-editor ruxen-camera ruxen-backup ruxen-migrate ruxen-assistant ruxen-vms; do install -Dm644 /src/assets/$nom.svg /desktop/usr/share/icons/hicolor/scalable/apps/$nom.svg; done && \
    install -Dm644 "/src/fonts/Manrope[wght].ttf" "/desktop/usr/share/fonts/truetype/manrope/Manrope[wght].ttf" && \
    install -Dm644 /src/fonts/OFL-Manrope.txt /desktop/usr/share/doc/fonts-manrope/OFL.txt && \
    install -Dm755 /out/ruxen-login /desktop/usr/bin/ruxen-login && \
    install -Dm4755 /out/ruxen-admin /desktop/usr/bin/ruxen-admin && \
    install -Dm755 /out/ruxen-run /desktop/usr/bin/ruxen-run && \
    install -Dm755 /out/ruxen-diagnostic /desktop/usr/bin/ruxen-diagnostic && \
    mkdir -p /desktop/etc/pam.d && \
    cp -a /etc/pam.d/. /desktop/etc/pam.d/ && \
    install -Dm4755 /sbin/unix_chkpwd /desktop/sbin/unix_chkpwd && \
    cp -a /src/config/. /desktop/ && \
    mkdir -p /desktop/usr/lib /desktop/usr/share/icons && cp -a /src/navigateur /desktop/usr/lib/ruxen-navigateur && \
    chmod 4755 /desktop/usr/lib/ruxen-navigateur/chrome-sandbox && cp -a /src/nav-icons/. /desktop/usr/share/icons/ && \
    chmod 0440 /desktop/etc/sudoers && visudo -c -f /desktop/etc/sudoers && \
    cp /out/packages.tsv /desktop/usr/share/ruxen/components.tsv && \
    cp -a /src/assets/. /desktop/usr/share/ruxen/ && \
    printf 'PRETTY_NAME="Ruxen OS 0.3 Horizon"\nNAME="Ruxen OS"\nID=ruxen\nVERSION_ID=0.3\nVERSION="0.3 (Horizon)"\nVERSION_CODENAME=horizon\nHOME_URL="https://github.com/"\n' > /desktop/etc/os-release && \
    cp -a /usr/share/mime/packages/. /desktop/usr/share/mime/packages/ && update-mime-database /desktop/usr/share/mime && \
    python3 /src/package-rpk.py ruxen-desktop
FROM scratch
COPY --from=runtime /out/packages /packages
COPY --from=runtime /out/packages.tsv /out/unpacked-kib /
COPY --from=runtime /out/live-tools /live-tools
