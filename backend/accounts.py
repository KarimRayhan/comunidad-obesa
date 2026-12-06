"""Comunidad Obesa local Directory and opaque profile store (GPL-2.0-or-later)."""
from contextlib import closing, contextmanager
from hashlib import scrypt, sha256
from http.server import BaseHTTPRequestHandler
import hmac
import re
import secrets
import sqlite3
import time


class Denied(Exception):
    def __init__(self, status):
        self.status = status


def digest(value):
    return sha256(value.encode('utf-8')).digest()


class Accounts:
    def __init__(self, database):
        self.database = database
        with self.transaction() as db:
            db.executescript("""
                CREATE TABLE IF NOT EXISTS players(
                    id INTEGER PRIMARY KEY, name TEXT UNIQUE COLLATE NOCASE,
                    token BLOB, created INTEGER NOT NULL, last_login INTEGER NOT NULL,
                    active INTEGER DEFAULT 1, banned INTEGER DEFAULT 0,
                    revision INTEGER DEFAULT 0, profile BLOB, backup BLOB, backup117 BLOB);
                CREATE TABLE IF NOT EXISTS sessions(
                    hash BLOB PRIMARY KEY, player INTEGER NOT NULL REFERENCES players(id),
                    expires INTEGER NOT NULL, seen INTEGER DEFAULT -1);
                CREATE TABLE IF NOT EXISTS attempts(peer TEXT PRIMARY KEY, start INTEGER, count INTEGER);
                CREATE TABLE IF NOT EXISTS passwords(
                    player INTEGER PRIMARY KEY REFERENCES players(id), salt BLOB NOT NULL, hash BLOB NOT NULL);
                CREATE TABLE IF NOT EXISTS friends(
                    sender INTEGER NOT NULL, recipient INTEGER NOT NULL, accepted INTEGER NOT NULL DEFAULT 0,
                    created INTEGER NOT NULL, PRIMARY KEY(sender,recipient));
                CREATE TABLE IF NOT EXISTS presence(
                    realm TEXT NOT NULL, player INTEGER NOT NULL, seen INTEGER NOT NULL, data TEXT NOT NULL,
                    PRIMARY KEY(realm,player));
            """)

    @contextmanager
    def transaction(self):
        with closing(sqlite3.connect(self.database, timeout=5)) as db, db:
            db.row_factory = sqlite3.Row
            db.execute('BEGIN IMMEDIATE')
            yield db

    def limit_login(self, name, peer):
        now = int(time.time())
        if not re.fullmatch(r'[A-Za-z0-9_-]{1,16}', name):
            raise Denied(400)
        with self.transaction() as db:
            db.execute('DELETE FROM attempts WHERE start<=?', (now-60,))
            db.execute('INSERT INTO attempts VALUES(?,?,1) ON CONFLICT(peer) DO UPDATE SET count=count+1', (peer, now))
            if db.execute('SELECT count FROM attempts WHERE peer=?', (peer,)).fetchone()[0] > 30:
                raise Denied(429)
        return now

    @staticmethod
    def create_session(db, player, now):
        session = secrets.token_urlsafe(32)
        db.execute('DELETE FROM sessions WHERE expires<=?', (now,))
        db.execute('INSERT INTO sessions(hash,player,expires) VALUES(?,?,?)', (digest(session), player, now+14400))
        return session

    def authenticate(self, name, token, create, peer):
        now = self.limit_login(name, peer)
        with self.transaction() as db:
            row = db.execute('SELECT * FROM players WHERE name=?', (name,)).fetchone()
            if create:
                if row:
                    raise Denied(409)
                token = secrets.token_urlsafe(32)
                player = db.execute('INSERT INTO players(name,token,created,last_login) VALUES(?,?,?,?)',
                                    (name, digest(token), now, now)).lastrowid
            else:
                if not row or not row['active'] or row['banned'] or not row['token'] or not hmac.compare_digest(row['token'], digest(token)):
                    raise Denied(401)
                player = row['id']
                db.execute('UPDATE players SET last_login=? WHERE id=?', (now, player))
            session = self.create_session(db, player, now)
            return token if create else '', session

    def password_login(self, name, password, operation, peer, token=''):
        now = self.limit_login(name, peer)
        raw = password.encode('utf-8')
        if len(password) < 8 or len(raw) > 96 or '\x00' in password:
            raise Denied(400)

        def hash_password(salt):
            return scrypt(raw, salt=salt, n=2**15, r=8, p=1, maxmem=64*1024*1024)

        with self.transaction() as db:
            row = db.execute("""SELECT p.id, p.token, p.active, p.banned, v.salt, v.hash
                FROM players p LEFT JOIN passwords v ON v.player=p.id WHERE p.name=?""", (name,)).fetchone()
            if operation == 'registro':
                if row:
                    raise Denied(409)
                player = db.execute('INSERT INTO players(name,created,last_login) VALUES(?,?,?)',
                                    (name,now,now)).lastrowid
            else:
                if not row or not row['active'] or row['banned']:
                    raise Denied(401)
                player = row['id']
                if operation == 'convertir':
                    if row['salt'] or not row['token'] or not hmac.compare_digest(row['token'],digest(token)):
                        raise Denied(401)
                    db.execute('UPDATE players SET token=NULL WHERE id=?', (player,))
                    db.execute('DELETE FROM sessions WHERE player=?', (player,))
                elif not row['salt'] or not hmac.compare_digest(row['hash'],hash_password(row['salt'])):
                    raise Denied(401)
                db.execute('UPDATE players SET last_login=? WHERE id=?', (now,player))
            if operation in ('registro', 'convertir'):
                salt = secrets.token_bytes(16)
                db.execute('INSERT INTO passwords VALUES(?,?,?)', (player,salt,hash_password(salt)))
            return self.create_session(db, player, now)

    def revoke(self, name):
        with self.transaction() as db:
            db.execute('UPDATE players SET token=NULL,active=0 WHERE name=?', (name,))
            db.execute('DELETE FROM sessions WHERE player IN (SELECT id FROM players WHERE name=?)', (name,))

    def allowed(self, name, session):
        with closing(sqlite3.connect(self.database)) as db:
            return db.execute("""SELECT 1 FROM sessions s JOIN players p ON p.id=s.player
                WHERE s.hash=? AND s.expires>? AND p.name=? AND p.active=1 AND p.banned=0""",
                (digest(session), int(time.time()), name)).fetchone() is not None

    def social(self, path, fields, realm):
        now = int(time.time())
        with self.transaction() as db:
            player = db.execute("""SELECT p.id FROM sessions s JOIN players p ON p.id=s.player
                WHERE s.hash=? AND s.expires>? AND p.name=? AND p.active=1 AND p.banned=0""",
                (digest(fields.get('cle','')), now, fields['pseudo'])).fetchone()
            if not player:
                raise Denied(403)
            me = player[0]
            rows = db.execute("""SELECT p.id,p.name,f.sender,f.accepted,f.created,pr.seen,pr.data
                FROM players p LEFT JOIN friends f ON
                ((f.sender=? AND f.recipient=p.id) OR (f.recipient=? AND f.sender=p.id))
                LEFT JOIN presence pr ON pr.player=p.id AND pr.realm=? AND pr.seen>?
                WHERE p.id!=? AND p.active=1 AND p.banned=0 ORDER BY p.name""",
                (me,me,realm,now-45,me)).fetchall()
            if path == '/amis':
                data = fields.get('data', '-')
                if data != '-' and not re.fullmatch(r'[0-9a-f]{192}', data):
                    raise Denied(400)
                db.execute('INSERT OR REPLACE INTO presence VALUES(?,?,?,?)', (realm,me,now,data))
                lines = []
                for row in rows:
                    if row['sender'] is not None and not row['accepted']:
                        kind = 'S' if row['sender'] == me else 'R'
                        lines.append(f"{kind}\t{row['name']}\t{now-row['created']}\n")
                    elif row['accepted'] or row['seen'] is not None:
                        kind = 'A' if row['accepted'] else 'E'
                        seen = row['seen']
                        state = 'jeu' if seen is not None else 'hors'
                        lines.append(f"{kind}\t{state}\t{now-seen if seen else 0}\t{row['name']}\t0\t{row['data'] or '-'}\n")
                return 'ok\nN\t1\n' + ''.join(lines[:100])
            if path == '/chercher':
                query = fields.get('q','').lower()
                lines = []
                for row in rows:
                    if not query or query not in row['name'].lower():
                        continue
                    relation = 'a' if row['accepted'] else '-' if row['sender'] is None else 's' if row['sender'] == me else 'r'
                    seen = row['seen']
                    state = 'jeu' if seen is not None else 'hors'
                    lines.append(f"C\t{state}\t{now-seen if seen else 0}\t{row['name']}\t{relation}\n")
                return 'ok\n' + ''.join(lines[:32])
            target = next((r for r in rows if r['name'].lower() == fields.get('a','').lower()), None)
            if target is None:
                return 'erreur inconnu\n'
            other = target['id']
            if path == '/ami_demander':
                if target['sender'] is None:
                    db.execute('INSERT INTO friends(sender,recipient,created) VALUES(?,?,?)', (me,other,now))
            elif path == '/ami_repondre':
                if target['sender'] != other or target['accepted']:
                    return 'erreur demande\n'
                if fields.get('oui') == '1':
                    db.execute('UPDATE friends SET accepted=1 WHERE sender=? AND recipient=?', (other,me))
                else:
                    db.execute('DELETE FROM friends WHERE sender=? AND recipient=?', (other,me))
            else:
                db.execute('DELETE FROM friends WHERE (sender=? AND recipient=?) OR (sender=? AND recipient=?)',
                           (me,other,other,me))
            return 'ok\n'

    def are_friends(self, first, second):
        with closing(sqlite3.connect(self.database)) as db:
            return db.execute("""SELECT 1 FROM friends f JOIN players a ON a.id=f.sender
                JOIN players b ON b.id=f.recipient WHERE f.accepted=1 AND
                ((a.name=? AND b.name=?) OR (a.name=? AND b.name=?))""",
                (first,second,second,first)).fetchone() is not None

    def profile(self, name, session, body=None, first=False, backup=False):
        with self.transaction() as db:
            key = digest(session)
            row = db.execute("""SELECT p.*,s.seen FROM players p JOIN sessions s ON s.player=p.id
                WHERE s.hash=? AND s.expires>? AND p.name=? AND p.active=1 AND p.banned=0""",
                             (key, int(time.time()), name)).fetchone()
            if not row:
                raise Denied(403)
            version = row['revision']
            if body is None:
                db.execute('UPDATE sessions SET seen=? WHERE hash=?', (version,key))
                return row['profile'] or b''
            if not 0 < len(body) <= 0x1fa0:
                raise Denied(413)
            if row['seen'] != version or first != (version == 0) or (backup and first):
                raise Denied(409)
            if backup:
                db.execute('UPDATE players SET backup117=? WHERE id=?', (body,row['id']))
            else:
                db.execute('UPDATE players SET backup=profile,profile=?,revision=revision+1 WHERE id=?', (body,row['id']))
                db.execute('UPDATE sessions SET seen=? WHERE hash=?', (version+1,key))
            return b''


