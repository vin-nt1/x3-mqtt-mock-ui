import json, re, time, os, signal, subprocess, pathlib, urllib.request as u, urllib.parse as p, urllib.error as e, contextlib, sys, shutil, socket, tempfile, threading
from html import unescape
root=pathlib.Path(__file__).resolve().parents[1]
from transport import Bus, Server, CLIENT, subscribers, log, lock
@contextlib.contextmanager
def launch(mode,env):
    proc=subprocess.Popen([root/'nt1-gui',mode],cwd=root,env=env,stdout=subprocess.PIPE,text=True,start_new_session=True)
    try:
        url=proc.stdout.readline().strip().split(' ')[1]; yield url.rstrip('/')
    finally:
        os.killpg(proc.pid,signal.SIGTERM);proc.wait(8)

class Board:
    def __init__(self,url):
        self.url=url
        self.get=lambda path:u.urlopen(self.url+path,timeout=3).read().decode()
        home=self.get('/')
        self.key=re.search("name='key' value='([^']+)'",home)[1]
        assert all(x in home for x in ['역할별 조작','손님 앱','차량 현장 버튼','관리자'])
        assert "href='#desk'" in home and "href='#diagnostics'" in home
        assert "차량 운영 데스크" in home and "차량 신호 관제" in home
        assert "value='arm' class='primary'>잠금 해제</button>" in home
        assert "class='cargo-bay'" in home and "class='vehicle-photo'" in home
        assert all(home.count(f"name='a' value='{a}'")==1 for a in
                   ("arm","guest-close","staff-open","staff-close","button"))
        assert "<button" not in home.split("<div id='diagnostic-live'",1)[1].split("</main>",1)[0]
        assert "<iframe" not in home and "http-equiv='refresh'" not in home
        assert "shutter" in self.get('/style.css')
        for action in ("dispatch","status","disarm"):
            assert f"value='{action}'" not in home
    def send(self,a,key=None,**fields):
        data=p.urlencode({'key':key if key is not None else self.key,'a':a,**fields}).encode()
        with u.urlopen(self.url+'/action',data=data,timeout=3) as reply:
            assert not reply.url.endswith("/busy"), "UI submitted while previous request was pending"
        end=time.monotonic()+7
        while "차량에 요청 중입니다." in self.get("/live"):
            if time.monotonic()>end:raise AssertionError("Action did not complete")
            time.sleep(.02)
    def until(self,text,path='/live',timeout=7):
        end=time.monotonic()+timeout
        while time.monotonic()<end:
            result=self.get(path)
            visible=result.split("<section class='journal'>",1)[0] if path=="/live" else result
            if text in visible:return result
            time.sleep(.04)
        raise AssertionError((text,result))
    def close_state(self):self.until("class='code'>CLOSED_LOCKED")
    def open_state(self):self.until("class='code'>OPEN<")
def exercise(board,external=None):
    b=board;b.close_state()
    try:b.send('arm','bad');raise AssertionError('bad key accepted')
    except e.HTTPError as err:assert err.code==403
    b.send('button');b.until('거절 · 손님의 버튼 허가가 필요합니다.')
    b.send('arm');b.until('허가됨');b.close_state()
    if external: external()
    else: b.send('button')
    b.open_state()
    h=b.until('문 열림 확인 · 손님 허가','/history')
    assert re.search("class='who'>차량 버튼</span><span[^>]+>문 열림 확인 · 손님 허가",h)
    b.until("도어 고정 미확인")
    if external:external()
    else:b.send('button')
    b.close_state();b.until('재잠금','/history')
    b.until("도어 고정 확인")
    b.send('staff-open');b.open_state()
    h=b.until('문 열림 확인','/history')
    assert re.search("class='who'>관리자</span><span[^>]+>문 열림 확인",h)
    b.send('guest-close');b.close_state()
    b.send('staff-open');b.open_state()
    b.send('staff-close');b.close_state()
    b.until("도어 고정 확인")
    h=b.get('/history')
    assert '잠금 확인' in h and '래치 확인' in h
    print('PASS guest grant without opening, denied + authorized field input, remote staff, app close, live door feedback and attribution.',flush=True)
