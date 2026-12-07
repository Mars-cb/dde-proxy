import os,pathlib,signal,subprocess,sys,tempfile,time,json
for mode in ("success","failure","remote","systemctl","fallback"):
 fail=mode=="failure"
 with tempfile.TemporaryDirectory(prefix='dock-backend-test-') as tmp:
  base=pathlib.Path(tmp); root=base/'config/dcc-proxy'; root.mkdir(parents=True); (root/'settings.json').write_text(json.dumps({'endpoint':'https://remote.example' if mode=='remote' else 'http://127.0.0.1:1'}))
  env=dict(os.environ,DCC_PROXY_DATA_DIR=str(root),XDG_CONFIG_HOME=str(base/'config'),HOME=tmp,QT_QPA_PLATFORM='offscreen')
  if mode in ('systemctl','fallback'):
   env.pop('DCC_PROXY_DATA_DIR')
   bindir=base/'bin';bindir.mkdir();systemctl=bindir/'systemctl'
   systemctl.write_text('#!/bin/sh\n' + ('exit 1\n' if mode=='fallback' else '"$DCC_TEST_FAKE" --daemon >/dev/null 2>&1 &\nexit 0\n'))
   systemctl.chmod(0o755);env['PATH']=str(bindir)+':'+env.get('PATH','')
   env['DCC_TEST_FAKE']=str(pathlib.Path(sys.argv[1]).parent/'dde-mihomo-daemon')
  if fail:env['DCC_TEST_DAEMON_FAIL']='1'
  if mode=='remote':env['DCC_TEST_REMOTE']='1'
  try:
   result=subprocess.run([sys.argv[1],sys.argv[2]],env=env,timeout=8)
   assert result.returncode==0,result.returncode
   assert (root/'start-called').exists()==(mode in ('success','systemctl','fallback')),'start command mismatch'
  finally:
   try:os.kill(int((root/'daemon.pid').read_text()),signal.SIGTERM)
   except (FileNotFoundError,ProcessLookupError,ValueError):pass
print('PASS backend absent: start daemon, and report startup failure')
