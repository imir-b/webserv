#!/bin/sh

# Récupère la valeur après "name=" dans QUERY_STRING (ex: name=Nono)
name=$(printf '%s' "$QUERY_STRING" | sed -n 's/.*name=\([^&]*\).*/\1/p')

# Remplace '+' par un espace si encodé ainsi
name=$(printf '%s' "$name" | tr '+' ' ')

if [ -z "$name" ]; then
    name="inconnu"
fi

printf 'Content-Type: text/plain\r\n'
printf '\r\n'
printf 'Bonjour %s !\n' "$name"