def scenario_exercise(b):
    defaults = dict(gear="P", driveMode="Manual", speedKmh=0, eStop=0, epb=1, throttlePct=0,
                    brakePct=0, accelMps2=0, batteryPct=80, indicator="OFF", latch="AUTO", lock="AUTO", obstruction=0)
    def apply(**changes):
        b.send("scenario", **{**defaults, **changes})
        b.until("차량 Edge가 시험 조건을 적용했습니다.")
    b.close_state()
    for field in defaults:
        assert f"name='{field}'" in b.get("/")
    for field, value, reason in [
        ("gear", "N", "기어가 P가 아닙니다."), ("speedKmh", "0.01", "차량이 주행 중입니다."),
        ("eStop", 1, "비상정지가 작동 중입니다."), ("epb", 0, "주차 브레이크가 해제됐습니다."),
        ("throttlePct", "0.1", "스로틀이 0%를 초과합니다."),
        ("accelMps2", -0.201, "종방향 가속도가 개방 허용 범위(±0.2 m/s²)를 벗어났습니다."),
        ("accelMps2", 0.201, "종방향 가속도가 개방 허용 범위(±0.2 m/s²)를 벗어났습니다.")]:
        apply(**{field: value})
        for action in ("arm","staff-open","button"):
            b.send(action)
            b.until("거절 · " + reason)
            b.close_state()
    apply()
    b.send("arm");b.until("허가됨")
    apply(gear="D");b.until("기어가 P가 아닙니다.")
    apply()
    b.send("button");b.until("거절 · 손님의 버튼 허가가 필요합니다.")
    for accel in [-0.2, 0.2]:
        apply(accelMps2=accel)
        b.until("개방 조건 충족")
        b.send("arm");b.until("허가됨")
        b.send("button");b.open_state()
        apply(accelMps2=0.3)
        assert "data-intent='staff-close' data-allowed='yes'" in b.get('/live')
        apply(speedKmh=1)
        assert "data-intent='staff-close' data-allowed='no'" in b.get('/live')
        apply(accelMps2=0.3)
        b.send("staff-close");b.close_state()
    # Non-gating signals are delivered to the running Edge and echoed by the GUI.
    apply(driveMode="SD",batteryPct=0,brakePct=90,indicator="EMERGENCY")
    b.until("개방 조건 충족")
    latest=lambda:json.loads(b.get("/scenario/state"))
    state=latest()
    values=state["values"]
    assert all(values[k]==v for k,v in dict(driveMode="SD",batteryPct=0,brakePct=90,indicator="EMERGENCY").items())
    def edit(field,value,boot=state["boot"],key=b.key):
        data=p.urlencode(dict(key=key,boot=boot,field=field,value=value)).encode()
        with u.urlopen(b.url+"/scenario/edit",data=data,timeout=2) as reply:assert reply.status==202
        end=time.monotonic()+6
        while latest()["busy"]:
            if time.monotonic()>end:raise AssertionError("edit timeout")
            time.sleep(.03)
    edit("speedKmh","1.25")
    current=latest()["values"]
    assert current=={**values,"speedKmh":1.25}
    b.until("차량이 주행 중입니다.")
    diagnostic = latest()["diagnostics"]
    assert "1.25 km/h" in diagnostic and "주행 중" in diagnostic and "Edge 모의 섀시" in diagnostic
    assert "data-intent='staff-open' data-allowed='no'" in latest()["telemetry"]
    for args,code in [(("gear","Q"),400),(("brakePct","120"),400),(("missing","1"),400),
                      (("gear","D","old"),409),(("gear","D",state["boot"],"bad"),403)]:
        try:edit(*args);raise AssertionError(args)
        except e.HTTPError as err:assert err.code==code
    assert latest()["values"]==current
    for latch,lock,obstacle,passed in [
        ("OFF","OFF",0,False), ("ON","OFF",0,True), ("OFF","ON",0,True), ("ON","ON",0,True),
        ("ON","OFF",1,False), ("OFF","ON",1,False)]:
        apply(latch=latch, lock=lock, obstruction=obstacle)
        b.until("도어 고정 확인" if passed else "도어 고정 미확인")

    apply(latch="ON",lock="ON")
    b.send("staff-open");b.open_state();b.until("도어 고정 미확인")

    b.send("staff-close");b.close_state()
    for bad in [dict(batteryPct=101),dict(speedKmh=-1),dict(latch="true"),dict(epb="yes"),dict(speedKmh="NaN")]:
        try: b.send("scenario",**{**defaults,**bad});raise AssertionError(bad)
        except e.HTTPError as err: assert err.code==400
    apply()
    print("PASS all scenario controls, six independent interlocks for all three actors, grant revocation, OR sensor matrix, obstruction and closed-position guard.",flush=True)
