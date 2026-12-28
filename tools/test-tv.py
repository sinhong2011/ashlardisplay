"""Run with the built test-tv.exe and a temporary self-signed certificate and key."""
import base64
import hashlib
import socket
import ssl
import subprocess
import sys
from pathlib import Path


def frame(stream):
    op, length = stream.read(2)
    assert length & 128 and (length & 127) < 126
    mask = stream.read(4)
    data = stream.read(length & 127)
    return op, bytes(x ^ mask[i % 4] for i, x in enumerate(data))


def run(client, cert, key):
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert, key)
    digest = hashlib.sha256(ssl.PEM_cert_to_DER_cert(Path(cert).read_text())).hexdigest()
    with socket.socket() as server:
        server.bind(("127.0.0.1", 0))
        server.listen()
        server.settimeout(8)
        with subprocess.Popen([client, str(server.getsockname()[1]), digest]) as proc:
            conn, _ = server.accept()
            conn.settimeout(5)
            with ctx.wrap_socket(conn, server_side=True) as tls:
                assert not tls.recv(1), "mismatched pin must fail before sending application data"
            conn, _ = server.accept()
            conn.settimeout(5)
            with ctx.wrap_socket(conn, server_side=True) as tls, tls.makefile("rb") as stream:
                assert stream.readline() == b"GET /remote HTTP/1.1\r\n"
                headers = {}
                for line in stream:
                    if line == b"\r\n":
                        break
                    k, v = line.split(b":", 1)
                    headers[k.lower()] = v.strip()
                nonce = headers[b"sec-websocket-key"]
                accept = base64.b64encode(hashlib.sha1(nonce + b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11").digest())
                tls.sendall(b"HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n")
                tls.sendall(b"Connection: Upgrade\r\nSec-WebSocket-Accept: " + accept + b"\r\n\r\n\x01\x02ok")
                assert frame(stream) == (0x81, b"test")
                tls.sendall(b"\x89\x02hi")
                assert frame(stream) == (0x8A, b"hi")
                tls.sendall(b"\x80\x7e\x80\x00" + b"x" * 32768)
                assert proc.wait(timeout=7) == 0


if __name__ == "__main__":
    run(*sys.argv[1:])
