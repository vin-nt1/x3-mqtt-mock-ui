"""Loopback publish/subscribe fixture for process tests."""
import json, threading, socketserver

lock=threading.Lock(); subscribers={}; log=[]
class Bus(socketserver.StreamRequestHandler):
    def handle(self):
        q=json.loads(self.rfile.readline())
        if q[0]=='pub':
            topic,body=q[1:]
            with lock:
                log.append((topic,body))
                for client,topics in list(subscribers.items()):
                    if topic in topics:
                        try:client.sendall((topic+' '+body+'\n').encode())
                        except OSError:subscribers.pop(client,None)
            self.wfile.write(b'ok\n');return
        with lock:subscribers[self.request]=set(q[1:])
        try:self.rfile.readline()
        finally:
            with lock:subscribers.pop(self.request,None)
class Server(socketserver.ThreadingTCPServer):
    daemon_threads=True

CLIENT='''#!/usr/bin/env python3
import os,sys,socket,json
a=sys.argv[1:]
assert all(flag in a for flag in ('--cafile','--cert','--key'))
s=socket.create_connection(('127.0.0.1',int(os.environ['FIXTURE_PORT'])))
topics=[a[i+1] for i,x in enumerate(a) if x=='-t']
if sys.argv[0].endswith('_pub'):
 s.sendall((json.dumps(['pub',topics[0],a[a.index('-m')+1]])+'\\n').encode());s.makefile().readline()
else:
 s.sendall((json.dumps(['sub',*topics])+'\\n').encode())
 for msg in s.makefile():print(msg.rstrip('\\n'),flush=True)
'''
