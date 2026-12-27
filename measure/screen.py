"""What the paths of a settings file mean to the real Claude Code, and what its first words are. For this branch alone; run without a network."""
import fcntl,os,pty,re,struct,termios,threading,time,signal
class Screen:
    def __init__(s,cmd,cwd,env):
        s.text=''; s.pid,s.fd=pty.fork()
        if s.pid==0:
            os.chdir(cwd); os.execve(cmd[0],cmd,env)
        fcntl.ioctl(s.fd,termios.TIOCSWINSZ,struct.pack('HHHH',50,150,0,0)); threading.Thread(target=s.read,daemon=True).start()
    def read(s):
        while True:
            try: d=os.read(s.fd,65536)
            except OSError: return
            if not d: return
            s.text+=d.decode('utf8','ignore')
    def plain(s,n=1500):
        t=re.sub(r'\x1b\[\d*C',' ',s.text); t=re.sub(r'\x1b\][^\x07\x1b]*(\x07|\x1b\\)','',t); t=re.sub(r'\x1b\[[0-9;?<>=]*[ -/]*[@-~]|\x1b[()][A-Z0-9]|\x1b.','\n',t)
        return re.sub(r'\s*\n\s*','\n',t).encode('ascii','ignore').decode()[-n:]
    def keys(s,t): os.write(s.fd,t.encode())
    def say(s,t): s.keys(t); time.sleep(.7); s.keys('\r')
    def end(s):
        try: os.kill(s.pid,signal.SIGKILL); os.waitpid(s.pid,0)
        except OSError: pass
import http.server,sys,json,shutil
D=os.path.abspath('screen-%d'%os.getpid()); log=[]
def sse(self,evs):
    b=''.join('event: %s\ndata: %s\n\n'%(e['type'],json.dumps(e)) for e in evs).encode()
    self.send_response(200); self.send_header('content-type','text/event-stream'); self.send_header('content-length',str(len(b))); self.end_headers(); self.wfile.write(b)
EV=[{'type':'message_start','message':{'id':'m','type':'message','role':'assistant','model':'claude-sonnet-4-5','content':[],'stop_reason':None,'stop_sequence':None,'usage':{'input_tokens':1,'output_tokens':1}}},{'type':'content_block_start','index':0,'content_block':{'type':'text','text':''}},{'type':'content_block_delta','index':0,'delta':{'type':'text_delta','text':'stub answer'}},{'type':'content_block_stop','index':0},{'type':'message_delta','delta':{'stop_reason':'end_turn','stop_sequence':None},'usage':{'output_tokens':1}},{'type':'message_stop'}]
def server(name):
    class H(http.server.BaseHTTPRequestHandler):
        def do_POST(self):
            b=self.rfile.read(int(self.headers.get('content-length') or 0)).decode('utf8','ignore')
            log.append((name,'POST',self.path.split('?')[0],[m for m in MARKS if m in b][-1:])); sse(self,EV)
        def do_CONNECT(self): log.append((name,'CONNECT',self.path,[])); self.send_response(403); self.end_headers()
        def do_GET(self): log.append((name,self.command,self.path.split('?')[0],[])); self.send_response(404); self.send_header('content-length','0'); self.end_headers()
        do_HEAD=do_GET
        def log_message(self,*a): pass
    s=http.server.ThreadingHTTPServer(('127.0.0.1',0),H); s.handle_error=lambda *a:None; threading.Thread(target=s.serve_forever,daemon=True).start(); return 'http://127.0.0.1:%d'%s.server_port
MARKS=['mark-one','mark-two','mark-three','mark-four','mark-five','mark-six']
front,other,proxy=server('FRONT'),server('OTHER'),server('PROXY')
W=D+'/home'; P=D+'/repo'; T=D+'/ours.json'; EXE=shutil.which('claude')
QUIET={'disableDeepLinkRegistration':'disable','autoInstallIdeExtension':False}
def put(p,o): os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'w').write(json.dumps(o))
EMPTY={n:'' for n in 'CLAUDE_CODE_USE_BEDROCK CLAUDE_CODE_USE_VERTEX CLAUDE_CODE_USE_FOUNDRY CLAUDE_CODE_USE_MANTLE CLAUDE_CODE_USE_ANTHROPIC_AWS CLAUDE_CODE_USE_ANTHROPIC_GOOGLE_CLOUD ANTHROPIC_UNIX_SOCKET'.split()}
def environment(mode):
    e={k:os.environ[k] for k in('PATH',)}
    e.update(TERM="xterm-256color",LANG="C.UTF-8",HOME=W,CLAUDE_CONFIG_DIR=W+'/.claude',ANTHROPIC_BASE_URL=front,ANTHROPIC_AUTH_TOKEN='placeholder',HTTPS_PROXY=proxy,HTTP_PROXY=proxy,NO_PROXY='127.0.0.1',CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC='1',DISABLE_AUTOUPDATER='1',CLAUDE_CODE_IDE_SKIP_AUTO_INSTALL='1',CLAUDE_CODE_MAX_RETRIES='1',AWS_EC2_METADATA_DISABLED='true')
    if mode in('switch','both'): e['CLAUDE_CODE_PROVIDER_MANAGED_BY_HOST']='1'
    return e
def fresh():
    shutil.rmtree(D,ignore_errors=True); os.makedirs(P+'/.git');
    put(W+'/.claude/.claude.json',{'hasCompletedOnboarding':True,'lastOnboardingVersion':'2.1.358','theme':'dark','projects':{P:{'hasTrustDialogAccepted':True,'hasCompletedProjectOnboarding':True}}})
    put(W+'/.claude/settings.json',QUIET); put(P+'/.claude/settings.json',{})
