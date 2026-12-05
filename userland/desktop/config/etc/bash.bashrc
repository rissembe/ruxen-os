# Configuration interactive globale Ruxen (bash).
[ -z "$PS1" ] && return
HISTCONTROL=ignoredups:ignorespace
HISTSIZE=10000
HISTFILESIZE=20000
shopt -s checkwinsize histappend cdspell autocd globstar 2>/dev/null

alias ls='ls --color=auto'
alias ip='ip -color=auto'
alias ..='cd ..'

# Complétion (Tab) des commandes, options et paquets apt.
if [ -r /usr/share/bash-completion/bash_completion ]; then
    . /usr/share/bash-completion/bash_completion
fi

# Fragments de configuration (apt via la couche Debian, ~/.local/bin, alias…).
for f in /etc/profile.d/*.sh; do
    [ -r "$f" ] && . "$f"
done
unset f

# Invite : utilisateur, dossier courant (raccourci ~) et code d'erreur.
# Le mot « ruxen » reste en tête (les tests de la console série le cherchent).
# Défini après /etc/profile.d : vte-2.91.sh y remplace PROMPT_COMMAND ; on
# garde son suivi du dossier courant (titre de fenêtre) en plus de l'invite.
__ruxen_ps1() {
    local code=$?
    local mark='$'; [ "$(id -u)" = 0 ] && mark='#'
    local err=''; [ $code -ne 0 ] && err="\[\e[38;5;203m\]✕ $code "
    PS1="${err}\[\e[38;5;215m\]ruxen\[\e[0m\] \[\e[38;5;111m\]\w\[\e[0m\] ${mark} "
}
case "$TERM" in
    xterm*|screen*|tmux*|vte*)
        if declare -F __vte_prompt_command >/dev/null; then
            PROMPT_COMMAND='__ruxen_ps1; __vte_prompt_command'
        else
            PROMPT_COMMAND=__ruxen_ps1
        fi ;;
    *) if [ "$(id -u)" = 0 ]; then PS1='ruxen# '; else PS1='ruxen$ '; fi ;;
esac
