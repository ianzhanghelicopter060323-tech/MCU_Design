"""Forward focused Windows console input to the classroom board over TCP."""

import argparse
import socket
import sys


def send_and_check(connection, data):
    connection.sendall(data)
    echo = bytearray()
    while len(echo) < len(data):
        chunk = connection.recv(len(data) - len(echo))
        if not chunk:
            raise ConnectionError("The board closed the connection before echoing the data.")
        echo.extend(chunk)
    if echo != data:
        raise ConnectionError(f"Unexpected echo from the board: {bytes(echo)!r}")


def forward_keyboard(connection):
    import msvcrt

    print("Focus this window and use the telegraph key. Enter = new line, Esc = quit.")
    column = 0
    while True:
        key = msvcrt.getwch()
        if key in ("\x00", "\xe0"):
            msvcrt.getwch()
            continue
        if key == "\x1b":
            print()
            return
        if not (" " <= key <= "~" or key in ("\r", "\b")):
            continue

        send_and_check(connection, key.encode("ascii"))
        if key == "\r":
            print()
            column = 0
        elif key == "\b":
            if column:
                print("\b \b", end="", flush=True)
                column -= 1
        else:
            print(key, end="", flush=True)
            column += 1


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--host", default="192.168.4.1")
    parser.add_argument("--port", type=int, default=5000)
    parser.add_argument("--text", help="Send one short ASCII test message and exit.")
    args = parser.parse_args()

    if args.text is None and (sys.platform != "win32" or not sys.stdin.isatty()):
        parser.error("Keyboard mode requires an interactive Windows console.")
    if args.text is not None and (
        not 1 <= len(args.text) <= 256
        or any(not " " <= key <= "~" for key in args.text)
    ):
        parser.error("--text requires 1 to 256 printable ASCII characters.")

    try:
        with socket.create_connection((args.host, args.port), timeout=5) as connection:
            connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            if args.text is None:
                forward_keyboard(connection)
            else:
                send_and_check(connection, args.text.encode("ascii"))
                print("TCP echo OK:", args.text)
    except OSError as error:
        print(f"\nTCP {args.host}:{args.port}: {error}", file=sys.stderr)
        return 1
    except KeyboardInterrupt:
        print()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
