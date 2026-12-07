import http.server,socketserver,threading,tempfile,subprocess,os,json,pathlib,sys
class HTTP(http.server.BaseHTTPRequestHandler):
 count=0
 def log_message(self,*args):pass
 def do_GET(self):
  if self.path=='/proxies':
   HTTP.count+=1
   if HTTP.count==1:self.send_response(503);data=b'{"message":"connection refused"}'
   else:self.send_response(200);data=b'{"proxies":{}}'
  elif self.path=='/configs':self.send_response(200);data=b'{"mixed-port":16666}'
  else:self.send_response(200);data=b'{"providers":{}}'
  self.end_headers();self.wfile.write(data)
class Unix(socketserver.StreamRequestHandler):
 count=0
 def handle(self):
  cmd=json.loads(self.rfile.readline())
  if cmd.get('action')=='start':reply={'running':True,'message':'测试代理已启用'}
  else:
   Unix.count+=1;reply={'error':'backend simulated'} if Unix.count==1 else {'running':False}
  self.wfile.write(json.dumps(reply).encode()+b'\n')
with tempfile.TemporaryDirectory() as root:
 path=pathlib.Path(root);conf=path/'config/dcc-proxy';conf.mkdir(parents=True)
 http=http.server.ThreadingHTTPServer(('127.0.0.1',0),HTTP);unix=socketserver.UnixStreamServer(str(conf/'service.sock'),Unix)
 (conf/'settings.json').write_text(json.dumps({'endpoint':'http://127.0.0.1:'+str(http.server_port)}))
 for server in (http,unix):threading.Thread(target=server.serve_forever,daemon=True).start()
 result=subprocess.run([sys.argv[1],sys.argv[2]],env=dict(os.environ,HOME=root,XDG_CONFIG_HOME=str(path/'config'),QT_QPA_PLATFORM='offscreen'),timeout=12)
 http.shutdown();unix.shutdown();assert result.returncode==0,result.returncode
