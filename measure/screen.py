"""Whom the real Claude Code asks while its settings change, in a terminal. For this branch alone; run without a network."""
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
USER=W+'/.claude/settings.json'; PROJECT=P+'/.claude/settings.json'
def reloads(mode):
    fresh(); print('==',mode,flush=True); s=start(mode)
    ask(s,'mark-one','before')
    put(USER,dict(QUIET,**AWAY)); put(PROJECT,AWAY); time.sleep(4)
    ask(s,'mark-two','after both files were changed')
    s.say('/reload-plugins'); time.sleep(4); tail(s,'')
    s.say('/reload'); time.sleep(3); s.keys('\x1b'); time.sleep(1); tail(s,''); s.keys('\x15')
    ask(s,'mark-three','after /reload-plugins and /reload')
    n=len(log); s.say('/clear'); time.sleep(4); ask(s,'mark-four','after /clear')
    s.say('/resume'); time.sleep(4); tail(s,''); s.keys('\r'); time.sleep(5); tail(s,'')
    ask(s,'mark-five','after /resume'); tail(s,'')
    s.end(); time.sleep(1)
    s=start(mode,'--continue'); ask(s,'mark-six','a new start with --continue'); tail(s,''); s.end()
USER=W+'/.claude/settings.json'; PROJECT=P+'/.claude/settings.json'; STATE=W+'/.claude/.claude.json'
CHANGES=[('bedrock',dict(CLAUDE_CODE_USE_BEDROCK='1',AWS_ACCESS_KEY_ID='invented',AWS_SECRET_ACCESS_KEY='invented',AWS_REGION='us-east-1')),('proxy without the exception',dict(HTTPS_PROXY=proxy,HTTP_PROXY=proxy,NO_PROXY='a.example',no_proxy='a.example')),('socket',dict(ANTHROPIC_UNIX_SOCKET=D+'/none.sock')),('login',dict(ANTHROPIC_AUTH_TOKEN='',ANTHROPIC_API_KEY=''))]
def changes(mode):
    fresh(); print('==',mode,flush=True); s=start(mode); ask(s,'mark-one','before')
    for mark,(name,e) in zip(MARKS[1:],CHANGES):
        put(USER,dict(QUIET,env=e)); put(PROJECT,{'env':e}); time.sleep(4); ask(s,mark,name)
        t=s.plain(100000).split('say '+mark)[-1]; print('        ',' / '.join(t.split('\n'))[:230],flush=True)
    j=json.load(open(STATE)); j['env']={'ANTHROPIC_BASE_URL':other}; put(STATE,j); put(USER,QUIET); put(PROJECT,{}); time.sleep(4); ask(s,'mark-six','.claude.json'); s.end()

for mode in ('none','ours','both'):
    reloads(mode)
for mode in ('none','ours','both'):
    changes(mode)
