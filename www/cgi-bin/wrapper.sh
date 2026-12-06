#!/bin/sh

printf 'Content-Type: text/plain; charset=utf-8\r\n\r\n'

BASE_DIR="./www/cgi-bin/compiled_files"
BIN_NAME=""
ARG=""

# Extraction simple de bin=... dans QUERY_STRING
old_ifs="$IFS"
IFS='&'
set -- $QUERY_STRING
IFS="$old_ifs"

for pair in "$@"; do
    key="${pair%%=*}"
    val="${pair#*=}"
    if [ "$key" = "bin" ]; then
        BIN_NAME="$val"
	elif [ "$key" = "arg" ]; then
		ARG="$val"
    fi
done

# Refuser nom vide, '.', '..' ou tout chemin contenant '/' (y compris %2f / %2F)
case "$BIN_NAME" in
    "" | "." | ".." | */* | *%2[fF]* | *%2[eE]%2[eE]*)
        printf 'Erreur : nom de binaire invalide\n'
        exit 1
        ;;
esac

TARGET="$BASE_DIR/$BIN_NAME"
REAL_BASE=$(cd "$BASE_DIR" 2>/dev/null && pwd -P)
REAL_TARGET_DIR=$(cd "$(dirname "$TARGET")" 2>/dev/null && pwd -P)

if [ -z "$REAL_BASE" ] || [ "$REAL_TARGET_DIR" != "$REAL_BASE" ] || [ ! -f "$TARGET" ] || [ ! -x "$TARGET" ]; then
    printf 'Erreur : binaire introuvable ou non executable\n'
    exit 1
fi

if [ -n "$ARG" ]; then
	exec "$TARGET" "$ARG"
else
	exec "$TARGET"
fi
