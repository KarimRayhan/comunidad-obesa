"""Private laboratory server for U3MP 2026.12.04-2. Not production-ready."""
import asyncio, struct, secrets, time, os, logging, re, functools, threading
from dataclasses import dataclass, field
from pathlib import Path
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit
from email.utils import formatdate
import json
import base64
from accounts import Accounts, Denied, Directory

logging.basicConfig(level=logging.INFO, format='%(asctime)s %(levelname)s %(message)s')
log = logging.getLogger('u3lab')
MASK=0xffffffff
MATCH=0x012405f8; PARTY=0x0124b8f0
SIZES={0x145:4,0x12f:232,0x130:88,0x133:16,0x135:36,0x137:16,0x13a:80,0x13c:16,0x13e:16,0x140:16,0x143:144}
def u16(b,o=0): return struct.unpack_from('>H',b,o)[0]
def u32(b,o=0): return struct.unpack_from('>I',b,o)[0]
def u64(b,o=0): return struct.unpack_from('>Q',b,o)[0]
def p16(b,o,v): struct.pack_into('>H',b,o,v)
def p32(b,o,v): struct.pack_into('>I',b,o,v)
def p64(b,o,v): struct.pack_into('>Q',b,o,v)
def pkt(op,n): b=bytearray(n); p32(b,0,op); return b
def rol(v,n): v &= MASK; return ((v<<n)|(v>>(32-n)))&MASK

def core(s):
    x=s[3]^0x5b3aa654; s2=rol(s[2]+s[0]+x,7); s1=(s[1]+x+s2)&MASK
    s2 ^= 0x75970a4d; s1=rol(s1,11); s0=rol(s[0]+s2+s1,17)
    k=(x+((s0&s1)|(s2&~s1)))&MASK
    s[:3]=[~s0&MASK,~s1&MASK,s2]; return k

def init(word):
    s=list(struct.unpack('<4I',bytes.fromhex('785634123254769888efcdabefcdab89')))
    s[3]=core(s)^word; saved=s[:]
    for v in saved: s[3]=core(s)^v
    return s

def hello2(nonce,npid):
    s=init(nonce)
    for (v,) in struct.iter_unpack('<I',npid): s[3]=core(s)^v
    return sum(s)&MASK

def mac(s):
    c=s[0]^s[1]^s[2]^s[3]; return struct.pack('<4I',*(c^v for v in s))
def cn_encode(plain,nonce):
    pad=(-len(plain))&3; s=init(nonce); data=bytearray()
    for (v,) in struct.iter_unpack('<I',plain+b'\0'*pad):
        s[3]=core(s)^v; data.extend(struct.pack('<I',s[3]))
    return bytes([0x33,pad])+struct.pack('>H',len(plain))+mac(s)+data

def cn_decode(header,body,nonce):
    s=init(nonce); data=bytearray()
    for (v,) in struct.iter_unpack('<I',body):
        data.extend(struct.pack('<I',core(s)^v)); s[3]=v
    if not secrets.compare_digest(mac(s),header[4:20]): raise ValueError('bad CryptoNet MAC')
    return bytes(data[:u16(header,2)])

async def read(r,n,timeout=15): return await asyncio.wait_for(r.readexactly(n),timeout)
async def close(w):
    w.close()
    try: await w.wait_closed()
    except (OSError,ConnectionError): pass

@dataclass(eq=False)
class Client:
    writer: object
    npid: bytes
    ip: str
    rooms: dict=field(default_factory=dict)
    @property
    def name(self): return self.npid[:16].split(b'\0',1)[0]
    def send(self,msg):
        if not self.writer.is_closing():
            if self.writer.transport.get_write_buffer_size()>262144: self.writer.close()
            else: self.writer.write(msg)
@dataclass
class Member:
    client: Client
    id: int
    size: int
    data: bytes
    def wire(self):
        b=bytearray(104); b[:36]=self.client.npid; p16(b,36,self.id); b[39]=self.size; b[40:104]=self.data; return b
