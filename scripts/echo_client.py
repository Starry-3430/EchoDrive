#!/usr/bin/env python3
"""Phase B client: exercise the EchoDrive echo server from Windows or Ubuntu.

    python scripts/echo_client.py 192.168.1.115 48080 --rounds 3

It checks, in order:
  1. connect from a non-LAN-local machine works at all
  2. a text line is echoed with the length kept intact
  3. several sequential connections each work (listen backlog / accept loop)
  4. an abrupt disconnect (RST-ish close) does not kill the server
  5. a large-ish payload survives (4 KiB, still one line)

No third party dependencies, no credentials, TCP only.
"""

import argparse
import socket
import struct
import sys
import time

PREFIX = b"ED-ECHO "  # bytes: every reply is read from a socket


def send_line(host: str, port: int, payload: bytes, timeout: float) -> bytes:
    with socket.create_connection((host, port), timeout=timeout) as sock:
        sock.settimeout(timeout)
        sock.sendall(payload + b"\n")
        data = b""
        while not data.endswith(b"\n"):
            chunk = sock.recv(4096)
            if not chunk:
                break
            data += chunk
    return data


def expect_echo(host: str, port: int, payload: bytes, timeout: float) -> bool:
    reply = send_line(host, port, payload, timeout)
    want_head = PREFIX + str(len(payload)).encode() + b" "
    ok = reply.startswith(want_head) and payload in reply
    if ok:
        print(f"  PASS  {len(payload)} bytes echoed")
    else:
        print(f"  FAIL  unexpected reply: {reply[:120]!r}")
    return ok


def main() -> int:
    parser = argparse.ArgumentParser(description="EchoDrive echo server client")
    parser.add_argument("host")
    parser.add_argument("port", nargs="?", type=int, default=48080)
    parser.add_argument("--rounds", type=int, default=3)
    parser.add_argument("--timeout", type=float, default=5.0)
    args = parser.parse_args()

    failures = 0
    print(f"target {args.host}:{args.port}\n")

    print("[1] single connection")
    started = time.time()
    try:
        reply = send_line(args.host, args.port, b"hello echodrive", args.timeout)
    except OSError as exc:
        print(f"  FAIL  connect failed: {exc}")
        return 1
    if reply.startswith(PREFIX):
        print(f"  PASS  handshake in {(time.time() - started) * 1000:.1f} ms")
    else:
        print(f"  FAIL  unexpected reply: {reply[:120]!r}")
        failures += 1

    print(f"\n[2] sequential connections ({args.rounds})")
    for i in range(args.rounds):
        payload = f"round-{i}".encode()
        if not expect_echo(args.host, args.port, payload, args.timeout):
            failures += 1

    print("\n[3] abrupt disconnect")
    try:
        sock = socket.create_connection((args.host, args.port), timeout=args.timeout)
        # struct linger is two ints on POSIX but two unsigned shorts on
        # Windows; the wrong size makes setsockopt fail with WSAEFAULT.
        linger = struct.pack("HH" if sys.platform == "win32" else "ii", 1, 0)
        sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, linger)
        sock.close()
        print("  PASS  closed without reading the reply")
    except OSError as exc:
        print(f"  FAIL  could not open the socket: {exc}")
        failures += 1

    if not expect_echo(args.host, args.port, b"still alive?", args.timeout):
        failures += 1

    print("\n[4] 4 KiB line")
    if not expect_echo(args.host, args.port, b"x" * 4096, args.timeout):
        failures += 1

    print(f"\nRESULT: {failures} failure(s)")
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
