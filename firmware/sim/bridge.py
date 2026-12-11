"""Cau noi dien thoai <-> bo gia lap firmware, chay theo thoi gian that.

Dien thoai (app ban debug) noi vao cong TCP 47800 qua cap USB. Chay tu thu muc firmware:
    make hudsim
    adb reverse tcp:47800 tcp:47800
    ../tools/venv/bin/python sim/bridge.py
    adb shell am start-foreground-service -n com.navhud.mapslogger/.HudService -a start --es transport tcp

Moi goi truyen dang [do dai 1 byte][du lieu], y nhu mot goi Bluetooth. Phan loi firmware chay trong
build/hudsim nhan dung nhung goi do. Man hinh OLED gia lap duoc luu lien tuc ra build/live.png.
"""
import argparse
import os
import socket
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hudsim import HudSim

HERE = os.path.dirname(os.path.abspath(__file__))

ap = argparse.ArgumentParser()
ap.add_argument("--port", type=int, default=47800)
ap.add_argument("--png", default=os.path.join(HERE, "..", "build", "live.png"))
ap.add_argument("--seconds", type=float, default=0, help="tu thoat sau so giay nay (0 = chay mai)")
ap.add_argument("--shots", default="", help="thu muc luu anh moi khi man hinh doi")
args = ap.parse_args()

sim = HudSim()
sim.auto_icons = False
srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
srv.bind(("127.0.0.1", args.port))
srv.listen(1)
srv.settimeout(0.02)
print("cho dien thoai noi vao cong %d ..." % args.port, flush=True)

conn = None
buf = b""
sent_tx = 0
last = time.monotonic()
last_png = 0.0
last_pix = None
shot_no = 0
t_end = time.monotonic() + args.seconds if args.seconds else None
rx_pkts = tx_pkts = 0


def log(msg):
    print("%s  %s" % (time.strftime("%H:%M:%S"), msg), flush=True)


def flush_tx():
    """Chuyen cac goi firmware vua phat ra sang dien thoai."""
    global sent_tx, tx_pkts, conn
    while sent_tx < len(sim.tx_packets):
        pkt = sim.tx_packets[sent_tx]
        sent_tx += 1
        if conn:
            try:
                conn.sendall(bytes([len(pkt)]) + pkt)
                tx_pkts += 1
            except OSError:
                drop()
    for mtype, payload in sim.take():
        log("HUD -> app  loai 0x%02x, %d byte" % (mtype, len(payload)))


def drop():
    global conn, buf
    if conn:
        try:
            conn.close()
        except OSError:
            pass
        conn = None
        buf = b""
        sim.disconnect()
        log("dien thoai da ngat")


try:
    while t_end is None or time.monotonic() < t_end:
        if conn is None:
            try:
                conn, addr = srv.accept()
                conn.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
                conn.settimeout(0.02)
                sim.tx_packets.clear()
                sent_tx = 0
                sim.connect()
                log("dien thoai da noi")
            except socket.timeout:
                pass
        else:
            try:
                data = conn.recv(4096)
                if not data:
                    drop()
                else:
                    buf += data
                    while buf and len(buf) >= 1 + buf[0]:
                        n = buf[0]
                        pkt, buf = buf[1:1 + n], buf[1 + n:]
                        rx_pkts += 1
                        sim.send_packet(pkt)
                        flush_tx()
            except socket.timeout:
                pass
            except OSError:
                drop()

        now = time.monotonic()
        ms = int((now - last) * 1000)
        if ms >= 20:
            last += ms / 1000.0
            sim.tick(ms)
            flush_tx()
        if now - last_png >= 0.25:
            last_png = now
            pix = sim.screenshot().tobytes()
            if pix != last_pix:
                last_pix = pix
                tmp = args.png + ".tmp.png"
                sim.save_png(tmp)
                os.replace(tmp, args.png)
                if args.shots:
                    os.makedirs(args.shots, exist_ok=True)
                    shot_no += 1
                    sim.save_png(os.path.join(args.shots, "%04d.png" % shot_no))
except KeyboardInterrupt:
    pass
st = sim.stats()
log("ket thuc: nhan %d goi, gui %d goi, thong ke firmware: %s" % (rx_pkts, tx_pkts, st))
sim.close()
