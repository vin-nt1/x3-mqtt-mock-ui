"""Local Rev D integration: real Mosquitto/mTLS, two C++ serial endpoints and the MQTT web GUI."""
import argparse
from contextlib import contextmanager, ExitStack
import json
import os
from pathlib import Path
import queue
import signal
import socket
import subprocess
import tempfile
import threading
import time

from gui_checks import Board, launch

UI = Path(__file__).resolve().parents[1]


@contextmanager
def process(args, **options):
    child = subprocess.Popen(args, start_new_session=True, text=True, **options)
    try:
        yield child
    finally:
        if child.poll() is None:
            os.killpg(child.pid, signal.SIGTERM)
        child.wait(timeout=8)


def test(gateway, broker, work):
    gateway = gateway.resolve() / "src"
    cert = gateway / "bench-certs.sh"
    ca = work / "ca"
    def issue(*args):
        subprocess.run(["bash", cert, *args], check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
    issue("init-ca", ca)
    for directory, cn in (("broker", "localhost"), ("device", "sim-01"), ("server", "nt1-server")):
        dest = work / directory
        role = "broker" if directory == "broker" else "client"
        issue("request-broker" if role == "broker" else "request", dest, cn)
        issue("sign-" + role, ca, cn, dest / (role+".csr"), dest / (role+".crt"),
              *(["IP:127.0.0.1"] if role == "broker" else []))
        (dest/"ca.crt").symlink_to(ca/"ca.crt")

    with socket.socket() as probe:
        probe.bind(("127.0.0.1", 0))
        port = probe.getsockname()[1]
    config = work / "broker.conf"
    config.write_text(f"""listener {port} 127.0.0.1
cafile {ca}/ca.crt
certfile {work}/broker/broker.crt
keyfile {work}/broker/broker.key
require_certificate true
use_identity_as_username true
allow_anonymous false
acl_file {gateway}/broker.acl
""")
    env = dict(os.environ, MQTT_HOST="127.0.0.1", MQTT_PORT=str(port),
               NT1_DEMO_RUNTIME=str(work/"runtime"), NT1_GUI_PORT="0")
    for key in ("MQTT_CA", "MQTT_CERT", "MQTT_KEY", "NT1_VCAN_BUTTON"):
        env.pop(key, None)
    server = dict(env, NT1_CERT_DIR=str(work/"server"))
    device = dict(env, NT1_CERT_DIR=str(work/"device"))
    messages = queue.Queue()
    observed_events = []
    with ExitStack() as stack:
        log = stack.enter_context((work/"process.log").open("w"))
        mqtt = stack.enter_context(process([broker, "-c", config], stderr=log))
        for _ in range(100):
            if mqtt.poll() is not None:
                raise RuntimeError((work/"process.log").read_text())
            try:
                with socket.create_connection(("127.0.0.1", port), timeout=.1): break
            except OSError:
                time.sleep(.05)
        else: raise TimeoutError("Local broker did not start")
        args = ["mosquitto_sub","-V","mqttv5","-h","127.0.0.1","-p",str(port),"--cafile",ca/"ca.crt",
                "--cert",work/"server/client.crt","--key",work/"server/client.key","-q","1",
                "-F","%t %p","-t","nt1/lab-full/sim-01/door/status","-t","nt1/lab-full/sim-01/door/event"]
        sub = stack.enter_context(process(args, stdout=subprocess.PIPE, stderr=log))
        def collect():
            for line in sub.stdout:
                topic, payload = line.strip().split(" ", 1)
                messages.put((topic,json.loads(payload)))
        threading.Thread(target=collect,daemon=True).start()
        mock = stack.enter_context(process([gateway/"nt1","mock-serial-dcu"], stdin=subprocess.PIPE,
                                    stdout=subprocess.PIPE, stderr=log, env=dict(device, NT1_MOCK_TRAVEL_MS="3000")))
        tty = mock.stdout.readline().strip().removeprefix("SERIAL_PORT=")
        assert tty.startswith("/dev/pts/"), tty
        edge = stack.enter_context(process(["bash",gateway/"ubuntu.sh","--serial",tty], env=device,
                                           stdout=log,stderr=log))
        url = stack.enter_context(launch("mqtt",server))
        print("GUI_READY",url,flush=True)
        board = Board(url)
        def inject(value):
            mock.stdin.write(value+"\n")
            mock.stdin.flush()
        def confirm(name, wire_state, label, reason=0):
            deadline = time.monotonic()+12
            while time.monotonic()<deadline:
                topic, body = messages.get(timeout=max(.01, deadline-time.monotonic()))
                if topic.endswith("/event"):
                    observed_events.append(body)
                    continue
                door = body["doors"][0]
                if door["state"] != name: continue
                if wire_state is not None and door["serialFeedback"].get("notification") != dict(state=wire_state,reason=reason): continue
                if wire_state==0 and not door["doorSecure"]: continue
                assert door["faultCode"]==reason
                if reason: assert not door["doorSecure"] and not door["armed"]
                break
            else:
                raise TimeoutError(f"MQTT never reported {name}, notification {wire_state}, fault {reason}")
            board.until("class='code'>"+name+"<")
            if wire_state is not None:
                end = time.monotonic()+5
                while True:
                    diag=json.loads(board.get("/scenario/state"))["diagnostics"]
                    detail=diag.split("class='diag-door'",1)[1].split("</section>",1)[0]
                    if label in detail and (not reason or "0x13 · 구동 시간 초과" in detail): break
                    if time.monotonic()>=end: raise AssertionError(diag)
                    time.sleep(.04)
            print(f"PASS MQTT + GUI {name} | D5 {wire_state} | faultCode {reason}",flush=True)
        confirm("CLOSED_LOCKED",None,None)
        board.send("arm"); board.until("허가됨")
        inject("press"); confirm("OPENING",1,"0x01 · 열리는 중"); confirm("OPEN",3,"0x03 · 열림")
        inject("press"); confirm("CLOSING",2,"0x02 · 닫히는 중"); confirm("CLOSED_LOCKED",0,"0x00 · 닫힘")
        board.send("staff-open"); confirm("OPENING",1,"0x01 · 열리는 중")
        inject("stop"); confirm("STOPPED",5,"0x05 · 중간 정지")
        inject("timeout-next"); board.send("staff-close"); confirm("CLOSING",2,"0x02 · 닫히는 중")
        confirm("FAULT",15,"0x0F · 오류",0x13)
        board.until("0x13 · 구동 시간 초과")
        board.until("도어 동작 정지 · 0x13", "/history")
        assert sum(e["detail"].get("reason")=="DRIVE_TIMEOUT" for e in observed_events)==1
        board.send("staff-open"); board.until("거절 · 도어 고장을 확인하세요.")
        inject("clear"); assert "class='code'>FAULT<" in board.get("/live")
        inject("recover-closed"); confirm("CLOSED_LOCKED",0,"0x00 · 닫힘")
        assert edge.poll() is None
        print("PASS guest cycle, protection-stop event, latched fault, command rejection and confirmed recovery",flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("gateway",type=Path)
    parser.add_argument("--broker",default="mosquitto",help="Mosquitto executable")
    args = parser.parse_args()
    for folder in (UI, args.gateway.resolve()/"src"):
        subprocess.run(["bash",folder/"build.sh"],check=True)
    with tempfile.TemporaryDirectory() as temp:
        test(args.gateway,args.broker,Path(temp))
