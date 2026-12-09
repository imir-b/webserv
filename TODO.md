# Webserv - Audit et roadmap

## Etat initial

- Build Makefile: PASS avec les flags `-Wall -Werror -Wextra -std=c++98`.
- Runtime de base: PASS pour GET `/`, POST sur une route autorisee et CGI Python valide.
- Baseline observee:
  - GET `/` retourne `200 OK`.
  - POST sur `/test.txt` retourne `201 Created`.
  - CGI `/cgi-bin/hello.py` retourne `200 OK`.
  - DELETE hors location autorisee retourne `405`.
  - HEAD n'est pas implemente.

## Arborescence principale

- `srcs/`, `headers/`: moteur C++98 HTTP/poll/config/CGI.
- `example.conf`, `tests/*.conf`: configurations principales et cas de configuration.
- `www/`: fichiers statiques et repertoires upload/docs/msg.
- `www/cgi-bin/`: scripts CGI de test.
- `Makefile`: build C++98 strict.
- `test.py`: stress HTTP partiel existant (100 threads x 20 requetes).

## Classes principales

- `Server`: sockets, poll(), cycle de vie des clients, dispatch, CGI simultanes.
- `Client`: buffers lecture/ecriture, progression d'envoi et requete courante.
- `RequestParser`: parsing request-line, headers, Host et Content-Length.
- `RequestHandler`: locations, fichiers, GET/POST/DELETE et detection CGI.
- `ConfigParser` / `Config` / `LocationConfig`: parsing et stockage de la configuration.
- `Response`: construction des reponses HTTP.
- `CGIhandler` / `CGIprocess`: fork/exec, pipes, environnement, timeout et lecture CGI.

## 1. Priorite critique: parser HTTP et bodies

- [ ] Implémenter le parsing reel des requêtes fragmentées: header, body et plusieurs requêtes sur un même buffer.
- [ ] Ajouter la prise en charge complete de `Transfer-Encoding: chunked`.
- [ ] Rejecter les combinaisons ambiguës `Content-Length` + `Transfer-Encoding`.
- [ ] Valider les en-têtes dupliqués, le Host HTTP/1.1 et les valeurs invalides.
- [ ] Appliquer `client_max_body_size` dès réception du header et du body chunked.
- [ ] Rejeter les oversized requests avec `413` avant tout traitement.
- [ ] Implementer `Expect: 100-continue`.

Cause principale: `MAX_READ_BUFFER_SIZE` melange limite de header et body, `RequestParser::parse()` attend deja tout le buffer sans maintenir un état de framing, et la version actuelle rejette tout `Transfer-Encoding`.

Fichiers vises: `Client.hpp/.cpp`, `RequestParser.hpp/.cpp`, `Server.cpp`, `Config.hpp/.cpp`.

## 2. Priorite critique: reseau et cycles de connexion

- [ ] Corriger l'acceptation qui ne traite qu'une nouvelle connexion par evenement malgre l'intention non bloquante.
- [ ] Maintenir les connexions keep-alive et le pipeline sans forcer `Connection: close` sur chaque reponse.
- [ ] Ajouter les timeouts clients headers/body et idle.
- [ ] Gerer proprement la reunion de plusieurs requêtes dans un même recv().
- [ ] Ajouter un gros test `POLLHUP`/POLLERR sans fuite ni double suppression.
- [ ] Imposer des limites aux buffers d'ecriture et de lecture.

Cause principale: l'architecture close volontairement la plupart des connexions et traite une seule demande avant de vider le buffer; les gros reponses ou clients lents peuvent etre partiellement envoyes, mais l'etat reste fragile.

Fichiers vises: `Server.cpp/.hpp`, `Client.cpp/.hpp`.

## 3. Priorite haute: méthodes HTTP

- [ ] Implementer `HEAD` sans body avec les mêmes headers/Content-Length que `GET`.
- [ ] Corriger `Allow` dynamiquement selon la location.
- [ ] Vérifier POST binaire, erreurs d'ecriture et taille totale.
- [ ] Corriger DELETE selon root/location.
- [ ] Ajouter `201`, `204`, `400`, `413`, `414`, `504` selon les situations.

Cause principale: la routing methode/location est valide pour le chemin courant, mais aucune methode HEAD ni Allow dynamique n'est implementée.

Fichiers vises: `RequestHandler.cpp/.hpp`, `Response.cpp/.hpp`.

## 4. Priorite haute: securite fichiers et chemins

- [ ] Ajouter le decodage percent-encoding une seule fois.
- [ ] Refuser `%2e%2e`, les chemins absolus, les backslashes et les doubles encodages.
- [ ] Eviter la resolution root/candidate en plusieurs appels et les symlinks hors root.
- [ ] Verifier la taille et les permissions avant lecture/ecriture.
- [ ] Corriger la resolution location/root qui peut produire des chemins incorrects.
- [ ] Implementer autoindex et index configurable par location.

