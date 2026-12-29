#!/usr/bin/env python3
"""Tests loops on a real phone: tests/on-phone.py [serial]

The phone must be connected and unlocked, with the custom Chromium installed.
This starts a copy of Ant Manager with settings of its own, so your loops and
settings are not touched, and shows the page in examples/page on the phone.
It closes the tabs that it opened. Stop your own loops on the phone first.
"""
import glob
import json
import os
import re
import secrets
import shutil
import socket
import subprocess
import sys
import threading
import tempfile
import time
import urllib.error
import urllib.parse
import urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
APP = os.path.join(ROOT, "build", "ant-manager")
BROADCAST = "am broadcast -f 0x10000000 -a org.chromium.chrome.browser."
PAGE = "http://localhost:8123/?%d" % time.time()  # so that Chromium takes no old copy
NOTES = "/tmp/ant-example.txt"  # where the examples write; the tests use a file of their own


def adb(*args):
    return subprocess.run(["adb", *args], capture_output=True, text=True, timeout=30).stdout


def choose_phone():
    phones = [line.split()[0] for line in adb("devices").splitlines()[1:] if line.split()[1:2] == ["device"]]
    if len(sys.argv) > 1:
        if sys.argv[1] not in phones:
            sys.exit("This phone is not connected.")
        return sys.argv[1]
    if len(phones) != 1:
        sys.exit("No phone is connected." if not phones else "Several phones are connected. Add the serial of one.")
    return phones[0]


def variable_is(name, compare, text):
    return [{"type": "if", "check": "variable", "name": name, "compare": compare, "text": text, "seconds": 5},
            {"type": "else"}, {"type": "end_if"}]


def set_variable(name, text, source="text"):
    return {"type": "set", "name": name, "from": source, "text": text, "seconds": 10}


OPEN = {"type": "open", "text": PAGE, "seconds": 30}
# What a variable is compared to, and in which of 3 rounds they are equal.
COMPARED = [
    ([], "title", "loop test page", "yyy"),
    ([], "title", "Example", "nnn"),
    ([], "url", PAGE, "yyy"),
    ([], "round", "2", "nyn"),
    ([set_variable("n", "5")], "n", "5.0", "yyy"),
    ([], "n", "6", "nnn"),
    ([set_variable("color", "Blue"), set_variable("other", "blue")], "color", "{other}", "yyy"),
    ([set_variable("other", "red")], "color", "{other}", "nnn"),
    ([], "color", "", "nnn"),
    ([set_variable("nothing", "")], "nothing", "", "yyy"),
    ([set_variable("count", "1", "add")], "count", "{round}", "yyy"),
    ([set_variable("out", "printf hello", "command")], "out", "hello", "yyy"),
]


