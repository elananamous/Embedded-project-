"""
preview_server.py - try the web page on the laptop without a Pico W.

It serves net/web_page.html and answers /status and /cmd exactly like the Pico
will, with a simulated station behind it:
  - Speak: "listening" 2.5 s, "recognising" 1.2 s, then the AI verdict.
    The verdict cycles unclear -> wrong -> correct so every message can be seen.
  - Close/Open move the servo 1 degree every 30 ms; the grip force rises once
    the jaws touch the crystal (servo above 100 degrees).
  - Hold 5 s in the zone -> success; leave the zone -> failure.
  - After success, or after the 5 s failure sequence, PLAY AGAIN resets the
    station to the locked riddle.

Run:   py tools/preview_server.py        then open http://localhost:8000
Extra test controls (open in another tab while playing):
  http://localhost:8000/sim?a=squeeze    add +12 units (makes a HOLD fail)
  http://localhost:8000/sim?a=ai_off     pretend riddle_ai.py stopped
  http://localhost:8000/sim?a=ai_on      bring it back
  http://localhost:8000/sim?a=reset      start over at the locked riddle

NOTE: this is a SIMULATION. It never listens to the microphone; its fake AI
answers in a fixed order (unclear, wrong, correct). The real recognition is
done by laptop/riddle_ai.py with the Pico W.
"""
import json
import random
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

PAGE = Path(__file__).resolve().parent.parent / "net" / "web_page.html"
RIDDLE = ("I speak without a mouth and hear without ears. "
          "I have no body, but I come alive with the wind. What am I?")
TARGET, TOL_ENTER, TOL_HOLD, UNITS_MAX = 180, 5, 15, 255
SERVO_OPEN, SERVO_CLOSED = 20.0, 160.0


class Station:
    """A small copy of the Pico's game logic, only for previewing the page."""

    def __init__(self):
        self.lock = threading.Lock()
        self.state, self.msg, self.heard = "locked", "none", ""
        self.entered = time.monotonic()
        self.servo, self.extra, self.arrow, self.arrow_t = SERVO_OPEN, 0, 0, 0.0
        self.motor, self.ai_online = "stopped", True
        self.verdicts = ["unclear", "wrong", "correct"]

    def go(self, state, msg=None):
        self.state, self.entered = state, time.monotonic()
        if msg is not None:
            self.msg = msg

    def units(self):
        touch = max(0.0, (self.servo - 100.0) * 3.2) + self.extra
        return int(max(0, min(UNITS_MAX, touch + random.uniform(-1, 1))))

    def command(self, a):
        with self.lock:
            if a == "speak" and self.state == "locked" and self.ai_online:
                self.heard = ""
                self.go("listening", "none")
            elif a == "start" and self.state == "welcome":
                self.servo, self.extra = SERVO_OPEN, 0
                self.go("adjust", "none")
            elif a in ("close", "open"):
                self.arrow, self.arrow_t = (1 if a == "close" else -1), time.monotonic()
            elif a == "stop":
                self.arrow = 0
            elif a == "squeeze":
                self.extra += 12
            elif a in ("ai_on", "ai_off"):
                self.ai_online = a == "ai_on"
            elif a == "again":                      # PLAY AGAIN -> back to the riddle
                done = self.state == "success" or (self.state == "fail" and self.msg == "try_again")
                if done:
                    self.servo, self.extra, self.motor, self.heard = SERVO_OPEN, 0, "stopped", ""
                    self.go("locked", "none")
            elif a == "reset":                      # back to the locked riddle
                self.__init__()

    def tick(self):
        with self.lock:
            now = time.monotonic()
            age = now - self.entered
            if self.arrow and now - self.arrow_t > 0.3:       # phone stopped sending
                self.arrow = 0
            if self.state == "listening" and age > 2.5:
                self.go("recognising")
            elif self.state == "recognising" and age > 1.2:
                verdict = self.verdicts[0]
                self.verdicts.append(self.verdicts.pop(0))
                self.heard = {"correct": "echo", "wrong": "eagle", "unclear": ""}[verdict]
                if verdict == "correct":
                    self.go("welcome", "none")
                else:
                    self.go("locked", verdict)
            elif self.state == "adjust":
                if self.arrow:
                    self.servo = max(SERVO_OPEN, min(SERVO_CLOSED, self.servo + self.arrow))
                elif abs(self.units() - TARGET) <= TOL_ENTER:
                    self.go("hold")
            elif self.state == "hold":
                if abs(self.units() - TARGET) > TOL_HOLD:
                    self.go("fail")                 # no motor: the chute would drop a coin
                elif age >= 5.0:
                    self.motor = "release"
                    self.go("success")
            elif self.state == "success":
                if age > 0.65:                      # reward released: motor off,
                    self.motor = "stopped"          # then wait for PLAY AGAIN
            elif self.state == "fail" and age >= 5.0 and self.msg != "try_again":
                # 5 s failure sequence over: open the gripper, wait for PLAY AGAIN
                self.servo, self.extra = SERVO_OPEN, 0
                self.msg = "try_again"

    def status(self):
        with self.lock:
            led = {"locked": "off", "listening": "listen", "recognising": "off",
                   "welcome": "off", "adjust": "red", "hold": "blue",
                   "success": "green", "fail": "flash"}[self.state]
            hold_left = max(0, int((5.0 - (time.monotonic() - self.entered)) * 1000)) \
                if self.state == "hold" else 0
            return {"state": self.state, "msg": self.msg, "riddle": RIDDLE,
                    "heard": self.heard, "ai_online": self.ai_online,
                    "units": self.units(), "target": TARGET, "tol": TOL_ENTER,
                    "max": UNITS_MAX, "servo": self.servo, "servo_open": SERVO_OPEN,
                    "servo_closed": SERVO_CLOSED, "led": led, "motor": self.motor,
                    "hold_left": hold_left}


station = Station()


class Handler(BaseHTTPRequestHandler):
    def send(self, code, body=b"", ctype="text/plain"):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        url = urlparse(self.path)
        action = parse_qs(url.query).get("a", [""])[0]
        if url.path == "/":
            station.command("reset")        # preview only: each visit starts locked
            self.send(200, PAGE.read_bytes(), "text/html; charset=utf-8")
        elif url.path == "/status":
            self.send(200, json.dumps(station.status()).encode(), "application/json")
        elif url.path in ("/cmd", "/sim"):
            station.command(action)
            self.send(200, b"ok")
        else:
            self.send(404, b"not found")

    def log_message(self, *args):   # keep the console quiet
        pass


def ticker():
    while True:
        station.tick()
        time.sleep(0.03)


if __name__ == "__main__":
    threading.Thread(target=ticker, daemon=True).start()
    print("Preview running: open http://localhost:8000   (Ctrl+C to stop)")
    ThreadingHTTPServer(("127.0.0.1", 8000), Handler).serve_forever()