@dataclass
class Room:
    id: int
    token: int
    world: int
    max: int
    name: bytes
    owner: Client
    flags: int=0
    attrs: int=0
    members: dict=field(default_factory=dict)
    def broadcast(self,b,skip=None):
        for c in self.members:
            if c is not skip: c.send(b)
    def joined(self,c):
        b=pkt(0x131,160+104*len(self.members)); p32(b,8,self.token)
        p16(b,12,self.members[self.owner].id); p16(b,14,self.members[c].id); p64(b,16,self.id)
        p16(b,24,self.max); p16(b,26,len(self.members)); b[32:160]=self.name
        for i,m in enumerate(self.members.values()): b[160+104*i:264+104*i]=m.wire()
        return b
class State:
    accounts = None
    def __init__(self, allow_arena5=False):
        self.clients={}; self.rooms={}; self.nextid=1; self.invites={}
        self.allow_arena5 = allow_arena5

    def invitation(self, sender, request):
        parts = request.split()
        command = parts[0] if parts else b''
        if len(parts) not in (2, 3):
            return b'-\n'
        name = parts[1]
        now = int(time.time())
        inbox = self.invites.setdefault(sender, {})
        for recipient, items in list(self.invites.items()):
            for payload, timestamp in list(items.items()):
                if timestamp < now - 600:
                    items.pop(payload)
            if not items and recipient != sender:
                self.invites.pop(recipient)
        if command == b'invite-list' and len(parts) == 2 and name == sender:
            lines = []
            for payload, timestamp in sorted(inbox.items(), key=lambda pair: pair[1], reverse=True):
                if not u32(payload):
                    friend = payload[16:32].rstrip(b'\0')
                    room = self.party_room(friend)
                    answer = bytearray(payload)
                    p64(answer, 8, room.id if room else 0)
                else:
                    inviter = payload[16:32].rstrip(b'\0')
                    room = self.party_room(inviter)
                    if not room or room.id != u64(payload,8):
                        continue
                    answer = payload
                lines.append(b'+' + str(timestamp).encode() + b' ' + base64.b64encode(answer) + b'\n')
            return b''.join(lines[:10]) or b'\n'
        if len(parts) != 3:
            return b'-\n'
        payload = base64.b64decode(parts[2], validate=True)
        if len(payload) != 0x30:
            return b'-\n'
        owner = payload[16:32].rstrip(b'\0')
        if command == b'invite-delete' and name == sender:
            inbox.pop(payload, None)
            return b'+\n'
        if command != b'invite-send':
            return b'-\n'
        if not u32(payload):
            if name != sender or u64(payload,8) or (owner != b'?' and not self.friends(sender,owner)):
                return b'-\n'
            target = inbox
        else:
            room = self.party_room(sender)
            if owner != sender or not room or room.id != u64(payload,8) or not self.friends(sender,name):
                return b'-\n'
            target = self.invites.setdefault(name,{})
        target[payload] = now
        while len(target) > 10:
            target.pop(next(iter(target)))
        return b'+\n'

    def party_room(self, name):
        client = self.clients.get(name)
        return client.rooms.get(PARTY) if client else None

    def friends(self, first, second):
        return bool(re.fullmatch(rb'[A-Za-z0-9_-]{1,16}', second) and
                    self.accounts.are_friends(first.decode('ascii'), second.decode('ascii')))
    def leave(self,c,r,kicked=False):
        m=r.members.pop(c,None)
        if not m: return
        c.rooms.pop(r.token,None)
        if kicked:
            b=pkt(0x138,16); p64(b,8,r.id); c.send(b)
        b=pkt(0x134,24); p64(b,8,r.id); p16(b,16,m.id); r.broadcast(b)
        if not r.members: self.rooms.pop(r.id,None)
        elif c is r.owner:
            r.owner=next(iter(r.members)); self.owner(r)
        log.info('leave room=%x member=%s',r.id,c.name.decode())
    def owner(self,r):
        b=pkt(0x13d,16); p16(b,4,r.members[r.owner].id); p64(b,8,r.id); r.broadcast(b)
    def join(self,c,r,size,data):
        if c in r.members: c.send(r.joined(c)); return True
        if len(r.members)>=r.max: return False
        if r.token in c.rooms: self.leave(c,c.rooms[r.token])
        mid=next(i for i in range(1,11) if i not in {m.id for m in r.members.values()})
        m=Member(c,mid,min(size,64),bytes(data[:64]).ljust(64,b'\0')); r.members[c]=m; c.rooms[r.token]=r
        b=pkt(0x132,120); p64(b,8,r.id); b[16:]=m.wire(); r.broadcast(b,skip=c); c.send(r.joined(c))
        log.info('join room=%x token=%x name=%s %d/%d',r.id,r.token,c.name.decode(),len(r.members),r.max); return True
    def denied(self,c,token):
        b=pkt(0x131,160); p32(b,8,token); c.send(b)
    def dispatch(self,c,m):
        op=u32(m)
        if op==0x145: return
        if op==0x12f:
            token=u32(m,8); cap=u16(m,36)
            if token not in (MATCH,PARTY) or not 1<=cap<=10: raise ValueError('invalid room create')
            if len(self.rooms)>=128: self.denied(c,token); return
            party = c.rooms.get(PARTY)
            five = self.allow_arena5 and cap == 5 and (
                token == PARTY or (party is not None and party.max == 5 and party.owner is c)
            )
            r=Room(self.nextid,token,u32(m,12),5 if five else min(cap, 4),bytes(m[40:168]),c,u16(m,24),m[39]); self.nextid+=1; self.rooms[r.id]=r
            log.info('create room=%x kind=%s requested=%d assigned=%d', r.id, 'match' if token == MATCH else 'party', cap, r.max)
            self.join(c,r,m[38],m[168:232]); return
        if op==0x130:
            token=u32(m,8); r=self.rooms.get(u64(m,16))
            if not r or r.token!=token or not self.join(c,r,m[12],m[24:88]): self.denied(c,token)
            return
        if op==0x135:
            token=u32(m,8); world=u32(m,12)
            rooms=[r for r in self.rooms.values() if r.token==token and r.world==world and len(r.members)<r.max and not(r.attrs&1)][:10]
            b=pkt(0x136,16+56*len(rooms)); b[4:12]=m[4:12]; p32(b,12,len(rooms))
            for i,r in enumerate(rooms):
                o=16+56*i; p64(b,o,r.id); p16(b,o+12,len(r.members)); p16(b,o+16,r.max); b[o+20:o+56]=r.owner.npid
            c.send(b); return
        r=self.rooms.get(u64(m,8))
        if not r or c not in r.members: return
        if op==0x133: self.leave(c,r); return
        if op==0x13a:
            member=r.members[c]; member.size=min(m[4],64); member.data=bytes(m[16:80]); b=pkt(0x13b,80); p16(b,4,member.id); b[6]=member.size; p64(b,8,r.id); b[16:]=member.data; r.broadcast(b,skip=c); return
        if c is not r.owner: return
        if op in (0x137,0x13c):
            target=next((c2 for c2,mm in r.members.items() if mm.id==u16(m,4)),None)
            if target is not None:
                if op==0x137: self.leave(target,r,kicked=True)
                else: r.owner=target; self.owner(r)
        elif op==0x13e:
            mask=m[5]; r.attrs=(r.attrs&~mask)|(m[4]&mask); b=pkt(0x13f,16); b[4]=r.attrs; p64(b,8,r.id); r.broadcast(b)
        elif op==0x140:
            r.flags=u16(m,4); b=pkt(0x141,16); p16(b,4,r.flags); p64(b,8,r.id); r.broadcast(b)
        elif op==0x143:
            r.name=bytes(m[16:144]); b=pkt(0x144,144); p64(b,8,r.id); b[16:]=r.name; r.broadcast(b)
        elif op==0x142: log.info('HostRank ignored (lab)')
    async def lobby(self,r,w):
        c=None
        try:
            if self.accounts:
                auth = await read(r,48)
                if not re.fullmatch(rb'COA1[A-Za-z0-9_-]{43}\x00', auth): return
                session = auth[4:47].decode('ascii')
            h=await read(r,48); name=h[8:24].split(b'\0',1)[0]
            if u32(h)!=0x12d or not re.fullmatch(rb'[A-Za-z0-9_-]{1,16}',name) or name in self.clients or len(self.clients)>=64: return
            if self.accounts and not self.accounts.allowed(name.decode(),session): return
            npid=h[8:44]; nonce=secrets.randbits(32); b=pkt(0x12e,16); p32(b,8,nonce); w.write(b); await w.drain()
            h2=await read(r,8)
            if u32(h2)!=0x146 or u32(h2,4)!=hello2(nonce,npid) or name in self.clients: return
            c=Client(w,npid,w.get_extra_info('peername')[0]); self.clients[name]=c; log.info('lobby online %s',name.decode())
            while True:
                h=await read(r,4,90); op=u32(h)
                if self.accounts and not self.accounts.allowed(name.decode(),session): return
                if op==0x142:
                    tail=await read(r,12); n=u16(tail)
                    if n>128: raise ValueError('HostRank too long')
                    m=h+tail+await read(r,n*2)
                else:
                    if op not in SIZES: raise ValueError(f'unsupported lobby opcode {op:#x}')
                    m=h+await read(r,SIZES[op]-4)
                self.dispatch(c,m); await asyncio.wait_for(w.drain(),5)
        except (asyncio.IncompleteReadError,TimeoutError,ConnectionError,OSError,ValueError) as e: log.info('lobby closed: %s',e)
        finally:
            if c:
                for room in list(c.rooms.values()): self.leave(c,room)
                self.clients.pop(c.name,None)
            await close(w)

