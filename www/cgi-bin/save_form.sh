#!/bin/sh

MSG_DIR="./www/msg"

mkdir -p "$MSG_DIR"

body=""
if [ -n "$CONTENT_LENGTH" ] && [ "$CONTENT_LENGTH" -gt 0 ] 2>/dev/null; then
    body=$(dd bs=1 count="$CONTENT_LENGTH" 2>/dev/null)
fi

urldecode() {
    printf '%s' "$1" | sed 's/+/ /g' | awk '
    BEGIN {
        for (i = 0; i < 16; i++) {
            c = sprintf("%x", i)
            hexval[c] = i
            hexval[toupper(c)] = i
        }
        for (i = 0; i < 256; i++) {
            chr[i] = sprintf("%c", i)
        }
    }
    {
        line = $0
        out = ""
        while (match(line, /%[0-9A-Fa-f][0-9A-Fa-f]/)) {
            out = out substr(line, 1, RSTART - 1)
            h1 = substr(line, RSTART + 1, 1)
            h2 = substr(line, RSTART + 2, 1)
            code = hexval[h1] * 16 + hexval[h2]
            out = out chr[code]
            line = substr(line, RSTART + 3)
        }
        print out line
    }'
}

raw_name=$(printf '%s' "$body" | tr '&' '\n' | sed -n 's/^name=//p' | head -n 1)
raw_content=$(printf '%s' "$body" | tr '&' '\n' | sed -n 's/^content=//p' | head -n 1)

name=$(urldecode "$raw_name")
content=$(urldecode "$raw_content")

n=0
while [ -e "${MSG_DIR}/testForm${n}.txt" ]; do
    n=$((n + 1))
done

target="${MSG_DIR}/testForm${n}.txt"

printf '%s\n' "$content" > "$target"
printf 'ecrit par : %s\n' "$name" >> "$target"

printf 'Content-Type: text/html; charset=utf-8\r\n\r\n'
printf '<h1>Enregistré</h1><p>Fichier créé : <strong>%s</strong></p><p><a href="/docs/form.html">Retour au formulaire</a></p>\n' "$target"


# Version sans le decodage des caractères spéciaux et whitespace de la sortie du formulaire
# MSG_DIR="./www/msg"
#
# body=""
# if [ -n "$CONTENT_LENGTH" ] && [ "$CONTENT_LENGTH" -gt 0 ] 2>/dev/null; then
#     body=$(dd bs=1 count="$CONTENT_LENGTH" 2>/dev/null)
# fi
#
# name=$(printf '%s' "$body" | tr '&' '\n' | sed -n 's/^name=//p' | head -n 1)
# content=$(printf '%s' "$body" | tr '&' '\n' | sed -n 's/^content=//p' | head -n 1)
#
# n=0
# while [ -e "${MSG_DIR}/testForm${n}.txt" ]; do
#     n=$((n + 1))
# done
#
# target="${MSG_DIR}/testForm${n}.txt"
#
# printf '%s\n' "$content" > "$target"
# printf 'ecrit par : %s\n' "$name" >> "$target"
#
# printf 'Content-Type: text/plain; charset=utf-8\r\n\r\n'
# printf 'OK -> %s | LEN=[%s] | BODY=[%s]\n' "$target" "$CONTENT_LENGTH" "$body"

