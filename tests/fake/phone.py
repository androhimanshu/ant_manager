"""Chromium on a simulated phone: answers what the app sends with am and input.

It knows one page, the "Checker", with a few texts. "Confirmed" appears a while
after a tap on "Check transaction". Addresses with "popup" show two pop-ups, one after
the other, that nothing can be tapped behind. What it was asked to do is noted in <serial>.calls.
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


# Chromium before it had ids leaves them out.
ID = "" if os.path.exists(base + "noids") else " id %s"
if not ID:
    ID = "%.0s"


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
    tab, opened = OWN_TAB, read("opened", [])
    if "create_new_tab" in args:
        tab = 100 + len(opened)
        note("new tab %d" % tab)
        opened.append([tab, url, ""])
    elif "REUSE_TAB_MATCHING_ID" in args:
        tab = int(args[args.index("REUSE_TAB_MATCHING_ID") + 1])
    write("opened", [[t[0], url if t[0] == tab else t[1], t[2]] for t in opened])
    # As on some phones, the title stays that of the blank page until the new one arrives.
    show(url, "about:blank", tab)
    if url != "about:blank":
        write("tapped", 0)
        write("popups", ["No thanks", "Close offer"] if "popup" in url else [])
        write("captcha", [url, time.time()] if "captcha" in url else [])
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
        show(url, address, tab)  # for a moment, or for good if the page has no title
        time.sleep(0.3)
        if "untitled" not in url:
            show(url, "Checker", tab)


def tabs():
    closed = read("closed", [])
    return [t for t in TABS + [tuple(t) for t in read("opened", [])] if t[0] not in closed]


def switch(extras, text, close=False):
    TABS = tabs()
    note(("close_tab " if close else "tab ") + " ".join("%s=%s" % e for e in sorted(extras.items())))
    if "id" in extras:
        found = [t for t in TABS if t[0] == int(extras["id"])]
    elif "number" in extras:
        found = TABS[int(extras["number"]) - 1:][:1]
    else:
        found = [t for t in TABS if text.lower() in (t[1] + " " + t[2]).lower()][int(extras.get("index", 1)) - 1:]
    if not found and "id" in extras:
        return reply("error: there is no such tab, %d are open" % len(TABS))
    if not found:
        return reply('error: no open tab has "%s" in its address or title' % text)
    tab, url, title = found[0]
    place = "tab %d of %d, id %d" % (TABS.index(found[0]) + 1, len(TABS), tab)
    if close:
        write("closed", read("closed", []) + [tab])
        if read("state", {"tab": OWN_TAB})["tab"] == tab:
            left = tabs()[0]
            show(left[1], left[2], left[0])
        return reply("closed " + place)
    show(url, title, tab)
    reply(place)


def broadcast(args):
    command = args[args.index("-a") + 1].split(".")[-1]
    extras = {args[i + 1]: args[i + 2] for i, a in enumerate(args) if a in ("--es", "--ei")}
    text = extras.get("text", "")
    if command == "AWAKE":  # noted elsewhere, as every loop does it
        with open(base + "awake", "a") as f:
            f.write(extras["seconds"] + "\n")
        return reply("awake for %s s" % extras["seconds"])
    if command == "WAIT":  # the second time, it is done
        if read("asked", 0):
            return reply("tap at 1,1: 20 ms, no drift, swipes: 9")
        write("asked", 1)
        return reply("working " + extras["number"])
    if command == "TAP" and text == "Far down":
        note("tap Far down")
        write("asked", 0)
        return reply("working 17")
    if command == "TABS":
        current = read("state", {"tab": OWN_TAB})["tab"]
        return reply(json.dumps([dict(number=i + 1, id=t[0], url=t[1], title=t[2], current=t[0] == current)
                                 for i, t in enumerate(tabs())]))
    if command == "TAB":
        return switch(extras, text)
    if command == "CLOSE_TAB":
        return switch(extras, text, close=True)
    if command == "AT":  # "Price" and its value are next to each other
        x, y = int(extras["x"]), int(extras["y"])
        if 100 <= x < 980 and 850 <= y < 950:
            return reply('button "Check transaction"' + ID % "1f0c9a3e")
        if 500 <= x < 780 and 1200 <= y < 1300:  # its left half is covered
            return reply('text "On top" (not a button)' if x < 640 else "button with no name" + ID % "00aa11bb-2")
        beside = 860 < int(extras["y"]) < 940 and 1000 < int(extras["x"]) < 1080
        return reply('text "$25.00" (not a button)' if beside else "page background (not a button)")
    if "element" in extras and ID != "%.0s":
        if command == "TAP":
            note("tap element " + extras["element"])
        if extras["element"] == "cafe0001":  # appears a while after it is first looked for
            since = read("appears", 0) or time.time()
            write("appears", since)
            if time.time() - since < 1.5:
                return reply("error: there is no element with the id cafe0001")
        known = extras["element"] in ("cafe0001", "1f0c9a3e", "00aa11bb-2", "5e5e5e5e")
        if command == "FIND" and known:
            return reply('540,900 button "Check transaction" area 100,850 to 980,950 (880x100)' + ID % extras["element"])
        return reply("tap at 1,1: 20 ms, no drift" if known else "error: there is no element with the id " + extras["element"])
    if "element" in extras:
        return reply("error: x and y must be screen pixels inside the Chromium window")
    # "soon": it goes away after 2 s. "ticked": it stays, but is ticked. "told": it only says that it is done. Otherwise it stays.
    captcha, since = read("captcha", []) or ("", 0)
    if "soon" in captcha and time.time() - since > 2:
        captcha = ""
    if command == "FIND" and text == "You are verified":
        if "told" in captcha and time.time() - since > 2:
            return reply('0,0 text "You are verified" area 0,0 to 1,1 (1x1) (hidden)')
        return reply('error: "You are verified" was not found')
    popups = read("popups", [])
    texts = popups[:1] + ["Transaction hash", "Check transaction", "Balance: 12.50 EUR", "Price", "Your address: 203.0.113.7",
                          "Close offer details"]
    tapped = read("tapped", 0)
    if tapped and time.time() - tapped > 1:
        texts.append("Confirmed")
    found = [t for t in texts if t.lower() == text.lower()] + [t for t in texts if text.lower() in t.lower()]
    known = bool(found)
    if command == "FIND":
        top = 850 if not found or found[0] == "Price" else 1850
        return reply('540,%d button "%s" area 100,%d to 980,%d (880x100)' % (top + 50, found[0], top, top + 100) if known
                     else 'error: "%s" was not found' % text)
    if command != "LIST":  # it looks for CAPTCHAs before many steps
        note(command.lower() + " " + (text or "%s,%s" % (extras["x"], extras["y"]) if command == "TAP" else text))
    if command == "TAP" and popups and text:
        if text.lower() != popups[0].lower():
            return reply("error: cannot reach it, it stays covered")
        write("popups", popups[1:])
    if command == "TAP":
        if text == "Check transaction":
            write("tapped", time.time())
        reply("tap at 1,1: 20 ms, no drift" if known or not text else 'error: "%s" was not found' % text)
    elif command == "TYPE":
        reply("typing %d characters: 100 ms" % len(text))
    elif command == "SWIPE":
        reply("swipe up: 100 ms")
    else:
        box = '200,500 button "I\'m not a robot" area 150,450 to 250,550 (100x100)' + ID % "0b0b0b0b" + '\n' if captcha else ""
        if "ticked" in captcha and time.time() - since > 2:
            box = box.replace("button", "checkbox").replace("(100x100)", "(100x100) (selected)")
        if "mention" in captcha:
            box = box.replace("button", "link").replace("I'm", "How to prove that you are")
        reply(box + '540,900 button "Check transaction" area 100,850 to 980,950 (880x100)' + ID % "1f0c9a3e" + '\n'
              '700,1250 button with no name area 500,1200 to 780,1300 (280x100)' + ID % "00aa11bb-2" + '\n'
              '540,3050 link with no name area 100,3000 to 980,3100 (880x100) (off screen, swipe up)' + ID % "5e5e5e5e")


tool, args = sys.argv[1], sys.argv[2:]
if tool == "input":
    note("key " + " ".join(args))
    show("https://site.test/tools", "Checker")
elif args[0] == "start":
    start(args)
else:
    broadcast(args)
