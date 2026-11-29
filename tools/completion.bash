_feverpkg() {
    local cur prev
    cur="${COMP_WORDS[COMP_CWORD]}"
    prev="${COMP_WORDS[COMP_CWORD-1]}"

    local commands="install remove list info fetch search show update upgrade ascii help"

    case "$prev" in
        help)
            COMPREPLY=( $(compgen -W "$commands" -- "$cur") )
            return
            ;;
    esac

    if [ "$COMP_CWORD" -eq 1 ]; then
        COMPREPLY=( $(compgen -W "$commands" -- "$cur") )
        return
    fi

    case "${COMP_WORDS[1]}" in
        install|fetch|info|remove|show)
            COMPREPLY=( $(compgen -f -X '!*.fpkg' -- "$cur") )
            if [ -n "${FPKG_REPO:-}" ]; then
                COMPREPLY+=( $(compgen -W "$(feverpkg search 2>/dev/null | cut -d' ' -f1)" -- "$cur") )
            fi
            return
            ;;
        search)
            return
            ;;
    esac

    COMPREPLY=( $(compgen -W "--help --version --yes --quiet --color --no-color" -- "$cur") )
}

complete -F _feverpkg feverpkg