Cause principale: `realpath()`/`stat()` sont utilisés, mais la concatenation brute `config.root + URI` et un indexage incomplet exposent des ambiguïtés de resolution.

Fichiers vises: `RequestHandler.cpp`, `Request.cpp`, `RequestParser.cpp`, configurations.

## 5. Priorite moyenne: configuration

- [ ] Supporter plusieurs blocs server et virtual hosts deja presente; vérifier les cas limites.
- [ ] Ajouter `error_page` et `upload_path` si retenus par l'architecture.
- [ ] Valider les locations imbriquées ou documenter leur absence.
- [ ] Ajouter HEAD aux méthodes autorisables.
- [ ] Valider les directives/valeurs dupliquées et les blocs incomplets.
- [ ] Tester les confs d'invalidite, ports, serveurs identiques et braces.

Cause principale: le parser accepte une sous-partie du sujet et ne couvre pas toutes les directives attendues.

Fichiers vises: `ConfigParser.cpp/.hpp`, `Config.cpp/.hpp`, `LocationConfig.cpp/.hpp`.

## 6. Priorite moyenne: CGI

- [ ] Ajouter les variables CGI manquantes: `REMOTE_ADDR`, `SERVER_NAME`, `SERVER_PORT`, `PATH_INFO`.
- [ ] Corriger les headers CGI case-insensitive et les sorties avec `\n`/`\r\n`.
- [ ] Gérer stderr sans bloquer ni laisser de pipe ouvert.
- [ ] Assurer le nettoyage des pipes/processus sur déconnexion.
- [ ] Durcir les CGI simultanes et les timeouts (notamment sortie ouverte).
- [ ] Eviter les races sur close/finish/waitpid.

Cause principale: le socle async existe, mais timeout, sortie et env restent incomplets.

Fichiers vises: `CGIhandler.cpp/.hpp`, `CGIprocess.cpp/.hpp`, `Server.cpp`.

## 7. Priorite haute: tests

- [ ] Remplacer ou compléter `test.py` par une suite nommée, PASS/FAIL, attendu/obtenu/duree.
- [ ] Ajouter parsing, body, chunked, pipelining, keep-alive et 100 connexions.
- [ ] Ajouter upload 1 octet, 1 Ko, 1 Mo, 10 Mo et binaire.
- [ ] Ajouter traversal, doubles encodages, symlinks, headers ambigus.
- [ ] Ajouter CGI valide, invalide, bloqué, simultane.
- [ ] Ne jamais utiliser les données utilisateur dans les tests: créer un workspace temporaire.
- [ ] Run Valgrind/ASan si disponible.

## 8. Bugs initiaux identifiés

1. `MAX_READ_BUFFER_SIZE` limite toutes les données à 1 MiB + 16 KiB.
2. Le parser rejette tout Transfer-Encoding au lieu de le decoder.
3. Les réponses sont forcees en `Connection: close`.
4. HEAD n'est pas routé comme HEAD.
5. Les méthodes CGI sont limitees et peuvent être mal détectées après query string.
6. Les headers CGI et les codes Status doivent être normalisés.
7. Les fichiers deviennent potentiellement binaries/texte selon le chemin, mais POST écrit en binaire.
8. Logs de debug importants dans le moteur et buffers de réponse.
9. Config: host IPv4 uniquement; pas de gestion des écouteurs duplicates ni des noms multiples.
10. Acceptance de connexion ne boucle pas sur toutes les connexions disponibles.

## Roadmap proposée

1. Stabiliser le parser et le framing des bodies.
2. Implementer chunked + 413/414/400.
3. Corriger keep-alive/poll/partial send.
4. Compléter HEAD/405/DELETE/GET/POST.
5. Durcir paths/root/symlinks/encodage.
6. Finaliser CGI, timeouts et process cleanup.
7. Compléter configuration et virtual hosts.
8. Construire la suite tests, stress, Valgrind/ASan.

## Corrections réalisées

- [x] Parsing Content-Length avec limite immédiate et rejet 413.
- [x] Parsing Transfer-Encoding chunked fragmenté avec tailles hexadécimales et fin 0.
- [x] Rejet CL + TE, Host dupliqué et headers malformés.
- [x] Support HEAD sans body.
- [x] Pipelining HTTP, keep-alive et header Connection cohérent.
- [x] Acceptation multiple des connexions disponibles.
- [x] Décodage URI percent-encoded une seule fois et rejet des traversals/doubles encodages.
- [x] Autoindex et index configurable par location.
- [x] Allow dynamique selon la location.
- [x] Environnement CGI étendu et parsing CGI insensible à la casse.
- [x] Build C++98 strict PASS.
- [x] Suite temporaire 12/12 PASS.
- [x] Suite 12/12 PASS sous AddressSanitizer.

## Validation finale

- `make re`: PASS.
- `python3 test.py`: 12/12 PASS.
- Build AddressSanitizer: PASS, aucune erreur détectée par ASan.
- 100 connexions concurrentes: 100/100 réponses 200.
- Chunked fragmenté: PASS.
- Pipelining: PASS.
