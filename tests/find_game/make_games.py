"""Folders and images that look like the game's from outside: names and one file's size, no content of it.
usage: make_games.py FOLDER"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'sdk_files'))
import make_nup, make_romfs

OUT = sys.argv[1]
WHOLE = ('sound', 'ui', 'character', 'map', 'shaders', 'effect')
OLD, NEW = 128480, 128496


def put(path, data):
    os.makedirs(os.path.dirname(OUT + '/' + path), exist_ok=True)
    with open(OUT + '/' + path, 'wb') as f: f.write(data)


def game(place, size, folders=WHOLE):
    for f in folders: put('%s/%s/file.bin' % (place, f), f.encode())
    put(place + '/msg/US_English_Final/muj.msbt', b'MsgStdBn' + b'\0' * (size - 8))


def image(folder, path):
    os.makedirs(os.path.dirname(OUT + '/' + path), exist_ok=True)
    make_romfs.make(OUT + '/' + folder, OUT + '/' + path)


game('old/romfs', OLD)
game('new', NEW)
game('update alone/romfs', NEW, ('script',))
game('both/The Game é 紙/romfs', OLD)
game('both/The Update/romfs', NEW, ('script',))
game('half', NEW, WHOLE[:4])
game('old half', OLD, ('sound',))
game('other', 5)
os.makedirs(OUT + '/empty')
image('old/romfs', 'images/old/romfs.bin')
image('new', 'images/new/Romfs of the game')
image('update alone/romfs', 'images/update.bin')
os.makedirs(OUT + '/nup/apart')
make_nup.make(OUT + '/nup/both.nup', [('base', 0, OUT + '/old/romfs'), ('update', 65536, OUT + '/update alone/romfs')])
make_nup.make(OUT + '/nup/apart/a.nup', [('base', 0, OUT + '/old/romfs')])
make_nup.make(OUT + '/nup/apart/b.NUP', [('update', 65536, OUT + '/update alone/romfs')])
make_nup.make(OUT + '/nup/other.nup', [('base', 0, OUT + '/images/old')])
with open(OUT + '/images/new/Romfs of the game', 'rb') as f: whole = f.read()
put('cut/romfs.bin', whole[:-1])
put('packages/game.NSP', b'\1' * 0x400)
put('packages without a name/file', b'PFS0' + b'\0' * 0x400)
put('text/notes.txt', b'nothing')
# A file that ends before its own end, in the game and healed by the update; and one only the update has cut.
game('damaged', OLD)
put('damaged/ui/a.msbt', b'MsgStdBn' + b'\0' * 10 + (999).to_bytes(4, 'little') + b'\0' * 40)
game('healing', NEW, ())
put('healing/ui/a.msbt', b'MsgStdBn' + b'\0' * 10 + (62).to_bytes(4, 'little') + b'\0' * 40)