class Directory(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def reply(self, status, body=b''):
        self.send_response(status)
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        self.reply(200 if self.path == '/health' else 404)

    def do_POST(self):
        social = self.path in ('/amis', '/chercher', '/ami_demander', '/ami_repondre', '/ami_retirer')
        password = self.path in ('/cuenta/registro', '/cuenta/login', '/cuenta/convertir')
        if not social and not password and self.path not in ('/inscription', '/session'):
            return self.reply(404)
        length = self.headers.get('Content-Length','')
        if not re.fullmatch(r'[0-9]{1,3}', length):
            return self.reply(400)
        self.connection.settimeout(5)
        try:
            fields = dict(line.split('=',1) for line in self.rfile.read(int(length)).decode('ascii').splitlines())
            if social:
                return self.reply(200, self.server.accounts.social(self.path, fields, self.server.server_address[0]).encode('ascii'))
            if password:
                session = self.server.accounts.password_login(fields['pseudo'], bytes.fromhex(fields['password']).decode('utf8'),
                    self.path.rsplit('/',1)[1], self.client_address[0], fields.get('cle',''))
                return self.reply(200, f'ok\nsession={session}\n'.encode('ascii'))
            token, session = self.server.accounts.authenticate(fields['pseudo'], fields.get('cle',''),
                self.path == '/inscription', self.client_address[0])
        except (ValueError, KeyError, TimeoutError):
            return self.reply(400)
        except Denied as e:
            return self.reply(e.status)
        self.reply(200, f'ok\ncle={token}\nsession={session}\n'.encode('ascii'))


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description='Revocar acceso de una cuenta de Comunidad Obesa')
    parser.add_argument('--database', default='comunidad.sqlite3')
    parser.add_argument('--revoke', required=True, metavar='USUARIO')
    options = parser.parse_args()
    Accounts(options.database).revoke(options.revoke)