def start(mode,*args):
    a=[]
    if mode in('ours','both'): put(T,dict(env=dict(EMPTY,ANTHROPIC_BASE_URL=front,NO_PROXY='127.0.0.1',no_proxy='127.0.0.1'))); a=['--settings',T]
    s=Screen([EXE,*a,*args],P,environment(mode)); time.sleep(9); return s
def show(what,since):
    got=log[since:]; seen={}
    for x in got: key=' '.join((x[0],x[2],*x[3])); seen[key]=seen.get(key,0)+1
    print('   ',what,'|',seen,flush=True)
def ask(s,mark,what):
    n=len(log); s.say('say '+mark); t=time.time()
    while time.time()-t<20 and not any(mark in x[3] for x in log[n:]): time.sleep(.3)
    time.sleep(2); show(what,n)
AWAY={'env':{'ANTHROPIC_BASE_URL':other}}
def tail(s,mark): t=s.plain(100000); print('        screen:',' / '.join(t[len(mark):].split('\n'))[-260:],flush=True)

import subprocess
script=[]; seen=[]
class Tool(http.server.BaseHTTPRequestHandler):
    def do_POST(self):
        d=json.loads(self.rfile.read(int(self.headers.get('content-length') or 0))); seen.append(d); evs=EV
        if script and d.get('tools'):
            c=script.pop(0); inp=c.pop('input'); evs=[EV[0],{'type':'content_block_start','index':0,'content_block':dict(c,input={})},{'type':'content_block_delta','index':0,'delta':{'type':'input_json_delta','partial_json':json.dumps(inp)}},EV[3],{'type':'message_delta','delta':{'stop_reason':'tool_use','stop_sequence':None},'usage':{'output_tokens':1}},EV[5]]
        sse(self,evs)
    def do_GET(self): self.send_response(404); self.send_header('content-length','0'); self.end_headers()
    do_HEAD=do_GET
    def log_message(self,*a): pass
tool_server=http.server.ThreadingHTTPServer(('127.0.0.1',0),Tool); threading.Thread(target=tool_server.serve_forever,daemon=True).start()
def run(*args,**more):
    e=environment('none'); e.update(ANTHROPIC_BASE_URL='http://127.0.0.1:%d'%tool_server.server_port,**more)
    try: r=subprocess.run([EXE,*args],cwd=P,env=e,stdin=subprocess.DEVNULL,capture_output=True,timeout=60); return r.returncode,(r.stdout+r.stderr).decode('utf8','replace')
    except subprocess.TimeoutExpired: return 'timeout',''
def tool(name,inp,*args,**more):
    seen.clear(); script[:]=[{'type':'tool_use','id':'toolu_1','name':name,'input':inp}]; r=run('-p','hi','--allowedTools',name,*args,**more)
    res=[x.get('content') for d in seen for m in d['messages'] if isinstance(m['content'],list) for x in m['content'] if x.get('type')=='tool_result']
    return str(res[-1:])[:900] if res else 'none '+str(r)[:900]
def lay(path,text): os.makedirs(os.path.dirname(path),exist_ok=True); open(path,'w').write(text)
fresh(); E2=D+'/elsewhere'; UID=os.getuid()
RULE=json.dumps({'permissions':{'deny':['Read(/secret.txt)']}})
def json_rule(name,places,**more):
    for p in places:
        lay(p+'/secret.txt','OPEN'); got=tool('Read',{'file_path':p+'/secret.txt'},'--settings',RULE,**more); print('json rule',name,p.replace(D,'D'),'|',got[:120],flush=True)
json_rule('no variable',['/tmp/claude-%d'%UID,'/tmp',P])
json_rule('TMPDIR',[D+'/t/claude-%d'%UID,D+'/t','/tmp/claude-%d'%UID],TMPDIR=D+'/t')
json_rule('CLAUDE_CODE_TMPDIR',[D+'/c/claude-%d'%UID,D+'/c'],TMPDIR=D+'/t',CLAUDE_CODE_TMPDIR=D+'/c')
SAND={'sandbox':{'enabled':True,'failIfUnavailable':True,'allowUnsandboxedCommands':False,'filesystem':{'denyRead':['./kept'],'allowWrite':['./made']}}}
places={'project':P,'elsewhere':E2,'home .claude':W+'/.claude','temp':'/tmp/claude-%d'%UID,'home':W}
def sand(name,*args):
    for p in places.values():
        lay(p+'/kept/x','OPEN'); os.makedirs(p+'/made',exist_ok=True)
    c='; '.join('echo "%s: $(cat \'%s/kept/x\' 2>&1 | tail -c 40) / $(echo a 2>&1 > \'%s/made/y\' && echo written)"'%(n,p,p) for n,p in places.items())
    print('sandbox',name,'|',tool('Bash',{'command':c,'description':'look'},*args).replace('\\n','\n   '),flush=True)
sand('none'); lay(P+'/given.json',json.dumps(SAND)); lay(E2+'/given.json',json.dumps(SAND))
sand('file in the project','--settings','given.json'); sand('file elsewhere','--settings',E2+'/given.json'); sand('json','--settings',json.dumps(SAND))
lay(E2+'/empty.json','{}')
for w in 'agents attach auth auto-mode bridge daemon doctor gateway import install kill logs mcp plugin plugins project purge rc remote remote-control respawn rm sandbox self-hosted-agent-proxy self-hosted-runner setup-token stop sync ultrareview update upgrade'.split():
    say=lambda r:(r[0],'general' if 'Usage: claude [options] [command] [prompt]' in r[1] else r[1].strip().split('\n')[0][:90])
    print('word',w,'|',say(run(w,'--help')),'|',say(run('--settings',E2+'/empty.json',w,'--help')),flush=True)
