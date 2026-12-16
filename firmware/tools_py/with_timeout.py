#!/usr/bin/env python3
"""Chay mot lenh va tu dung neu qua so giay cho phep (macOS khong co lenh `timeout`).

    with_timeout.py SO_GIAY -- lenh [doi so ...]

Het gio thi dung ca lenh lan cac tien trinh con (vi du esptool, pyocd), in thong bao va tra ve ma 124.
Dung cho cac lenh make lam viec voi thiet bi, de khong bi treo khi chua cam thiet bi hoac cap loi.
"""
import os
import signal
import subprocess
import sys


def kill_group(p, sig):
    try:
        os.killpg(p.pid, sig)
    except ProcessLookupError:
        pass


def main():
    if len(sys.argv) < 4 or sys.argv[2] != "--":
        print("Cach dung: with_timeout.py SO_GIAY -- lenh [doi so ...]", file=sys.stderr)
        return 2
    limit = float(sys.argv[1])
    p = subprocess.Popen(sys.argv[3:], start_new_session=True)
    try:
        rc = p.wait(timeout=limit)
        return rc if rc >= 0 else 128 - rc
    except subprocess.TimeoutExpired:
        kill_group(p, signal.SIGTERM)
        try:
            p.wait(timeout=3)
        except subprocess.TimeoutExpired:
            kill_group(p, signal.SIGKILL)
            p.wait()
        print("\nQua %g giay ma chua xong, da dung lai. Kiem tra: da cam thiet bi chua, cap co phai cap du lieu khong, "
              "co chuong trinh khac (vi du make monitor) dang giu cong khong. Doi thoi gian: make ... TIMEOUT=60"
              % limit, file=sys.stderr)
        return 124
    except KeyboardInterrupt:
        kill_group(p, signal.SIGTERM)
        p.wait()
        return 130


if __name__ == "__main__":
    sys.exit(main())
