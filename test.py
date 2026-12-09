#!/usr/bin/env python3

import os
import shutil
import socket
import subprocess
import tempfile
import threading
import time


HOST = "127.0.0.1"
PORT = 18081
ROOT = None
SERVER = None
RESULTS = []


def raw_request(request, timeout=3):
    sock = socket.create_connection((HOST, PORT), timeout=timeout)
    sock.settimeout(timeout)
    sock.sendall(request)
    data = b""

    try:
        while True:
            chunk = sock.recv(65536)
            if not chunk:
                break
            data += chunk
    except socket.timeout:
        pass

    sock.close()
    return data


def run_test(name, expected, request, check):
    start = time.time()
    obtained = raw_request(request)
    elapsed = time.time() - start
    ok = check(obtained)
    RESULTS.append((name, expected, obtained[:200], elapsed, ok))
    print("PASS" if ok else "FAIL", name)
    print("  Expected:", expected)
    print("  Obtained:", repr(obtained[:200]))
    print("  Time: %.3fs" % elapsed)


def status(data, code):
    return data.startswith(("HTTP/1.1 %d " % code).encode("ascii"))


def main():
    global ROOT, SERVER

    if not os.path.isfile("./webserv"):
        print("FAIL server binary: ./webserv does not exist")
        return 1

    workspace = tempfile.mkdtemp(prefix="webserv-test-")
    ROOT = os.path.join(workspace, "www")
    os.makedirs(os.path.join(ROOT, "cgi-bin"))
    os.makedirs(os.path.join(ROOT, "uploads"))

    with open(os.path.join(ROOT, "index.html"), "wb") as index:
        index.write(b"<html><body>ok</body></html>")

    shutil.copy("./www/cgi-bin/hello.py",
                os.path.join(ROOT, "cgi-bin", "hello.py"))
    os.chmod(os.path.join(ROOT, "cgi-bin", "hello.py"), 0o755)

    config = os.path.join(workspace, "test.conf")
    with open(config, "w") as handle:
        handle.write(
            "server {\n"
            "    listen 127.0.0.1:%d;\n"
            "    server_name localhost;\n"
            "    root %s;\n"
            "    index index.html;\n"
            "    client_max_body_size 10M;\n"
            "    location / {\n"
            "        root %s;\n"
            "        index index.html;\n"
            "        allowed_methods GET POST DELETE HEAD;\n"
            "    }\n"
            "}\n" % (PORT, ROOT, ROOT)
        )

    SERVER = subprocess.Popen(["./webserv", config],
                              stdout=subprocess.DEVNULL,
                              stderr=subprocess.DEVNULL)

    deadline = time.time() + 3
    while time.time() < deadline:
        try:
            sock = socket.create_connection((HOST, PORT), timeout=0.2)
            sock.close()
            break
        except socket.error:
            time.sleep(0.05)
    else:
        print("FAIL server startup")
        SERVER.terminate()
        SERVER.wait()
        shutil.rmtree(workspace)
        return 1

    try:
        run_test(
            "GET root",
            "200 OK",
            b"GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n",
            lambda data: status(data, 200))

        run_test(
            "HEAD root",
            "200 OK with no body",
            b"HEAD / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n",
            lambda data: status(data, 200) and b"\r\n\r\n" in data and
                         len(data.split(b"\r\n\r\n", 1)[1]) == 0)

        run_test(
            "POST fixed length",
            "201 Created",
            b"POST /created.bin HTTP/1.1\r\nHost: localhost\r\n"
            b"Content-Length: 11\r\nConnection: close\r\n\r\nhello world",
            lambda data: status(data, 201))

        sock = socket.create_connection((HOST, PORT), timeout=3)
        sock.sendall(
            b"POST /chunked.bin HTTP/1.1\r\nHost: localhost\r\n"
            b"Transfer-Encoding: chunked\r\nConnection: close\r\n\r\n"
            b"5\r\nhe")
        sock.sendall(b"llo\r\n6\r\n world\r\n0\r\n\r\n")
        chunked = sock.recv(4096)
        sock.close()
        elapsed = 0
        ok = status(chunked, 201)
        RESULTS.append(("POST chunked fragmente", "201 Created",
                        chunked[:200], elapsed, ok))
        print("PASS" if ok else "FAIL", "POST chunked fragmente")
        print("  Expected:", "201 Created")
        print("  Obtained:", repr(chunked[:200]))
        print("  Time: %.3fs" % elapsed)

        run_test(
            "Content-Length oversized",
            "413 Content Too Large",
            b"POST /created.bin HTTP/1.1\r\nHost: localhost\r\n"
            b"Content-Length: 99999999\r\nConnection: close\r\n\r\n",
            lambda data: status(data, 413))

        run_test(
            "Encoded traversal",
            "403 Forbidden",
            b"GET /%2e%2e/etc/passwd HTTP/1.1\r\nHost: localhost\r\n"
            b"Connection: close\r\n\r\n",
            lambda data: status(data, 403))

        run_test(
            "Duplicate Host",
            "400 Bad Request",
            b"GET / HTTP/1.1\r\nHost: one\r\nHost: two\r\n"
            b"Connection: close\r\n\r\n",
            lambda data: status(data, 400))

        run_test(
            "Ambiguous framing",
            "400 Bad Request",
            b"POST /created.bin HTTP/1.1\r\nHost: localhost\r\n"
            b"Content-Length: 4\r\nTransfer-Encoding: chunked\r\n"
            b"Connection: close\r\n\r\n",
            lambda data: status(data, 400))

        run_test(
            "CGI Python",
            "200 OK",
            b"GET /cgi-bin/hello.py HTTP/1.1\r\nHost: localhost\r\n"
            b"Connection: close\r\n\r\n",
            lambda data: status(data, 200))

        run_test(
            "DELETE file",
            "200 OK",
            b"DELETE /created.bin HTTP/1.1\r\nHost: localhost\r\n"
            b"Connection: close\r\n\r\n",
            lambda data: status(data, 200))

        # Pipelined HTTP requests on one connection.
        sock = socket.create_connection((HOST, PORT), timeout=3)
        sock.sendall(
            b"GET / HTTP/1.1\r\nHost: localhost\r\n\r\n"
            b"GET /index.html HTTP/1.1\r\nHost: localhost\r\n"
            b"Connection: close\r\n\r\n")
        pipelined = b""
        while True:
            try:
                data = sock.recv(65536)
                if not data:
                    break
                pipelined += data
            except socket.timeout:
                break
        sock.close()
        ok = pipelined.count(b"HTTP/1.1 200 OK") >= 2
        RESULTS.append(("Pipelining", "2 x 200 OK", pipelined[:200], 0,
                        ok))
        print("PASS" if ok else "FAIL", "Pipelining")
        print("  Expected:", "2 x 200 OK")
        print("  Obtained:", repr(pipelined[:200]))
        print("  Time: %.3fs" % 0)

        start = time.time()
        lock = threading.Lock()
        successes = [0]

        def worker():
            try:
                response = raw_request(
                    b"GET / HTTP/1.1\r\nHost: localhost\r\n"
                    b"Connection: close\r\n\r\n")
                with lock:
                    if status(response, 200):
                        successes[0] += 1
            except Exception:
                pass

        threads = [threading.Thread(target=worker) for _ in range(100)]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()

        elapsed = time.time() - start
        ok = successes[0] == 100
        RESULTS.append(("100 concurrent GET", "100 success",
                        ("%d success" % successes[0]).encode("ascii"),
                        elapsed, ok))
        print("PASS" if ok else "FAIL", "100 concurrent GET")
        print("  Expected:", "100 success")
        print("  Obtained:", successes[0], "success")
        print("  Time: %.3fs" % elapsed)

    finally:
        SERVER.terminate()
        SERVER.wait(timeout=3)
        shutil.rmtree(workspace)

    passed = sum(1 for item in RESULTS if item[4])
    print("\nSummary: %d/%d PASS" % (passed, len(RESULTS)))
    return 0 if passed == len(RESULTS) else 1


if __name__ == "__main__":
    raise SystemExit(main())
