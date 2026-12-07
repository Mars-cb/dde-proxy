import http.server, socketserver, threading, tempfile, subprocess, os, json, pathlib, sys, time, urllib.parse
requests=[]
class HTTP(http.server.BaseHTTPRequestHandler):
 def log_message(self,*args): pass
 def do_GET(self):
  if self.path.startswith('/proxies/') and '/delay?' in self.path:
   requests.append(('delay',self.path));time.sleep(.15)
   if '%E4%BA%8C' in self.path: self.send_response(504); data=b'{"message":"Timeout"}'
   else:self.send_response(200);data=b'{"delay":123}'
  elif self.path=='/providers/proxies': self.send_response(200);data=b'{"providers":{}}'
  elif self.path=='/configs': self.send_response(200);data=b'{"mixed-port":16666}'
  else:
   obj={'proxies':{'手动':{'type':'Selector','all':['节点一','节点二'],'now':'节点一'},'自动':{'type':'URLTest','all':['节点一'],'now':'节点一'},'节点一':{'type':'Shadowsocks','history':[]},'节点二':{'type':'Vmess','history':[]}}};self.send_response(200);data=json.dumps(obj).encode()
  self.end_headers();self.wfile.write(data)
 def do_PUT(self):
  requests.append(('select',self.path,json.loads(self.rfile.read(int(self.headers['Content-Length'])))));self.send_response(204);self.end_headers()
class Unix(socketserver.StreamRequestHandler):
 running=False
 def handle(self):
  cmd=json.loads(self.rfile.readline());requests.append(('service',cmd));action=cmd['action']
  if action=='start': Unix.running=True
  elif action=='stop': Unix.running=False
  response={'running':Unix.running,'message':'ok'};self.wfile.write(json.dumps(response).encode()+b'\n')
with tempfile.TemporaryDirectory() as root:
 path=pathlib.Path(root);conf=path/'config/dcc-proxy';conf.mkdir(parents=True)
 http=http.server.ThreadingHTTPServer(('127.0.0.1',0),HTTP);unix=socketserver.UnixStreamServer(str(conf/'service.sock'),Unix)
 (conf/'settings.json').write_text(json.dumps({'endpoint':'http://127.0.0.1:'+str(http.server_port),'secret':'fixture','delayTestTimeout':5000,'delayTestConcurrency':50}))
 for server in (http,unix):threading.Thread(target=server.serve_forever,daemon=True).start()
 env=dict(os.environ,HOME=root,XDG_CONFIG_HOME=str(path/'config'),QT_QPA_PLATFORM='offscreen')
 result=subprocess.run([sys.argv[1],sys.argv[2]],env=env,timeout=12)
 http.shutdown();unix.shutdown();assert result.returncode==0,result.returncode
 assert len([r for r in requests if r[0]=='delay'])==3,requests
 assert any(r[0]=='select' and r[2].get('name')=='节点二' for r in requests),requests
 assert any(r[0]=='service' and r[1].get('action')=='start' for r in requests),requests
 assert any(r[0]=='service' and r[1].get('action')=='stop' for r in requests),requests
 assert not any(r[0]=='service' and r[1].get('action')=='proxy' for r in requests),requests
 print('PASS group and single-node tests, selection and core start/stop against isolated fixtures')