class Phone:
    def __init__(self, serial, folder):
        self.serial, self.folder = serial, folder
        self.key = secrets.token_hex(16)
        with socket.create_server(("127.0.0.1", 0)) as s:
            self.port = s.getsockname()[1]
        self.failed = 0

    def api(self, path, method="GET"):
        request = urllib.request.Request("http://127.0.0.1:%d/api/%s" % (self.port, path), method=method,
                                         headers={"X-API-Key": self.key})
        try:
            return json.load(urllib.request.urlopen(request, timeout=60))
        except urllib.error.HTTPError as e:
            return json.load(e)

    def save(self, name, steps, rounds=1):
        with open(os.path.join(self.folder, "config/ant_manager/loops", name + ".json"), "w") as f:
            json.dump({"name": name, "rounds": rounds, "pause": 1, "steps": steps}, f)

    def run(self, name, rounds, limit=240):
        """Returns the results of the steps in each round, and what it says in the end."""
        here = "devices/%s/loop" % urllib.parse.quote(self.serial)
        r = self.api(here + "/start?" + urllib.parse.urlencode({"name": name, "rounds": rounds}), "POST")
        if not r.get("ok"):
            return [], str(r.get("error"))
        seen, end = {}, time.time() + limit
        while True:
            s = self.api(here)["status"]
            seen[s["round"]] = s["results"]
            if not s["running"]:
                return [seen.get(i + 1, []) for i in range(rounds)], s["doing"]
            if time.time() > end:
                self.api(here + "/stop", "POST")
                return [], "it took more than %d s" % limit
            time.sleep(0.1)

    def check(self, what, good, detail=""):
        self.failed += not good
        print("%s %s%s" % ("ok  " if good else "FAIL", what, "" if good or not detail else ": %s" % (detail,)), flush=True)

    def finished(self, name, rounds, doing):
        good = bool(rounds) and all(rounds) and doing.startswith("Finished")
        self.check(name + " finishes", good, doing)
        return good

    def notes(self):
        try:
            with open(os.path.join(self.folder, "notes")) as f:
                return f.read().splitlines()
        except FileNotFoundError:
            return []

    # ---- the tests

    def variables(self):
        steps, places = [OPEN], []
        for before, name, text, equal in COMPARED:
            steps += before
            for compare in ("is", "not"):
                places.append((len(steps), name, compare, text, equal))
                steps += variable_is(name, compare, text)
        self.save("Variables", steps, 3)
        rounds, doing = self.run("Variables", 3)
        if not self.finished("Variables", rounds, doing):
            return
        for at, name, compare, text, equal in places:
            got = "".join(r[at][:1] for r in rounds)
            want = equal if compare == "is" else equal.translate(str.maketrans("yn", "ny"))
            self.check('%s is %sequal to "%s"' % (name, "" if compare == "is" else "not ", text), got == want, got)

    def tabs(self):
        self.save("Tabs", [
            OPEN,
            {"type": "tab", "from": "number", "index": 1, "seconds": 15},
            {"type": "tab", "from": "text", "text": "loop test page", "index": 1, "seconds": 15},
            {"type": "wait_page", "text": "localhost:8123", "seconds": 10},
            set_variable("site", "localhost:8123"),
            {"type": "tab", "from": "text", "text": "{site}", "index": 1, "seconds": 15},
            {"type": "rerun", "count": 1},
        ])
        rounds, doing = self.run("Tabs", 1)
        if self.finished("Switching tabs", rounds, doing):
            self.check("the loop reran once", "rerun 1 time" in doing, doing)
        self.save("Missing tab", [{"type": "tab", "from": "text", "text": "nowhere.example", "index": 1, "seconds": 5}])
        doing = self.run("Missing tab", 1)[1]
        self.check("a tab that isn't open fails", "no open tab" in doing, doing)

    def close_tab(self):
        """Closes the page's tab, and only that. The next page then gets a new tab."""
        own = PAGE + "&close"  # other tabs can have the page of the other tests
        self.save("Close tab", [
            {**OPEN, "text": own},
            {"type": "close_tab", "from": "text", "text": own, "index": 1},
            {"type": "if", "check": "page", "text": own, "seconds": 0},
            {"type": "else"},
            {"type": "end_if"},
        ])
        # Those with the test page don't count: Chromium replaces the one of the loop before.
        before = [t for t in self.open_tabs() if ":8123/" not in t["url"]]
        rounds, doing = self.run("Close tab", 2)
        if self.finished("Closing a tab", rounds, doing):
            self.check("another tab is shown", all(r[2] == "no" for r in rounds), rounds)
            now = self.open_tabs()
            self.check("the tab is gone", all(t["url"] != own for t in now), len(now))
            self.check("the others are still open", {t["id"] for t in before} <= {t["id"] for t in now}, len(now))

    def tab_ids(self):
        """Tabs of their own for addresses with a tab ID, which are closed by it."""
        first, second = PAGE + "&first", PAGE + "&second"
        by_id = lambda kind, name: {"type": kind, "from": "id", "text": name, "seconds": 15}
        self.save("Tab IDs", [
            OPEN,
            {**OPEN, "text": first, "tab_id": "first"},
            {**OPEN, "text": second, "tab_id": "second"},
            by_id("tab", "first"),
            {"type": "wait_page", "text": first, "seconds": 10},
            by_id("close_tab", "second"),
            {"type": "wait_page", "text": first, "seconds": 5},  # still the open one
            {"type": "name_tab", "text": "again"},  # another ID for the open one
            by_id("close_tab", "again"),
            {"type": "if", "check": "tab", "from": "id", "text": "first"},
            {"type": "else"},
            {"type": "end_if"},
        ])
        before = {t["id"] for t in self.open_tabs() if ":8123/" not in t["url"]}
        rounds, doing = self.run("Tab IDs", 2)
        if self.finished("Tabs with IDs", rounds, doing):
            now = self.open_tabs()
            self.check("their IDs are gone", all(r[9] == "no" for r in rounds), rounds)
            self.check("both are closed", all(t["url"] not in (first, second) for t in now), len(now))
            self.check("the others are still open", before <= {t["id"] for t in now}, len(now))

    def if_tab(self):
        """Looks for tabs by address, title and number, without showing or closing one."""
        def look(check, by, text="", number=1):
            return [{"type": "if", "check": check, "from": by, "text": text, "index": number}, {"type": "end_if"}]
        self.save("If tab", [OPEN] + look("tab", "text", "localhost:8123") + look("tab", "text", "LOOP TEST page")
                  + look("tab", "text", "nowhere.example") + look("not_tab", "text", "nowhere.example")
                  + look("tab", "number") + look("tab", "number", number=1000))
        before = {t["id"] for t in self.open_tabs() if ":8123/" not in t["url"]}
        rounds, doing = self.run("If tab", 1)
        if self.finished("Looking for tabs", rounds, doing):
            self.check("it finds those that are open", rounds[0][1::2] == ["yes", "yes", "no", "yes", "yes", "no"], rounds)
            self.check("no tab was closed", before <= {t["id"] for t in self.open_tabs()})

    def keyboard(self):
        """Scrolls while the keyboard is open, which covers the place where swipes usually start."""
        self.save("Keyboard", [
            OPEN,
            {"type": "tap", "text": "Close offer", "on_fail": "skip"},  # a pop-up, at random
            {"type": "tap", "text": "Your name"},
            {"type": "type", "text": "Asha"},
            {"type": "tap", "text": "Load more"},
            {"type": "wait_text", "text": "Item 20", "seconds": 10},
        ])
        rounds, doing = self.run("Keyboard", 3)
        self.finished("Scrolling with the keyboard open", rounds, doing)

    def open_tabs(self):
        reply = adb("-s", self.serial, "shell", BROADCAST + "TABS")
        start = reply.find('data="[')
        return json.loads(reply[start + 6:reply.rindex('"')]) if start >= 0 else []

    def clean_up(self, before):
        """Closes the test pages that weren't open before."""
        for tab in self.open_tabs():
            if tab["id"] not in before and re.match(r"http://(localhost|127\.0\.0\.1):8123/", tab["url"]):
                adb("-s", self.serial, "shell", BROADCAST + "CLOSE_TAB --ei id %d" % tab["id"])

    def loops(self):
        """A loop that runs another one, and waits for it."""
        self.save("Inner", [OPEN, {"type": "tap", "text": "Close offer", "on_fail": "skip"},  # a pop-up, at random
                            set_variable("log", "{log}{round}"), {"type": "tap", "text": "Your name"},
                            {"type": "swipe", "direction": "up", "count": 1}], 2)
        run = {"type": "loop", "text": "Inner"}
        steps = [set_variable("log", ""), run, set_variable("log", "{log}!")]
        at = len(steps)
        self.save("Outer", steps + variable_is("log", "is", "12!"), 2)
        rounds, doing = self.run("Outer", 2)
        if self.finished("A loop in a loop", rounds, doing):
            self.check("it waits for all rounds of the other loop", all(r[at] == "yes" for r in rounds), rounds)
        self.save("Inner", [{"type": "tab", "from": "text", "text": "nowhere.example", "index": 1, "seconds": 5}])
        self.save("Outer", [dict(run, on_fail="skip"), {"type": "swipe", "direction": "up", "count": 1}])
        rounds, doing = self.run("Outer", 1)
        self.check("it can be skipped when it fails", rounds == [["skipped", "done"]], doing)

    def serial_no(self):
        """The serial number, in commands that reach the phone with it."""
        note = os.path.join(self.folder, "serial")
        ask = 'adb -s "$ANT_SERIAL_NO" shell getprop ro.product.model'
        steps = [{"type": "command", "text": 'printf %%s "$ANT_SERIAL_NO" > "%s"' % note, "seconds": 10},
                 set_variable("model", ask, "command"), set_variable("printed", 'echo "$ANT_SERIAL_NO"', "command")]
        at = len(steps)
        steps += variable_is("printed", "is", "{serial_no}")
        steps += variable_is("model", "is", adb("-s", self.serial, "shell", "getprop ro.product.model").strip())
        steps += [{"type": "if", "check": "command", "text": '[ "$ANT_SERIAL_NO" = "%s" ]' % self.serial, "seconds": 10},
                  {"type": "end_if"}]
        self.save("Serial number", steps)
        rounds, doing = self.run("Serial number", 1)
        if not self.finished("serial_no in commands", rounds, doing):
            return
        with open(note) as f:
            self.check("Run a command gets the serial number", f.read() == self.serial)
        self.check("Set a variable gets the same as {serial_no}", rounds[0][at] == "yes", rounds)
        self.check("adb in a command reaches this phone", rounds[0][at + 3] == "yes", rounds)
        self.check("If gets it in a command", rounds[0][at + 6] == "yes", rounds)

    def reading(self):
        """Reads from the page, closes the pop-up, stops itself, and looks at the battery."""
        self.save("Reading", [  # the price first, as filling in the form can scroll it away
            OPEN, {"type": "wait_text", "text": "Count me"},
            set_variable("price", "Price", "page"), {"type": "tap", "text": "Your name"}, {"type": "type", "text": "Asha"}, {"type": "tap", "text": "Send form"},
            {"type": "wait_text", "text": "Thank you", "seconds": 10},
            set_variable("who", "Thank you,", "page"),
            *variable_is("who", "is", "Asha!"), *variable_is("price", "is", "25.00 EUR"),
            {"type": "if", "check": "battery", "text": "1"}, {"type": "end_if"},
            {"type": "wait_battery", "text": "1", "seconds": 5}, {"type": "stop"}, {"type": "swipe", "direction": "up", "count": 1},
        ], 1)
        path = os.path.join(self.folder, "config/ant_manager/loops/Reading.json")
        with open(path) as f:
            loop = json.load(f)
        with open(path, "w") as f:
            json.dump(dict(loop, popups=["Close offer"]), f)
        for i in range(4):  # the pop-up comes at random
            rounds, doing = self.run("Reading", 1)
            r = rounds[0] if rounds else []
            self.check("Reading, pop-ups and stop, run %d" % (i + 1), "Stopped by step 18" in doing, doing)
            if "Stopped by" in doing:
                self.check("the text next to a label is read", r[8] == "yes", r)
                self.check("a value in an element of its own is read", r[11] == "yes", r)
                self.check("the battery isn't below 1%", r[14] == "no", r)
        self.save("Fails", [OPEN, {"type": "tap", "text": "Close offer", "on_fail": "skip"},
                            {"type": "tab", "from": "text", "text": "nowhere.example", "index": 1, "seconds": 5}])
        self.run("Fails", 1)
        with open(os.path.join(self.folder, "data/ant_manager/runs/runs.json")) as f:
            last = json.load(f)[-1]
        picture = os.path.join(self.folder, "data/ant_manager/runs", last["id"] + ".jpg")
        self.check("a failure is in the history, with a picture",
                   last["result"] == "failed" and last["picture"] and os.path.getsize(picture) > 10000, last)

    def areas(self):
        """Taps random points in a button, chosen by its area only."""
        self.save("Areas", [OPEN, {"type": "wait_text", "text": "Count me"}, {"type": "tap", "text": "Close offer", "on_fail": "skip"},
                            {"type": "tap", "text": "Count me"}, {"type": "wait_text", "text": "Counted"}])
        rounds, doing = self.run("Areas", 1)
        if not self.finished("Opening the page for areas", rounds, doing):
            return
        shown = adb("-s", self.serial, "shell", BROADCAST + "LIST")
        found = re.search(r'button "Count me" area (\d+),(\d+) to (\d+),(\d+)', shown)
        if not found:
            return self.check("the button is on the screen", False, shown)
        x, y, right, bottom = map(int, found.groups())
        area = {"type": "tap_area", "x": x, "y": y, "width": right - x, "height": bottom - y}
        before = [set_variable("n", "Counted", "page"), set_variable("n", "4", "add")]
        after = [{"type": "wait", "seconds": 1}, set_variable("now", "Counted", "page")]
        for what, step in ("an element", dict(area, element="button")), ("a frame", area):
            self.save("Areas", before + [step] * 4 + after + variable_is("now", "is", "{n}"))
            rounds, doing = self.run("Areas", 1)
            self.check("every tap in the area of %s arrives" % what, bool(rounds) and rounds[0][8] == "yes", (rounds, doing))
        self.save("Areas", [dict(area, element="link")])
        doing = self.run("Areas", 1)[1]
        self.check("another kind of element is not tapped", "there is no link" in doing, doing)

    def ids(self):
        """Taps elements by their ids, in pages that are loaded again. Needs a Chromium that has them."""
        def shown():
            lines = adb("-s", self.serial, "shell", BROADCAST + "LIST --ez all true")
            return re.findall(r'(\S+(?: \S+)?) "([^"\n]*)" area .* id ([0-9a-f]{8}(?:-\d+)?)"?\r?$', lines, re.M)
        opened = [OPEN, {"type": "wait_text", "text": "Count me"}, {"type": "tap", "text": "Close offer", "on_fail": "skip"}]
        self.save("Ids", opened)
        rounds, doing = self.run("Ids", 1)
        if not self.finished("Opening the page for ids", rounds, doing):
            return
        before = shown()
        if not before:
            print("skip ids: this Chromium doesn't have them")
            return
        ids = [e[2] for e in before]
        self.check("every id is there once", len(set(ids)) == len(ids), before)
        by_name = {e[1]: e[2] for e in before}
        self.run("Ids", 1)
        again = {e[1]: e[2] for e in shown()}
        page = [n for n in ("Surprise link", "Count me", "Send form") if n in by_name]
        self.check("they are the same after loading the page again", len(page) == 3 and all(by_name[n] == again.get(n) for n in page),
                   (by_name, again))
        # "Counted" is only there after the first tap. The number is read before and after a tap by id.
        steps = [{"type": "tap_element", "id": by_name["Count me"]}, set_variable("n", "Counted", "page"), set_variable("n", "1", "add"),
                 {"type": "tap_element", "id": by_name["Count me"]}, {"type": "wait", "seconds": 1}, set_variable("now", "Counted", "page")]
        self.save("Ids", steps + variable_is("now", "is", "{n}"))
        rounds, doing = self.run("Ids", 2)
        self.check("tapping by id arrives", len(rounds) == 2 and all(r[6] == "yes" for r in rounds), (rounds, doing))
        # "Your name" is there, and the other id never is.
        def if_id(check, i):
            return [{"type": "if", "check": check, "id": i, "seconds": 2}, {"type": "wait", "seconds": 0}, {"type": "else"}, {"type": "end_if"}]
        self.save("Ids", if_id("element", by_name["Your name"]) + if_id("not_element", by_name["Your name"])
                  + if_id("element", "deadbeef") + if_id("not_element", "deadbeef"))
        rounds, doing = self.run("Ids", 1)
        self.check("If finds out whether an id is there", bool(rounds) and rounds[0][::4] == ["yes", "no", "no", "yes"], (rounds, doing))
        self.save("Ids", [{"type": "tap_element", "id": "deadbeef"}])
        doing = self.run("Ids", 1)[1]
        self.check("an id that isn't there fails", "no element with the id" in doing, doing)

    def screen(self):
        """Chromium keeps the screen on while a loop runs, and no longer. Needs a Chromium that can."""
        def held():
            return "SCREEN_BRIGHT_WAKE_LOCK 'Chromium:Awake'" in re.sub(" +", " ", adb("-s", self.serial, "shell", "dumpsys power"))
        if "awake for" not in adb("-s", self.serial, "shell", BROADCAST + "AWAKE --ei seconds 0"):
            print("skip screen: this Chromium can't keep it on")
            return
        time.sleep(1)
        before = held()
        self.save("Screen", [OPEN, OPEN, {"type": "wait", "seconds": 6}])  # in the same tab
        seen = []
        looking = threading.Thread(target=lambda: (time.sleep(3), seen.append(held())))
        looking.start()
        rounds, doing = self.run("Screen", 1)
        looking.join()
        time.sleep(3)
        after = held()
        self.check("the screen is kept on during a loop only", (before, seen, after) == (False, [True], False), (before, seen, after, doing))

    def examples(self):
        names = {}
        for path in glob.glob(os.path.join(ROOT, "examples/loops/Example *.json")):
            with open(path) as f:
                loop = json.loads(f.read().replace(NOTES, os.path.join(self.folder, "notes")))
            names[int(loop["name"].split()[1])] = loop["name"]
            self.save(loop["name"], loop["steps"], loop["rounds"])

        rounds, doing = self.run(names[8], 4)
        if self.finished(names[8], rounds, doing):
            self.check("the pop-up is noted correctly",
                       all((r[1] == "skipped") == (r[3] == "done") != (r[5] == "done") for r in rounds), rounds)
            self.check("it swipes in every second round", [r[12] for r in rounds] == ["", "done", "", "done"], rounds)
            self.check("the commands ran", sum("the file is there" in n for n in self.notes()) == 4, self.notes())

        rounds, doing = self.run(names[9], 3)
        if self.finished(names[9], rounds, doing):
            self.check("each result has its sound",
                       all((r[4] == "yes") == (r[5] == "done") != (r[7] == "done") for r in rounds), rounds)

        before = len(self.notes())
        rounds, doing = self.run(names[10], 6)
        if self.finished(names[10], rounds, doing):
            passed, want = 0, []
            for i, r in enumerate(rounds):
                passed += r[9] == "yes"
                if passed >= 2:
                    want.append("round %d: %s, %d passed" % (i + 1, ["Asha", "Ben", "Chloe"][i % 3], passed))
            self.check("names and counts are right", self.notes()[before:] == want, self.notes()[before:])


