#!/usr/bin/env python3
"""The console over FTP (OunceShell's FTP server), run in the image by the kit's 2-send-to-switch and get-logs.

  console.py send <ip[:port]> <result folder> [dump [update]]   program and shaders, then the game, straight from the dump
  console.py logs <ip[:port]> <result folder>                   what the game wrote about its last run

The game is never staged on the PC: each WAD is compressed into a temporary file, sent and removed, so it needs about
1 GB of free space instead of 24. Files are written over the old ones, with no backup. A file is noted in
<result>/sent.json once the console reports its whole size, so running it again goes on where it stopped.
"""
import ftplib
import json
import os
import queue
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'scripts'))
import pacote  # noqa: E402

SD = '/switch/gow3'
LINKS = int(os.environ.get('LINKS', '2'))  # files sent at once
LOGS = ('boot.txt', 'status.txt', 'crash.txt', 'gow3.log', 'stderr.log', 'gow3_nx.ini', 'receitas_proprias.tsv',
        'ingredientes.tsv')


def connect(where):
    host, _, port = where.partition(':')
    f = ftplib.FTP()
    f.connect(host, int(port or 1337), timeout=30)
    f.login()
    f.voidcmd('TYPE I')
    return f


def remote_size(f, path):
    try:
        return f.size(path)
    except ftplib.error_perm:
        return None


