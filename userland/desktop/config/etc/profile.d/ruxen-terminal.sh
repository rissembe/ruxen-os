# Chargé par Bash ; aucune recherche réseau lors d'une commande inconnue.
case ":$PATH:" in *":$HOME/.local/bin:"*) ;; *) PATH="$HOME/.local/bin:$PATH";; esac
export PATH
alias ll='ls -alF'
alias la='ls -A'
command_not_found_handle() {
    printf 'Commande introuvable : %s\n' "$1" >&2
    case "$1" in
        rg) paquet=ripgrep ;; fd) paquet=fd-find ;; python) paquet=python3 ;;
        node|npm) paquet=nodejs ;; cc|gcc|make) paquet=build-essential ;;
        nano|git|curl|wget|tree|htop|rsync|unzip|zip) paquet=$1 ;;
        *) paquet= ;;
    esac
    if [ -n "$paquet" ]; then printf 'Vous pouvez essayer : apt install %s\n' "$paquet" >&2
    else printf 'Cherchez ce logiciel dans la Boutique ou avec apt-cache search <mot>.\n' >&2; fi
    return 127
}