class Relay(asyncio.DatagramProtocol):
    def __init__(self,state): self.state=state; self.peers={}; self.transport=None
    def connection_made(self,t): self.transport=t
    def datagram_received(self,d,a):
        if not 21<=len(d)<=8192 or d[:4]!=b'U3R1': return
        now=time.monotonic(); self.peers={k:v for k,v in self.peers.items() if now-v[1]<20 and k in self.state.clients}
        name=d[5:21].split(b'\0',1)[0]
        if d[4]==1 and len(d)==21:
            c=self.state.clients.get(name)
            if not c or c.ip!=a[0]: return
            prev=self.peers.get(name)
            if prev and prev[0]!=a: return
            if any(v[0]==a and k!=name for k,v in self.peers.items()): return
            self.peers[name]=(a,now); self.transport.sendto(b'U3R1\x81'+bytes(map(int,a[0].split('.')))+struct.pack('>H',a[1]),a)
        elif d[4]==2:
            src=next((k for k,v in self.peers.items() if v[0]==a),None); dst=self.peers.get(name)
            if not src or not dst or src==name: return
            c1=self.state.clients.get(src); c2=self.state.clients.get(name)
            if not c1 or not c2 or not any(r in c2.rooms.values() for r in c1.rooms.values()): return
            self.transport.sendto(b'U3R1\x82'+src.ljust(16,b'\0')+d[21:],dst[0])

