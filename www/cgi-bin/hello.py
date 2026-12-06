#!/usr/bin/env python3

import os
import sys
from urllib.parse import parse_qs

method = os.environ.get("REQUEST_METHOD", "GET")
query_string = os.environ.get("QUERY_STRING", "")
params = parse_qs(query_string, keep_blank_values=True)
name = params.get("name", ["world"])[0]

sys.stdout.write("Content-Type: text/plain; charset=utf-8\r\n\r\n")
sys.stdout.write(f"Hello {name} depuis Python !\n")
sys.stdout.write(f"Method: {method}\n")
sys.stdout.write(f"Query: {query_string}\n")
sys.stdout.flush()
