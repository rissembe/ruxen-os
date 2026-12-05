#!/usr/bin/env bash
# À sourcer depuis les builds Linux arm64. Tests uniquement sur des fichiers temporaires.

copy_live_dependency() {
    local src="$1" dst="$2" next link hops=0
    [[ "$src" = /* && -e "$src" ]] || { echo "Dépendance introuvable : $src" >&2; return 1; }
    # Conserver chaque maillon de la chaîne SONAME, ainsi que la cible réelle.
    while [[ -L "$src" ]]; do
        cp -a --parents "$src" "$dst" || return 1
        link="$(readlink "$src")" || return 1
        if [[ "$link" = /* ]]; then next="$link"; else next="$(dirname "$src")/$link"; fi
        src="$(realpath -m -s "$next")" || return 1
        hops=$((hops + 1))
        (( hops < 16 )) || { echo "Chaîne de liens trop longue : $1" >&2; return 1; }
    done
    cp -L --parents "$src" "$dst"
}

copy_live_check() {
    local dst="$1" output="$2"; shift 2
    local rc=0 command
    printf -v command '%q ' chroot "$dst" "$@"
    if chroot "$dst" "$@" >"$output.stdout" 2>"$output.stderr"; then
        rm -f "$output.stdout" "$output.stderr"
        return 0
    else
        rc=$?
    fi
    printf 'Contrôle outil live échoué : %s\nCode retour : %d\n--- stdout ---\n' "$command" "$rc" >&2
    cat "$output.stdout" >&2
    printf '%s\n' '--- stderr ---' >&2
    cat "$output.stderr" >&2
    return "$rc"
}

copy_live_tools() {
    local dst="$1" tool src real ldd_output ldd_rc dep testdir
    mkdir -p "$dst/bin" "$dst/sbin" "$dst/run" "$dst/dev"
    for tool in sgdisk mke2fs mkfs.vfat fsck.fat e2fsck cryptsetup findfs flock mountpoint jq; do
        # Les applets déjà présentes évitent des binaires et bibliothèques inutiles.
        if [[ "$tool" = findfs || "$tool" = flock || "$tool" = mountpoint ]]; then
            if "$dst/bin/busybox" --list | grep -qx "$tool"; then
                ln -sf busybox "$dst/bin/$tool"
                continue
            fi
        fi
        src="$(command -v "$tool")" || { echo "Outil manquant : $tool" >&2; return 1; }
        real="$(readlink -f "$src")" || return 1
        [[ -f "$real" ]] || { echo "Exécutable introuvable : $tool -> $real" >&2; return 1; }
        rm -f "$dst/bin/$tool" # Évite de suivre un éventuel lien BusyBox.
        cp -L "$real" "$dst/bin/$tool" || return 1
        if ldd_output="$(ldd "$real" 2>&1)"; then ldd_rc=0; else ldd_rc=$?; fi
        if (( ldd_rc != 0 )) && [[ "$ldd_output" != *'not a dynamic executable'* ]]; then
            printf 'ldd a échoué pour %s (%s), code %d :\n%s\n' "$tool" "$real" "$ldd_rc" "$ldd_output" >&2
            return 1
        fi
        if [[ "$ldd_output" == *'not found'* ]]; then
            printf 'Dépendance manquante pour %s :\n%s\n' "$tool" "$ldd_output" >&2
            return 1
        fi
        while IFS= read -r dep; do
            [[ -n "$dep" ]] || continue
            copy_live_dependency "$dep" "$dst" || return 1
        done < <(printf '%s\n' "$ldd_output" | awk '{for (i=1;i<=NF;i++) if ($i ~ /^\//) {print $i; break}}' | sort -u)
    done
    ln -sf /bin/cryptsetup "$dst/sbin/cryptsetup"
    if [[ -f /etc/mke2fs.conf ]]; then
        mkdir -p "$dst/etc"
        cp /etc/mke2fs.conf "$dst/etc/mke2fs.conf"
    fi
    # mkfs.fat et sgdisk peuvent demander l'entropie ; les tests restent dans le chroot.
    if [[ ! -e "$dst/dev/null" ]]; then mknod -m 666 "$dst/dev/null" c 1 3 || return 1; fi
    if [[ ! -e "$dst/dev/urandom" ]]; then mknod -m 666 "$dst/dev/urandom" c 1 9 || return 1; fi
    # Les chemins /run sont dans le rootfs provisoire ; aucun /dev/* n'est touché.
    testdir="$(mktemp -d "$dst/run/ruxen-tools.XXXXXX")" || return 1
    truncate -s 64M "$testdir/gpt.img" "$testdir/fat.img" "$testdir/ext4.img" || return 1
    copy_live_check "$dst" "$testdir/check" /sbin/cryptsetup --version || return 1
    copy_live_check "$dst" "$testdir/check" /bin/jq --version || return 1
    local inside="/run/${testdir##*/}" rc=0
    copy_live_check "$dst" "$testdir/check" /bin/sgdisk -o "$inside/gpt.img" || rc=1
    (( rc == 0 )) && copy_live_check "$dst" "$testdir/check" /bin/sgdisk -n 1:2048:+8M "$inside/gpt.img" || rc=1
    (( rc == 0 )) && copy_live_check "$dst" "$testdir/check" /bin/sgdisk -v "$inside/gpt.img" || rc=1
    (( rc == 0 )) && copy_live_check "$dst" "$testdir/check" /bin/mkfs.vfat -F 32 "$inside/fat.img" || rc=1
    (( rc == 0 )) && copy_live_check "$dst" "$testdir/check" /bin/fsck.fat -n "$inside/fat.img" || rc=1
    (( rc == 0 )) && copy_live_check "$dst" "$testdir/check" /bin/mke2fs -F -t ext4 "$inside/ext4.img" || rc=1
    (( rc == 0 )) && copy_live_check "$dst" "$testdir/check" /bin/e2fsck -fn "$inside/ext4.img" || rc=1
    rm -rf "$testdir"
    (( rc == 0 )) || return 1
}
