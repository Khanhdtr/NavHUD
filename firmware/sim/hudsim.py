"""Dieu khien chuong trinh gia lap firmware (build/hudsim) tu Python."""
import os
import subprocess

from hudproto import (Packetizer, Reassembler, MSG_ICON, MSG_ICON_REQ, icon_payload, icon_hash)

HERE = os.path.dirname(os.path.abspath(__file__))
# Bien moi truong HUDSIM_EXE cho phep thu ban dung khac (vi du ban cau hinh SH1106)
DEFAULT_EXE = os.environ.get("HUDSIM_EXE") or os.path.join(HERE, "..", "build", "hudsim")


class HudSim:
    def __init__(self, exe=DEFAULT_EXE, start_ms=0):
        self.p = subprocess.Popen([exe, str(start_ms)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True, bufsize=1)
        self.pk = Packetizer()
        self.ra = Reassembler()
        self.msgs = []          # ban tin HUD gui len: (type, payload)
        self.tx_packets = []    # goi tho HUD gui len
        self.icons = {}         # hash -> bits, de tu tra loi khi HUD hoi anh
        self.auto_icons = True

    def close(self):
        try:
            self._cmd("quit")
        except Exception:
            pass
        self.p.wait(timeout=5)

    def _cmd(self, line):
        self.p.stdin.write(line + "\n")
        self.p.stdin.flush()
        out, pending = [], []
        while True:
            l = self.p.stdout.readline()
            if not l:
                raise RuntimeError("hudsim da thoat: " + line)
            l = l.rstrip("\n")
            if l == "ok":
                break
            if l.startswith("tx "):
                pkt = bytes.fromhex(l[3:])
                self.tx_packets.append(pkt)
                m = self.ra.feed(pkt)
                if m:
                    self.msgs.append(m)
                    pending.append(m)
            else:
                out.append(l)
        for mtype, payload in pending:      # tra loi yeu cau anh nhu app that
            if mtype == MSG_ICON_REQ and self.auto_icons:
                h = int.from_bytes(payload[:4], "little")
                if h in self.icons:
                    self.send(MSG_ICON, icon_payload(self.icons[h]))
        return out

    def connect(self):
        self.pk = Packetizer()
        self.ra = Reassembler()
        self._cmd("conn")

    def disconnect(self):
        self._cmd("disc")

    def tick(self, ms):
        self._cmd("tick %d" % ms)

    def send_packet(self, pkt: bytes):
        self._cmd("rx " + pkt.hex())

    def send(self, mtype, payload=b"", drop=(), gap_ms=0):
        """Gui mot ban tin. drop = chi so cac goi bi lam roi."""
        for i, pkt in enumerate(self.pk.packets(mtype, payload)):
            if i not in drop:
                self.send_packet(pkt)
            if gap_ms:
                self.tick(gap_ms)

    def add_icon(self, bits: bytes) -> int:
        h = icon_hash(bits)
        self.icons[h] = bits
        return h

    def take(self, mtype=None):
        """Lay va xoa cac ban tin da nhan (loc theo loai neu co)."""
        got = [m for m in self.msgs if mtype is None or m[0] == mtype]
        self.msgs = [m for m in self.msgs if not (mtype is None or m[0] == mtype)]
        return got

    def stats(self) -> dict:
        line = self._cmd("stats")[0]
        return {k: int(v) for k, v in (kv.split("=") for kv in line.split()[1:])}

    def raw_fb(self):
        parts = self._cmd("fb")[0].split()
        return parts[1] == "1", int(parts[2]), bytes.fromhex(parts[3])

    def screenshot(self):
        """Anh 128x64 dung nhu man hinh se hien."""
        from PIL import Image
        on, contrast, fb = self.raw_fb()
        im = Image.new("1", (128, 64), 0)
        px = im.load()
        for page in range(8):
            for col in range(128):
                b = fb[page * 128 + col]
                for bit in range(8):
                    if b & (1 << bit):
                        px[col, page * 8 + bit] = 1
        return im

    def save_png(self, path, scale=4):
        """Luu anh phong to, mau giong OLED, de xem bang mat."""
        from PIL import Image, ImageDraw
        on, contrast, _ = self.raw_fb()
        im = self.screenshot()
        level = 70 + int(185 * contrast / 255) if on else 0
        color = (int(level * 0.55), level, level)
        big = Image.new("RGB", (128 * scale + 16, 64 * scale + 16), (38, 38, 38))
        d = ImageDraw.Draw(big)
        d.rectangle([8, 8, 8 + 128 * scale - 1, 8 + 64 * scale - 1], fill=(0, 0, 0))
        src = im.load()
        for y in range(64):
            for x in range(128):
                if src[x, y]:
                    x0, y0 = 8 + x * scale, 8 + y * scale
                    d.rectangle([x0, y0, x0 + scale - 2, y0 + scale - 2], fill=color)
        big.save(path)
        return im
