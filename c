#!/bin/bash

# ------------------------------------------------------------------------------
# inlined version of Michael Kropat's (mkropat) realpath.sh
# https://github.com/mkropat/sh-realpath
# this is to get rid of the core-utils dependency on osx
realpath() {
    canonicalize_path "$(resolve_symlinks "$1")"
}

resolve_symlinks() {
    _resolve_symlinks "$1"
}

_resolve_symlinks() {
    _assert_no_path_cycles "$@" || return

    local dir_context path
    path=$(readlink -- "$1")
    if [ $? -eq 0 ]; then
        dir_context=$(dirname -- "$1")
        _resolve_symlinks "$(_prepend_dir_context_if_necessary "$dir_context" "$path")" "$@"
    else
        printf '%s\n' "$1"
    fi
}

_prepend_dir_context_if_necessary() {
    if [ "$1" = . ]; then
        printf '%s\n' "$2"
    else
        _prepend_path_if_relative "$1" "$2"
    fi
}

_prepend_path_if_relative() {
    case "$2" in
        /* ) printf '%s\n' "$2" ;;
         * ) printf '%s\n' "$1/$2" ;;
    esac
}

_assert_no_path_cycles() {
    local target path

    target=$1
    shift

    for path in "$@"; do
        if [ "$path" = "$target" ]; then
            return 1
        fi
    done
}

canonicalize_path() {
    if [ -d "$1" ]; then
        _canonicalize_dir_path "$1"
    else
        _canonicalize_file_path "$1"
    fi
}

_canonicalize_dir_path() {
    (cd "$1" 2>/dev/null && pwd -P)
}

_canonicalize_file_path() {
    local dir file
    dir=$(dirname -- "$1")
    file=$(basename -- "$1")
    (cd "$dir" 2>/dev/null && printf '%s/%s\n' "$(pwd -P)" "$file")
}
# ------------------------------------------------------------------------------

# ------------------------------------------------------------------------------
# c macro start
has_command() {
    command -v "$1" >/dev/null 2>&1
}

find_command() {
    case "$1" in
        clipboard)
            if has_command pbcopy ; then
                copy="pbcopy"
                paste="pbpaste"
            elif has_command wl-copy ; then
                copy="wl-copy"
                paste="wl-paste -n"
            elif has_command xclip ; then
                copy="xclip -selection clipboard"
                paste="xclip -selection clipboard -o"
            elif has_command xsel ; then
                copy="xsel --clipboard --input"
                paste="xsel --clipboard --output"
            else
                echo "No clipboard command found (supports pbcopy, wl-clipboard, xclip, xsel)"
                echo "If you want to add support for your faviourite clipboard command"
                echo "please open a pull request at https://github.com/rettier/c"
                exit 1;
            fi
        ;;

        primary)
            # pbcopy is omitted as mac does not support a "primary" clipboard
            if has_command wl-copy ; then
                copy="wl-copy -p"
                paste="wl-paste -p -n"
            elif has_command xclip ; then
                copy="xclip"
                paste="xclip -o"
            elif has_command xsel ; then
                copy="xsel --input"
                paste="xsel --output"
            else
                echo "No clipboard command found that supports \"primary\" clipboards (supports wl-clipboard, xclip, xsel)"
                echo "If you want to add support for your faviourite clipboard command"
                echo "please open a pull request at https://github.com/rettier/c"
                exit 1;
            fi
        ;;
    esac
}

__c() {
    if tty > /dev/null; then
        ${paste}
    else
        ${copy} <&0
    fi
}

_c(){
    if [[ $# -gt 0 ]] ; then
        _cr "$@" <&0
    else
        find_command clipboard
        __c "$@" <&0
    fi
}

_cf(){
    local path
    path=$(realpath "$1") || return 1
    [[ -n $path ]] || return 1
    echo "$path"
    # local clipboard on macOS: put the file itself *and* its path on the
    # pasteboard (like Finder does). Terminals paste the path, apps that
    # accept files (browsers, Claude, Slack, Mail) paste it as an attachment.
    if [[ $# -lt 2 ]] && [[ -e $path ]] && has_command osascript ; then
        _cf_mac "$path" && return
    fi
    printf '%s\n' "$path" | _c "${@:2}" > /dev/null
}

_cf_mac(){
    osascript -l JavaScript - "$1" >/dev/null <<'EOF'
ObjC.import('AppKit');
function run(argv) {
    const path = argv[0];
    const item = $.NSPasteboardItem.alloc.init;
    item.setStringForType($.NSURL.fileURLWithPath(path).absoluteString, 'public.file-url');
    item.setStringForType(path, 'public.utf8-plain-text');
    const pb = $.NSPasteboard.generalPasteboard;
    pb.clearContents;
    if (!pb.writeObjects($([item]))) throw new Error('pasteboard write failed');
}
EOF
}

_cm() {
    find_command primary
    __c "$@" <&0
}

_ct(){
    find_command clipboard
    if tty > /dev/null ; then
        ${paste}
    else
        ${copy} <&0
        ${paste}
    fi
}

_cr(){
    if [[ -z $C_HOST ]] ; then
        (>&2 echo "missing configuration: set \$C_HOST to a c-server")
        exit 1
    fi

    key="${*}"
    key=${key// /%20}
    if tty > /dev/null ; then
        curl -G "$C_HOST/?c=${key}" -XGET -sS | gunzip
    else
        gzip <&0 | curl -H 'Content-Type: application/octet-stream' -XPOST "$C_HOST/?c=${key}" --data-binary @- -sS
    fi
}

main(){
    command=$(basename "$0")
    commands=(c cf cm cr ct)
    if echo "${commands[@]}" | grep -o "${command}" >/dev/null ; then
        command="_${command}"
        $command "$@" <&0
    fi
}
# ------------------------------------------------------------------------------

main "$@"
