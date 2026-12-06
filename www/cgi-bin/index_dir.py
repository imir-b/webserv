#!/usr/bin/env python3

import json
import os
import sys
from urllib.parse import parse_qs

ALLOWED_DIRS = {
    "msg": os.path.abspath("./www/msg"),
    "uploads": os.path.abspath("./www/uploads"),
    "docs": os.path.abspath("./www/docs"),
}

qs = parse_qs(os.environ.get("QUERY_STRING", ""), keep_blank_values=True)
req_dir = qs.get("dir", [""])[0]
fmt = qs.get("format", ["json"])[0]

if req_dir not in ALLOWED_DIRS:
    sys.stdout.write("Status: 400 Bad Request\r\nContent-Type: application/json; charset=utf-8\r\n\r\n")
    sys.stdout.write('{"error":"invalid dir"}\n')
    sys.exit(0)

target_dir = ALLOWED_DIRS[req_dir]
os.makedirs(target_dir, exist_ok=True)

files = []
for name in sorted(os.listdir(target_dir)):
    if name.startswith(".") or name == "index.html":
        continue
    full_path = os.path.join(target_dir, name)
    is_dir = os.path.isdir(full_path)
    files.append({
        "name": name + ("/" if is_dir else ""),
        "href": f"/{req_dir}/{name}" + ("/" if is_dir else ""),
        "is_dir": is_dir,
        "size": 0 if is_dir else os.path.getsize(full_path),
    })

if fmt == "json":
    sys.stdout.write("Content-Type: application/json; charset=utf-8\r\n\r\n")
    sys.stdout.write(json.dumps({"dir": req_dir, "files": files}) + "\n")
else:
    sys.stdout.write("Content-Type: text/plain; charset=utf-8\r\n\r\n")
    for f in files:
        sys.stdout.write(f["href"] + "\n")

sys.stdout.flush()







# import html
# import os
# import sys
# from urllib.parse import parse_qs, quote
#
# ALLOWED_DIRS = {
#     "msg": os.path.abspath("./www/msg"),
#     "uploads": os.path.abspath("./www/uploads"),
# }
#
# qs = parse_qs(os.environ.get("QUERY_STRING", ""), keep_blank_values=True)
# req_dir = qs.get("dir", ["msg"])[0]
#
# if req_dir not in ALLOWED_DIRS:
#     sys.stdout.write("Status: 400 Bad Request\r\nContent-Type: text/plain; charset=utf-8\r\n\r\n")
#     sys.stdout.write("Dossier non autorise.\n")
#     sys.exit(0)
#
# target_dir = ALLOWED_DIRS[req_dir]
# os.makedirs(target_dir, exist_ok=True)
#
# entries = []
# for name in sorted(os.listdir(target_dir)):
#     if name.startswith("."):
#         continue
#     full_path = os.path.join(target_dir, name)
#     is_dir = os.path.isdir(full_path)
#     size = 0 if is_dir else os.path.getsize(full_path)
#     href = f"/{req_dir}/{quote(name)}" + ("/" if is_dir else "")
#     label = html.escape(name + ("/" if is_dir else ""))
#     entries.append((href, label, is_dir, size))
#
# sys.stdout.write("Content-Type: text/html; charset=utf-8\r\n\r\n")
# sys.stdout.write(f"""<!DOCTYPE html>
# <html lang="fr">
# <head>
#   <meta charset="utf-8">
#   <title>Index de /{html.escape(req_dir)}/</title>
#   <style>
#     body {{ font-family: system-ui, sans-serif; max-width: 720px; margin: 2rem auto; padding: 0 1rem; }}
#     nav a {{ margin-right: 1rem; }}
#     ul {{ list-style: none; padding: 0; }}
#     li {{ display: flex; justify-content: space-between; padding: 0.45rem 0; border-bottom: 1px solid #eee; }}
#     a {{ text-decoration: none; color: #0b57d0; }}
#     a:hover {{ text-decoration: underline; }}
#     .meta {{ color: #666; font-size: 0.9rem; }}
#   </style>
# </head>
# <body>
#   <h1>Index de /{html.escape(req_dir)}/</h1>
#   <nav>
#     <a href="/cgi-bin/index_dir.py?dir=msg">/msg/</a>
#     <a href="/cgi-bin/index_dir.py?dir=uploads">/uploads/</a>
#   </nav>
#   <ul>
# """)
#
# if not entries:
#     sys.stdout.write('    <li class="meta">Aucun fichier pour le moment.</li>\n')
# else:
#     for href, label, is_dir, size in entries:
#         meta = "dossier" if is_dir else f"{size} o"
#         sys.stdout.write(f'    <li><a href="{html.escape(href)}">{label}</a><span class="meta">{meta}</span></li>\n')
#
# sys.stdout.write("""  </ul>
# </body>
# </html>
# """)
# sys.stdout.flush()
