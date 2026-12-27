"""Reports the open page of each simulated phone, as PageReporter in Chromium does.

Writes the port of each phone to <serial>.port. Ends when its input is closed.
"""
import os
import socket
import sys
import threading
import time

folder = os.environ["ANT_FAKE_DIR"]


def follow(connection, serial):
    last, sent = None, 0
    try:
        while True:
            try:
                with open(os.path.join(folder, serial + ".state")) as f:
                    state = f.read()
            except FileNotFoundError:
                state = ""
            # Again after a while, as Chromium does. The app reconnects if it hears nothing.
            if state and (state != last or time.monotonic() - sent > 8):
                connection.sendall(state.encode() + b"\n")
                last, sent = state, time.monotonic()
            time.sleep(0.02)
    except OSError:
        connection.close()


def listen(server, serial):
    while True:
        connection, _ = server.accept()
        threading.Thread(target=follow, args=(connection, serial), daemon=True).start()


for number in range(1, 5):
    name = "FAKE%d" % number
    s = socket.create_server(("127.0.0.1", 0))
    with open(os.path.join(folder, name + ".port"), "w") as f:
        f.write("%d\n" % s.getsockname()[1])
    threading.Thread(target=listen, args=(s, name), daemon=True).start()
print("ready", flush=True)
sys.stdin.read()
