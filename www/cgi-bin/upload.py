#!/usr/bin/env python3
import os
import sys
from urllib.parse import parse_qs

UPLOAD_DIR = os.path.abspath("./www/uploads")
os.makedirs(UPLOAD_DIR, exist_ok=True)

if os.environ.get("REQUEST_METHOD", "") != "POST":
    sys.stdout.write("Status: 405 Method Not Allowed\r\nContent-Type: text/plain; charset=utf-8\r\n\r\n")
    sys.stdout.write("POST uniquement\n")
    sys.exit(0)

qs = parse_qs(os.environ.get("QUERY_STRING", ""), keep_blank_values=True)
raw_name = qs.get("filename", ["upload.bin"])[0]
safe_name = os.path.basename(raw_name).strip()

if not safe_name or safe_name in (".", ".."):
    safe_name = "upload.bin"

content_length_str = os.environ.get("CONTENT_LENGTH", "0")
try:
    content_length = int(content_length_str)
except ValueError:
    content_length = 0

if content_length < 0:
    sys.stdout.write("Status: 400 Bad Request\r\nContent-Type: text/plain; charset=utf-8\r\n\r\n")
    sys.stdout.write("CONTENT_LENGTH invalide\n")
    sys.exit(0)

data = sys.stdin.buffer.read(content_length) if content_length > 0 else sys.stdin.buffer.read()

dest_path = os.path.join(UPLOAD_DIR, safe_name)
with open(dest_path, "wb") as f:
    f.write(data)

sys.stdout.write("Content-Type: text/plain; charset=utf-8\r\n\r\n")
sys.stdout.write(f"Fichier enregistré : /uploads/{safe_name} ({len(data)} octets)\n")
sys.stdout.flush()