def main():
    if not os.path.exists(APP):
        sys.exit("Build Ant Manager first, with ./build.sh")
    serial = choose_phone()
    if "mDreamingLockscreen=true" in adb("-s", serial, "shell", "dumpsys window"):
        sys.exit("Unlock the phone first.")
    folder = tempfile.mkdtemp(prefix="ant-test-")
    phone = Phone(serial, folder)
    os.makedirs(os.path.join(folder, "config/ant_manager/loops"))
    with open(os.path.join(folder, "config/ant_manager/config.json"), "w") as f:
        json.dump({"host": "127.0.0.1", "port": phone.port, "api_key": phone.key, "sound": False}, f)
    env = dict(os.environ, **{"XDG_%s_HOME" % k.upper(): os.path.join(folder, k) for k in ("config", "data", "cache")})
    started, before = [], None
    try:
        adb("-s", serial, "reverse", "tcp:8123", "tcp:8123")
        with socket.socket() as s:
            served = s.connect_ex(("127.0.0.1", 8123)) == 0  # by examples/start-test-page.sh
        if not served:
            started.append(subprocess.Popen([sys.executable, "-m", "http.server", "8123", "--bind", "127.0.0.1"],
                                            cwd=os.path.join(ROOT, "examples/page"),
                                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL))
        started.append(subprocess.Popen([APP, "--headless"], env=env, stdout=subprocess.DEVNULL))
        for _ in range(100):  # until it knows the phone
            time.sleep(0.2)
            try:
                if serial in json.dumps(phone.api("devices")):
                    break
            except OSError:
                pass
        time.sleep(2)
        before = {t["id"] for t in phone.open_tabs()}
        phone.variables()
        phone.tabs()
        phone.close_tab()
        phone.tab_ids()
        phone.if_tab()
        phone.keyboard()
        phone.loops()
        phone.serial_no()
        phone.reading()
        phone.areas()
        phone.ids()
        phone.screen()
        phone.examples()
    finally:
        for p in started:
            p.terminate()
            p.wait()
        if before is not None:
            phone.clean_up(before)
        if not served:
            adb("-s", serial, "reverse", "--remove", "tcp:8123")
        shutil.rmtree(folder)
    print("All tests passed." if not phone.failed else "%d failed." % phone.failed)
    return phone.failed != 0


if __name__ == "__main__":
    sys.exit(main())