async def cryptonet(r,w,state=None):
    try:
        header = await read(r,4)
        sender = None
        if header == b'COA1':
            auth = await read(r,60)
            sender = auth[44:].rstrip(b'\0')
            if not state or not state.accounts or not re.fullmatch(rb'[A-Za-z0-9_-]{1,16}', sender):
                return
            if not re.fullmatch(rb'[A-Za-z0-9_-]{43}\x00', auth[:44]) or not state.accounts.allowed(sender.decode(),auth[:43].decode()):
                return
            header = await read(r,4)
        h=header+await read(r,84); service=h[24:].split(b'\0',1)[0]; counter=u32(h,4)
        if h[0]!=0x11: return
        nonce=secrets.randbits(32); w.write(b'\x22\0\0\0'+struct.pack('>I',nonce)); await w.drain()
        for i in range(2 if service==b'gamelist-server' else 1):
            hdr=await read(r,20); n=u16(hdr,2)
            if hdr[0]!=0x33 or not 0<n<=4096: raise ValueError('bad CN frame')
            req=cn_decode(hdr,await read(r,(n+3)&~3),(nonce+i)&MASK)
            command=req.split(b' ',1)[0].strip(); log.info('CryptoNet service=%r command=%r',service,command if service!=b'ticket-server' else b'ticket')
            # Local-only stubs, not PSN authentication. Unknown commands explicitly refused.
            if service==b'ticket-server' and len(req)==250: ans=b'+\n'
            elif service==b'heartbeat-server' and command==b'heartbeat': ans=b'+\n'
            elif service==b'report-server' and command==b'is-banned': ans=b'-\n'
            elif service==b'invite-server':
                ans = state.invitation(sender, req) if sender else b'\n' if command==b'invite-list' else b'-\n'
            elif service==b'gamelist-server' and command==b'new-id': ans=b'+'+str(secrets.randbelow(9000000)+1000000).encode()+b'\n'
            elif service==b'gamelist-server' and command==b'game-add2': ans=b'-not-implemented\n'
            else: ans=b'-not-implemented\n'
            w.write(cn_encode(ans,(counter+i)&MASK)); await w.drain()
    except (asyncio.IncompleteReadError,TimeoutError,ConnectionError,OSError,ValueError) as e: log.info('CN closed: %s',e)
    finally: await close(w)
