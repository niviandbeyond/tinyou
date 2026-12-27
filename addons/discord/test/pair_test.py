"""The USB step, with a pretend cable (a pty), a pretend systemctl and a pretend screen."""
import json
import os
import pty
import subprocess
import sys
import tempfile
import threading
import time
import tty

HERE = os.path.dirname(os.path.abspath(__file__))
CODE = "tinyou:abcdefgh." + "K" * 43
bad = 0


def ok(x, what):
    global bad
    bad += not x
    if not x:
        print("FAILED", what)


def run(answers, confirm=True):
    root = tempfile.mkdtemp()
    os.makedirs(root + "/opt/tinyou"); os.makedirs(root + "/bin"); os.makedirs(root + "/run/tinyou")
    open(root + "/opt/tinyou/tinyou_link.py", "w").close()
    with open(root + "/bin/systemctl", "w") as f:
        f.write(f'#!/bin/sh\necho "$@" >> {root}/did\n' + (f'[ "$1" = restart ] && (sleep 1; echo x > {root}/run/tinyou/status.json) &\n' if confirm else ""))
    os.chmod(root + "/bin/systemctl", 0o755)
    a, b = pty.openpty(); tty.setraw(a); tty.setraw(b)
    asked = []

    def screen():
        got = b""
        os.write(a, b"noise \xff\r\n[aws] connecting\r\n")
        while True:
            try: got += os.read(a, 100)
            except OSError: return
            while b"!helper\n" in got:
                got = got.split(b"!helper\n", 1)[1]
                asked.append(time.time())
                if answers: os.write(a, answers.pop(0).encode())
    threading.Thread(target=screen, daemon=True).start()
    p = subprocess.run([sys.executable, HERE + "/../tinyou-link"], env={"PATH": root + "/bin:/usr/bin:/bin", "TINYOU_ROOT": root, "TINYOU_PORTS": os.ttyname(b)}, capture_output=True, text=True, timeout=100)
    os.close(a)
    return root, p, asked


root, p, asked = run(["[helper] wait\r\n", f"[helper] https://main.example.amplifyapp.com {CODE}\r\n"])
ok(p.returncode == 0 and "DONE" in p.stdout, p.stdout + p.stderr)
ok(CODE[16:] not in p.stdout + p.stderr, "the key is never shown")
key = root + "/etc/tinyou/link.json"
ok(os.stat(key).st_mode & 0o777 == 0o600 and json.load(open(key)) == {"page": "https://main.example.amplifyapp.com", "code": CODE}, "saved for root only")
more = open(root + "/etc/systemd/system/tinyou-bot.service.d/tinyou.conf").read()
ok("LoadCredential=tinyou:" in more and "K" * 9 not in more, "drop-in")
ok(open(root + "/did").read().split("\n")[:2] == ["daemon-reload", "restart tinyou-bot"], "restarted")
subprocess.run([sys.executable, HERE + "/../tinyou-link", "off"], env={"PATH": root + "/bin:/usr/bin:/bin", "TINYOU_ROOT": root}, capture_output=True)
ok(not os.path.exists(key), "off")
root, p, _ = run(["[helper] full\r\n"])
ok(p.returncode and "Eight phones" in p.stderr and not os.path.exists(root + "/etc/tinyou/link.json"), "full changes nothing")
print("pair:", "failed" if bad else "ok")
sys.exit(bool(bad))
