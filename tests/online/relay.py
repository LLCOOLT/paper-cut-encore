"""A small relay for one PC, enough for two to four games that test online rooms without the internet. It forwards what
Paper Cut's relay forwards, in the same shape, and keeps no lists, notes or echoes.
usage: relay.py [PORT]     then start each game with PCE_RELAY=ws://127.0.0.1:PORT (8787 when none is given), a save folder
of its own (PCE_SAVE), and PCE_ROOM=host for the first; its log names the code, which the others get as PCE_ROOM=CODE."""
import asyncio, base64, hashlib, secrets, struct, sys, urllib.parse
rooms = {}  # code -> {'host': client, 'guest': client, 0: client, 1: client}

class Client:
    def __init__(self, writer): self.writer, self.place, self.ticket = writer, None, None
    def frame(self, kind, data):
        n = len(data)
        self.writer.write(bytes([0x80 | kind]) + (bytes([n]) if n < 126 else b'\x7e' + struct.pack('>H', n) if n < 65536 else b'\x7f' + struct.pack('>Q', n)) + data)
    def text(self, t): self.frame(1, t.encode())
    def data(self, d): self.frame(2, d)
    def close(self, code): self.frame(8, struct.pack('>H', code))

async def receive(reader):
    """The next whole message as (kind, bytes); kind 8 is the close."""
    whole, kind = b'', 0
    while True:
        a, b = await reader.readexactly(2); n = b & 127
        if n == 126: n, = struct.unpack('>H', await reader.readexactly(2))
        elif n == 127: n, = struct.unpack('>Q', await reader.readexactly(8))
        mask = await reader.readexactly(4) if b & 128 else b'\0' * 4
        part = await reader.readexactly(n)
        part = bytes(x ^ mask[i & 3] for i, x in enumerate(part))
        if a & 15 >= 8: return a & 15, part
        kind = kind or a & 15; whole += part
        if a & 128: return kind, whole

async def serve(reader, writer):
    head = (await reader.readuntil(b'\r\n\r\n')).decode('latin1').split('\r\n')
    url = urllib.parse.urlsplit(head[0].split(' ')[1]); q = dict(urllib.parse.parse_qsl(url.query))
    fields = {l.split(':', 1)[0].lower(): l.split(':', 1)[1].strip() for l in head[1:] if ':' in l}
    def refuse(word, status):
        writer.write(('HTTP/1.1 %d No\r\nX-Papercut-Refused: %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n' % (status, word)).encode()); writer.close()
    if not url.path.startswith('/room/'): return refuse('no_host', 404)
    room = rooms.setdefault(url.path[6:], {}); role, ticket = q.get('role'), q.get('ticket')
    old = next((p for p, c in room.items() if ticket and c.ticket == ticket and (p if isinstance(p, str) else 'peer') == role), None)
    if role != 'host' and 'host' not in room: return refuse('no_host', 404)
    place = old if old is not None else role if role != 'peer' else next((i for i in (0, 1) if i not in room), None)
    if place is None or (place in room and old is None): return refuse('host_taken' if role == 'host' else 'full', 409)
    if old is not None: room[old].close(4000)
    me = Client(writer); me.place, me.ticket = place, ticket or secrets.token_hex(16); room[place] = me
    accept = base64.b64encode(hashlib.sha1((fields['sec-websocket-key'] + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
    writer.write(('HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: %s\r\n\r\n' % accept).encode())
    me.text('you 127.0.0.1'); me.text('ticket ' + me.ticket)
    if place == 'host':
        me.text('framed')
        for p, c in room.items():
            if p != 'host': c.text('peer'); me.text('peer' if p == 'guest' else 'peer %d' % p)
    else: me.text('peer'); room['host'].text('peer' if place == 'guest' else 'peer %d' % place)
    print('%s: %s came' % (url.path[6:], place), flush=True)
    try:
        while True:
            kind, data = await receive(reader)
            if kind == 8: break
            if kind == 9: me.frame(10, data)
            host = room.get('host')
            if kind == 1 and place == 'host' and data.startswith(b'drop '):
                words = data.decode().split(); gone = room.get('guest' if words[1] == 'guest' else int(words[2]))
                if gone: gone.close(4001)
            if kind != 2: continue
            if place == 'host':
                if data[:3] == b'\xfe\xfe\xfe' and data[3] in room: room[data[3]].data(data[4:])
                elif data[:3] != b'\xfe\xfe\xfe' and 'guest' in room: room['guest'].data(data)
            elif host: body = b'\xf2' + data if place == 'guest' else bytes([0xf1, place]) + data; host.data(struct.pack('<I', len(body)) + body)
    except (asyncio.IncompleteReadError, ConnectionError): pass
    if room.get(place) is me:
        del room[place]; print('%s: %s left' % (url.path[6:], place), flush=True)
        for c in room.values() if place == 'host' else [room['host']] if 'host' in room else []:
            c.text('gone' if place in ('host', 'guest') else 'peergone %d' % place)
    writer.close()

async def main():
    server = await asyncio.start_server(serve, '127.0.0.1', int(sys.argv[1]) if len(sys.argv) > 1 else 8787, limit=1 << 21)
    print('waiting on', server.sockets[0].getsockname(), flush=True)
    async with server: await server.serve_forever()
asyncio.run(main())