class Sender:
    def __init__(self, where, state):
        self.where, self.state_path = where, state
        try:
            self.state = json.loads(state.read_text())
        except (OSError, ValueError):
            self.state = {}
        self.lock, self.made = threading.Lock(), set()
        self.sent = self.total = self.files = self.count = 0
        self.failed = []
        self.start = time.time()

    def key(self, src):
        st = src.stat()
        return [st.st_size, int(st.st_mtime)]

    def fresh(self, src, dst):
        return self.state.get(dst) == self.key(src)

    def mkdirs(self, f, folder):
        with self.lock:
            if folder in self.made or folder in ('', '/'):
                return
        self.mkdirs(f, os.path.dirname(folder))
        try:
            f.mkd(folder)
        except ftplib.error_perm:
            pass  # there already
        with self.lock:
            self.made.add(folder)

    def put(self, f, src, dst):
        self.mkdirs(f, os.path.dirname(dst))

        def step(block):
            with self.lock:
                self.sent += len(block)
        with open(src, 'rb') as h:
            f.storbinary('STOR ' + dst, h, 1 << 18, step)
        want, got = os.path.getsize(src), remote_size(f, dst)
        if got is not None and got != want:
            raise OSError(f'the console has {got} of {want} bytes')

    def worker(self, jobs):
        f = None
        while True:
            try:
                original, src, dst, temporary = jobs.get(timeout=1)
            except queue.Empty:
                if self.closed:
                    return
                continue
            error = None
            for attempt in range(4):
                try:
                    f = f or connect(self.where)
                    self.put(f, src, dst)
                    error = None
                    break
                except (OSError, EOFError, ftplib.Error) as e:
                    error, f = e, None
                    time.sleep(2 * attempt + 1)
            with self.lock:
                if error:
                    self.failed.append((dst, str(error)))
                else:
                    self.count += 1
                    self.state[dst] = self.key(original)
                    self.state_path.write_text(json.dumps(self.state))
            if temporary:
                os.unlink(src)
                self.room.release()
            jobs.task_done()

    def report(self):
        while not self.closed:
            time.sleep(10)
            with self.lock:
                s, el = self.sent, time.time() - self.start
                print(f'    {self.count} of {self.files} files, {s / 1e9:.2f} GB sent, {s / 1e6 / el:.1f} MB/s', flush=True)

    def run(self, plain, wads, pack):
        """plain: (source, destination); wads: the same, compressed on the way."""
        jobs, self.closed, self.room = queue.Queue(maxsize=64), False, threading.Semaphore(LINKS + 1)
        self.files = len(plain) + len(wads)
        threads = [threading.Thread(target=self.worker, args=(jobs,), daemon=True) for _ in range(LINKS)]
        for t in threads:
            t.start()
        threading.Thread(target=self.report, daemon=True).start()
        for src, dst in plain:
            jobs.put((src, src, dst, False))
        with tempfile.TemporaryDirectory() as tmp:
            for i, (src, dst) in enumerate(wads):
                self.room.acquire()  # the disk holds a few compressed WADs at most
                out, listing = Path(tmp) / f'{i}.wad', Path(tmp) / 'list.txt'
                listing.write_text(f'{src}\t{out}\n')
                r = subprocess.run([pack, '-j', '1', '-n', '6', listing], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
                if r.returncode or not out.is_file():
                    with self.lock:
                        self.failed.append((dst, 'compression failed (a damaged WAD in the dump?): ' + r.stdout[-200:]))
                    self.room.release()
                    continue
                jobs.put((src, out, dst, True))
            jobs.join()
            self.closed = True
            for t in threads:
                t.join()


def send(where, result, dump, update):
    s = Sender(where, result / 'sent.json')
    connect(where).quit()  # a clear error now if the console is not there
    plain = [(p, '/' + p.relative_to(result / 'sd').as_posix()) for p in sorted((result / 'sd').rglob('*')) if p.is_file()]
    if any(p.name == 'gow3_switch.nro' for p, _ in plain):
        sys.exit('a Switch 1 program is in the package: not sent')
    wads = []
    if dump:
        files = {}
        for root in [dump] + ([update] if update else []):  # the update over the base
            for p in root.rglob('*'):
                rel = p.relative_to(root).as_posix()
                if p.is_file() and not pacote.is_bonus(rel):
                    files[rel] = p
        for rel, p in sorted(files.items()):
            (wads if pacote.is_wad(rel) and pacote.wadz_plain_size(p) is None else plain).append(
                (p, f'/gow3-game/{pacote.TITLE}/{rel}'))
    before = len(plain) + len(wads)
    plain, wads = ([x for x in part if not s.fresh(*x)] for part in (plain, wads))
    size = sum(p.stat().st_size for p, _ in plain) + sum(p.stat().st_size for p, _ in wads) * 2 // 3
    print(f'    {before} files, {before - len(plain) - len(wads)} already there; {len(plain) + len(wads)} to send, about {size / 1e9:.1f} GB', flush=True)
    s.run(plain, wads, ROOT / 'out/wadz_pack')
    for dst, why in s.failed:
        print(f'    NOT SENT {dst}: {why}')
    print(f'    {s.count} files sent, {s.sent / 1e9:.2f} GB in {(time.time() - s.start) / 60:.0f} min' + ('' if not s.failed else '; run it again for the rest'))
    return 1 if s.failed else 0


def logs(where, result):
    f = connect(where)
    out = result / 'logs' / time.strftime('%Y%m%d-%H%M%S')
    out.mkdir(parents=True)
    got = 0
    for name in LOGS:
        if remote_size(f, f'{SD}/{name}') is None:
            continue
        with open(out / name, 'wb') as h:
            f.retrbinary(f'RETR {SD}/{name}', h.write)
        got += 1
        print(f'    {name}: {(out / name).stat().st_size} bytes')
    f.quit()
    print(f'    {got} files in out/logs/{out.name}')
    boot = out / 'boot.txt'
    if boot.is_file():
        print('    last start-up steps:\n' + '\n'.join('      ' + x for x in boot.read_text(errors='replace').splitlines()[-6:]))
    crash = out / 'crash.txt'
    if crash.is_file():
        print('    last crash:\n' + '\n'.join('      ' + x[:200] for x in crash.read_text(errors='replace').splitlines()[-4:]))
    return 0 if got else 1


def main():
    a = sys.argv[1:]
    if len(a) < 3 or a[0] not in ('send', 'logs'):
        sys.exit(__doc__)
    try:
        if a[0] == 'logs':
            return logs(a[1], Path(a[2]))
        return send(a[1], Path(a[2]), Path(a[3]) if len(a) > 3 else None, Path(a[4]) if len(a) > 4 else None)
    except OSError as e:
        sys.exit(f'The console did not answer at {a[1]} ({e}). Open OunceShell\'s FTP on it, keep it awake, and check the address.')


if __name__ == '__main__':
    sys.exit(main())
