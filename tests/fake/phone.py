"""Chromium on a simulated phone: answers what the app sends with am and input.

It knows one page, the "Checker", with a few texts. "Confirmed" appears a while
after a tap on "Check transaction". What it was asked to do is noted in <serial>.calls.
"""
import json
import os
import sys
import time

serial = os.environ["ANT_FAKE_SERIAL"]
base = os.path.join(os.environ["ANT_FAKE_DIR"], serial + ".")
OWN_TAB = 5
TABS = [
    (OWN_TAB, "https://site.test/tools", "Checker"),
    (7, "https://a.com/x?q=1", "Tab A"),
    (9, "https://b.org/", "Tab B"),
    (11, "https://a.com/{y}", "Tab A two"),
]


def read(name, otherwise):
    try:
        with open(base + name) as f:
            return json.load(f)
    except FileNotFoundError:
        return otherwise


def write(name, value):  # never half written, as others read it
    with open(base + name + ".new", "w") as f:
        json.dump(value, f)
    os.replace(base + name + ".new", base + name)


def show(url, title, tab=OWN_TAB):
    write("state", {"tab": tab, "foreground": True, "url": url, "title": title, "incognito": False})


def note(text):
    with open(base + "calls", "a") as f:
        f.write(text + "\n")


def reply(text):
    print('Broadcast completed: result=0, data="%s"' % text)


def start(args):
    url = args[args.index("-d") + 1]
    note("open " + url)
    # As on some phones, the title stays that of the blank page until the new one arrives.
    show(url, "about:blank")
    if url != "about:blank":
        write("tapped", 0)
        # The page loads while the app already goes on.
        sys.stdout.flush()
        if os.fork():
            return
        os.setsid()
        quiet = os.open(os.devnull, os.O_RDWR)
        for stream in range(3):
            os.dup2(quiet, stream)
        time.sleep(0.4)
        address = url.split("://")[1].rstrip("/")
        show(url, address)  # for a moment, or for good if the page has no title
        time.sleep(0.3)
        if "untitled" not in url:
            show(url, "Checker")


def switch(extras, text):
    note("tab " + " ".join("%s=%s" % e for e in sorted(extras.items())))
    if "id" in extras:
        found = [t for t in TABS if t[0] == int(extras["id"])]
    elif "number" in extras:
        found = TABS[int(extras["number"]) - 1:][:1]
    else:
        found = [t for t in TABS if text.lower() in (t[1] + " " + t[2]).lower()][int(extras.get("index", 1)) - 1:]
    if not found:
        return reply('error: no open tab has "%s" in its address or title' % text)
    tab, url, title = found[0]
    show(url, title, tab)
    reply("tab %d of %d, id %d" % (TABS.index(found[0]) + 1, len(TABS), tab))


def broadcast(args):
    command = args[args.index("-a") + 1].split(".")[-1]
    extras = {args[i + 1]: args[i + 2] for i, a in enumerate(args) if a in ("--es", "--ei")}
    text = extras.get("text", "")
    if command == "TABS":
        current = read("state", {"tab": OWN_TAB})["tab"]
        return reply(json.dumps([dict(number=i + 1, id=t[0], url=t[1], title=t[2], current=t[0] == current)
                                 for i, t in enumerate(TABS)]))
    if command == "TAB":
        return switch(extras, text)
    texts = ["Transaction hash", "Check transaction"]
    tapped = read("tapped", 0)
    if tapped and time.time() - tapped > 1:
        texts.append("Confirmed")
    known = any(text.lower() in t.lower() for t in texts)
    if command == "FIND":
        return reply('540,900 button "%s" area 100,850 to 980,950 (880x100)' % text if known
                     else 'error: "%s" was not found' % text)
    note(command.lower() + " " + text)
    if command == "TAP":
        if text == "Check transaction":
            write("tapped", time.time())
        reply("tap at 1,1: 20 ms, no drift" if known or not text else 'error: "%s" was not found' % text)
    elif command == "TYPE":
        reply("typing %d characters: 100 ms" % len(text))
    elif command == "SWIPE":
        reply("swipe up: 100 ms")
    else:
        reply('540,900 button "Check transaction" area 100,850 to 980,950 (880x100)')


tool, args = sys.argv[1], sys.argv[2:]
if tool == "input":
    note("key " + " ".join(args))
    show("https://site.test/tools", "Checker")
elif args[0] == "start":
    start(args)
else:
    broadcast(args)
