#!/usr/bin/env python3
"""Serve the project on localhost, for wasm/index.html.

    python3 wasm/serve.py [port]      then open http://localhost:8380/wasm/

(http.server's own server looks up the host's name when it starts,
which can stall; this one does not.)
"""
import functools
import http.server
import os
import socketserver
import sys


class Server(http.server.ThreadingHTTPServer):
    def server_bind(self):
        socketserver.TCPServer.server_bind(self)
        self.server_name = "localhost"
        self.server_port = self.server_address[1]


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".mjs": "text/javascript",
        ".wasm": "application/wasm",
    }


port = int(sys.argv[1]) if len(sys.argv) > 1 else 8380
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
handler = functools.partial(Handler, directory=root)
with Server(("127.0.0.1", port), handler) as httpd:
    print(f"serving {os.path.abspath(root)} at http://localhost:{port}/wasm/", flush=True)
    httpd.serve_forever()