if __name__=='__main__':
    with launch('local',dict(os.environ)) as url:
        board=Board(url);exercise(board);scenario_exercise(board)
    if len(sys.argv) == 1:
        sys.exit(0)
    gateway = pathlib.Path(sys.argv[1]).resolve()
    # Run the Ubuntu launcher with an independent GUI process.
    with tempfile.TemporaryDirectory() as work,Server(('127.0.0.1',0),Bus) as bus:
        d=pathlib.Path(work);bin=d/'bin';bin.mkdir();edgefolder=d/'edge';edgefolder.mkdir()
        threading.Thread(target=bus.serve_forever,daemon=True).start()
        for n in ['mosquitto_pub','mosquitto_sub']:
            f=bin/n;f.write_text(CLIENT);f.chmod(0o755)
        for f in ['ubuntu.sh','build.sh','mqtt_tls.sh']:shutil.copy(gateway/f,edgefolder/f)
        shutil.copy(gateway/'nt1',edgefolder/'nt1');os.utime(edgefolder/'nt1',None)
        # The mocked CLI checks argument wiring; real certificates are tested against Mosquitto.
        for name in ('ca.crt','client.crt','client.key'): (d/name).touch()
        env=dict(os.environ,NT1_DEMO_RUNTIME=str(d/'runtime'),PATH=str(bin)+':'+os.environ['PATH'],FIXTURE_PORT=str(bus.server_address[1]),MQTT_HOST='127.0.0.1',MQTT_CA=str(d/'ca.crt'),MQTT_CERT=str(d/'client.crt'),MQTT_KEY=str(d/'client.key'))
        edge=subprocess.Popen(['bash',edgefolder/'ubuntu.sh'],env=env,start_new_session=True,stdout=subprocess.DEVNULL)
        try:
            for _ in range(300):
                if any('nt1/lab-full/sim-01/door/cmd' in t for t in list(subscribers.values())):break
                time.sleep(.02)
            else:raise AssertionError('Edge did not start')
            def press():subprocess.run(['bash',gateway/'button.sh'],env=env,check=True)
            with launch('mqtt',env) as url:
                board=Board(url);board.close_state()
                with lock: start=len(log)
                time.sleep(3.3)
                with lock:
                    ids=[json.loads(body)["requestId"] for topic,body in log[start:]
                         if topic.endswith("/door/cmd") and json.loads(body)["command"]=="REQUEST_STATUS"]
                assert 2<=len(ids)<=4 and len(set(ids))==len(ids), ids
                print("PASS independent tick status requests without browser input",flush=True)
                exercise(board,press);scenario_exercise(board)
                os.killpg(edge.pid,signal.SIGTERM);edge.wait(5)
                board.until("class='code'>UNKNOWN",timeout=9)
                offline=json.loads(board.get("/scenario/state"))
                assert not offline["ready"] and "정차 미확인" in offline["diagnostics"]
                assert "Edge 응답 대기" in offline["diagnostics"] and "data-allowed='no'" in offline["telemetry"]
                board.send('staff-open')
                assert board.until('차량 응답 미확인')
                print('PASS separate Ubuntu Edge: terminal button updates GUI, timeout clears stale state.',flush=True)
        finally:
            if edge.poll() is None:os.killpg(edge.pid,signal.SIGTERM);edge.wait(5)