async def location(r,w):
    try:
        if await read(r,13)==b'get-location\n': w.write(b'+location -34.6 -58.4 AR es us\n'); await w.drain()
    except (asyncio.IncompleteReadError,TimeoutError,OSError): pass
    finally: await close(w)
class Assets(SimpleHTTPRequestHandler):
    cache_index = {}
    accounts = None

    def send_bytes(self, body, content_type='application/octet-stream'):
        self.send_response(200)
        self.send_header('Content-Type', content_type)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(body)

    def handle_profile(self, name, body=None, backup=False):
        if self.accounts is None:
            self.send_error(403)
            return
        session = self.headers.get('X-Comunidad-Session', '')
        try:
            data = self.accounts.profile(name, session, body,
                first=self.headers.get('If-None-Match') == '*', backup=backup)
        except Denied as error:
            self.send_error(error.status)
            return
        self.send_bytes(data)

    def cache_date(self, path):
        # Metadata-only laboratory responses. Never invent an encrypted body.
        # Existing actual assets take precedence. This feature is localhost-only.
        entry = self.cache_index.get(path)
        if entry is None or Path(self.translate_path(path)).is_file(): return False
        self.send_response(200)
        self.send_header('Last-Modified', formatdate(entry['mtime'], usegmt=True))
        self.send_header('Content-Length', '0')
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        log.info('cache-date only %s; no downloadable body', path)
        return True
    def list_directory(self,path): self.send_error(403); return None
    def do_GET(self):
        path=urlsplit(self.path).path
        if path=='/health':
            body=b'u3lab ok\n'; self.send_response(200); self.send_header('Content-Length',str(len(body))); self.end_headers(); self.wfile.write(body); return
        if path.startswith(('/profiles/', '/u3.final.prod/profiles/')):
            match = re.fullmatch(r'/profiles/([A-Za-z0-9_-]{1,16})/(profile\.86)', path)
            if match is None:
                self.send_error(404)
                return
            self.handle_profile(match[1])
            return
        if re.fullmatch(r'/u3port/gains/[A-Za-z0-9_-]{1,16}', path):
            self.send_bytes(b'', 'text/plain')
            return
        if self.cache_date(path): return
        super().do_GET()
    def do_POST(self): self.send_error(501,'Directory not implemented')
    def do_PUT(self):
        path = urlsplit(self.path).path
        match = re.fullmatch(r'/u3\.final\.prod/profiles/([A-Za-z0-9_-]{1,16})/(profile\.86(?:\.backup-117)?)', path)
        if match is None:
            self.send_error(404)
            return
        lengths = self.headers.get_all('Content-Length', [])
        if len(lengths) != 1 or not re.fullmatch(r'[0-9]{1,5}', lengths[0]) or self.headers.get('Transfer-Encoding'):
            self.send_error(400, 'Expected one Content-Length')
            return
        size = int(lengths[0])
        if not 1 <= size <= 0x1fa0:
            self.send_error(413, 'Invalid profile size')
            return
        self.connection.settimeout(10)
        try:
            body = self.rfile.read(size)
        except (OSError, TimeoutError):
            self.send_error(408)
            return
        if len(body) != size:
            self.send_error(400, 'Incomplete profile')
            return
        self.handle_profile(match[1], body, backup=match[2].endswith('.backup-117'))

