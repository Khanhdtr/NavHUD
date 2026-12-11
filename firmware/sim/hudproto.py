"""NavHUD - giao thuc phia dien thoai viet bang Python, dung cho gia lap va kiem thu.
Phai khop voi firmware/core/hud_proto.h va lop Kotlin trong app."""
import struct
import zlib

PKT_DATA_MAX = 19

MSG_PING, MSG_HELLO_REQ = 0x01, 0x02
MSG_NAV, MSG_NAV_CLEAR, MSG_SPEED = 0x10, 0x11, 0x12
MSG_ICON = 0x20
MSG_DISPLAY_TEST, MSG_SETTINGS = 0x30, 0x31
MSG_PONG, MSG_HELLO, MSG_ICON_REQ, MSG_TEST_RESULT = 0x81, 0x82, 0x90, 0xA0

TAG_DIST, TAG_ROAD, TAG_DESC, TAG_ETE, TAG_TOTAL, TAG_ETA, TAG_ICON = 1, 2, 3, 4, 5, 6, 7

ICON_W = ICON_H = 48
LIMITS = {TAG_DIST: 15, TAG_ROAD: 63, TAG_DESC: 31, TAG_ETE: 15, TAG_TOTAL: 15, TAG_ETA: 7}


def crc16(data: bytes) -> int:
    crc = 0xFFFF
    for b in data:
        crc ^= b << 8
        for _ in range(8):
            crc = ((crc << 1) ^ 0x1021) & 0xFFFF if crc & 0x8000 else (crc << 1) & 0xFFFF
    return crc


def encode_message(mtype: int, payload: bytes = b"") -> bytes:
    body = bytes([mtype]) + struct.pack("<H", len(payload)) + payload
    return body + struct.pack("<H", crc16(body))


class Packetizer:
    """Cat ban tin thanh cac goi <= 20 byte, danh so thu tu lien tuc."""

    def __init__(self):
        self.seq = 0

    def packets(self, mtype: int, payload: bytes = b""):
        msg = encode_message(mtype, payload)
        out = []
        for pos in range(0, len(msg), PKT_DATA_MAX):
            hdr = (self.seq & 0x7F) | (0x80 if pos == 0 else 0)
            out.append(bytes([hdr]) + msg[pos:pos + PKT_DATA_MAX])
            self.seq = (self.seq + 1) & 0x7F
        return out


class Reassembler:
    """Ghep cac goi nhan tu HUD thanh ban tin."""

    def __init__(self):
        self.buf = None
        self.next_seq = 0
        self.errors = 0

    def feed(self, pkt: bytes):
        if len(pkt) < 2:
            return None
        hdr, seq = pkt[0], pkt[0] & 0x7F
        if hdr & 0x80:
            self.buf = bytearray()
        elif self.buf is None or seq != self.next_seq:
            self.buf = None
            self.errors += 1
            return None
        self.next_seq = (seq + 1) & 0x7F
        self.buf += pkt[1:]
        if len(self.buf) >= 3:
            need = 3 + struct.unpack_from("<H", self.buf, 1)[0] + 2
            if len(self.buf) >= need:
                msg, self.buf = bytes(self.buf[:need]), None
                if struct.unpack_from("<H", msg, need - 2)[0] != crc16(msg[:-2]):
                    self.errors += 1
                    return None
                return msg[0], msg[3:-2]
        return None


def _cut_utf8(s: str, limit: int) -> bytes:
    b = s.encode("utf-8")
    while len(b) > limit:
        s = s[:-1]
        b = s.encode("utf-8")
    return b


def nav_payload(dist="", road="", desc="", ete="", total="", eta="", icon_hash=None) -> bytes:
    out = bytearray()
    for tag, val in ((TAG_DIST, dist), (TAG_ROAD, road), (TAG_DESC, desc),
                     (TAG_ETE, ete), (TAG_TOTAL, total), (TAG_ETA, eta)):
        if val:
            b = _cut_utf8(val.replace(" ", " "), LIMITS[tag])
            out += bytes([tag, len(b)]) + b
    if icon_hash is not None:
        out += bytes([TAG_ICON, 4]) + struct.pack("<I", icon_hash)
    return bytes(out)


def icon_hash(bits: bytes) -> int:
    return zlib.crc32(bits) & 0xFFFFFFFF


def icon_payload(bits: bytes) -> bytes:
    assert len(bits) == ICON_W * ICON_H // 8
    return struct.pack("<IBB", icon_hash(bits), ICON_W, ICON_H) + bits


def icon_bits_from_image(im) -> bytes:
    """Anh mui ten cua Google Maps -> 48x48, 1 bit moi diem (bit cao truoc), sang = phan khong trong suot."""
    from PIL import Image
    im = im.convert("RGBA").resize((ICON_W, ICON_H), Image.BILINEAR)
    alpha = im.getchannel("A")
    out = bytearray(ICON_W * ICON_H // 8)
    px = alpha.load()
    for y in range(ICON_H):
        for x in range(ICON_W):
            if px[x, y] >= 128:
                out[y * (ICON_W // 8) + x // 8] |= 0x80 >> (x & 7)
    return bytes(out)


def parse_hello(p: bytes) -> dict:
    v = struct.unpack("<BBBBBBBBHIHHBB", p[:20])
    keys = ("proto", "fw_major", "fw_minor", "reset_reason", "fault", "icon_w", "icon_h", "icon_slots",
            "max_payload", "uptime_s", "rx_errors", "oled_errors", "flush_ms_max", "oled_ok")
    d = dict(zip(keys, v))
    if len(p) >= 22:
        d["stack_free"] = struct.unpack_from("<H", p, 20)[0]
    return d
