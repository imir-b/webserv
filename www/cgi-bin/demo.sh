#!/bin/sh

# Lecture du corps si REQUEST_METHOD == POST et CONTENT_LENGTH > 0
post_body=""
if [ "$REQUEST_METHOD" = "POST" ] && [ -n "$CONTENT_LENGTH" ] && [ "$CONTENT_LENGTH" -gt 0 ] 2>/dev/null; then
    post_body=$(dd bs=1 count="$CONTENT_LENGTH" 2>/dev/null)
fi

# Extraction simple d'un champ (fonctionne pour QUERY_STRING ou post_body)
extract_param() {
    src="$1"
    key="$2"
    printf '%s' "$src" | tr '&' '\n' | sed -n "s/^${key}=//p" | head -n 1 | tr '+' ' '
}

q_name=$(extract_param "$QUERY_STRING" "name")
p_msg=$(extract_param "$post_body" "msg")

[ -z "$q_name" ] && q_name="visiteur"
[ -z "$p_msg" ] && p_msg="(aucun message POST)"

printf 'Content-Type: text/html; charset=utf-8\r\n'
printf '\r\n'

cat <<EOF
<!DOCTYPE html>
<html lang="fr">
<head><meta charset="utf-8"><title>Test CGI</title></head>
<body>
  <h1>Test CGI webserv</h1>
  <p><strong>Méthode :</strong> ${REQUEST_METHOD}</p>
  <p><strong>QUERY_STRING :</strong> ${QUERY_STRING}</p>
  <p><strong>Nom (GET) :</strong> ${q_name}</p>
  <p><strong>Message (POST) :</strong> ${p_msg}</p>

  <form method="POST" action="/cgi-bin/demo.sh?name=${q_name}">
    <label>Message POST : <input type="text" name="msg" value="Salut CGI"></label>
    <button type="submit">Envoyer en POST</button>
  </form>
</body>
</html>
EOF