async def main():
    host=os.getenv('BIND','127.0.0.1'); http_port=int(os.getenv('HTTP_PORT','8080')); root=Path(os.getenv('ASSETS','assets')).resolve(); root.mkdir(exist_ok=True)
    hamachi = os.getenv('COMMUNITY_HAMACHI') == host and re.fullmatch(r'25(?:\.[0-9]{1,3}){3}', host)
    account_service = host == '127.0.0.1' or bool(hamachi)
    index_file=os.getenv('CACHE_INDEX')
    Assets.cache_index={}
    if index_file:
        if not account_service: raise ValueError('Cache dates require loopback or the configured Hamachi interface')
        index=json.loads(Path(index_file).read_text(encoding='utf-8'))
        if not isinstance(index,dict): raise ValueError('Expected an object in cache index')
        for path,entry in index.items():
            if not re.fullmatch(
                r'/net18\.bin\.psarc\.crypt|/u3port/pc/fiches\.psarc\.crypt'
                r'|/u3port/pc/(?:actor33/[a-z0-9_-]+\.pak|sound1/[a-z0-9_-]+\.bnk)\.psarc\.crypt'
                r'|/build/main/text1/(?:[2-9]|1[0-9]|2[0-3])\.networking\.crypt', path
            ):
                raise ValueError(f'Unexpected cache URL: {path}')
            if type(entry['mtime']) is not int or not 0 <= entry['mtime'] <= 4102444800: raise ValueError(f'Invalid cache timestamp: {path}')
        Assets.cache_index=index
        log.info('cache-date mode enabled for %d URLs (no asset bodies)',len(index))
    state=State(allow_arena5=account_service and os.getenv('U3LATAM_ARENA5') == '1'); servers=[await asyncio.start_server(handler,host,port,family=2) for handler,port in [(state.lobby,7303),(functools.partial(cryptonet,state=state),7300),(location,7301)]]
    transport,_=await asyncio.get_running_loop().create_datagram_endpoint(lambda:Relay(state),local_addr=(host,7305),family=2)
    class LabAssets(Assets):
        accounts = Accounts(Path(os.getenv('ACCOUNT_DB', 'comunidad.sqlite3'))) if account_service else None

    directory = None
    if LabAssets.accounts is not None:
        state.accounts = LabAssets.accounts
        directory = ThreadingHTTPServer((host, 7302), Directory)
        directory.accounts = LabAssets.accounts
        threading.Thread(target=directory.serve_forever, daemon=True).start()

    http=ThreadingHTTPServer((host,http_port),functools.partial(LabAssets,directory=str(root))); threading.Thread(target=http.serve_forever,daemon=True).start()
    log.info('lab listening %s TCP 7300/7301/7303/%s UDP 7305; local account directory %s',host,http_port, "7302" if directory else "off")
    try: await asyncio.gather(*(s.serve_forever() for s in servers))
    finally:
        transport.close()
        http.shutdown()
        http.server_close()
        if directory:
            directory.shutdown()
            directory.server_close()
if __name__=='__main__':
    try: asyncio.run(main())
    except KeyboardInterrupt: pass
