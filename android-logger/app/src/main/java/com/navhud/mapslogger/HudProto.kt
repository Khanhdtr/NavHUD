package com.navhud.mapslogger

import android.graphics.Bitmap
import java.text.Normalizer
import java.util.UUID
import java.util.zip.CRC32

/**
 * Giao thức truyền tin giữa app và HUD. Phải khớp với firmware/core/hud_proto.h.
 *
 * Gói BLE (tối đa 20 byte): [hdr][data...], hdr bit7 = gói đầu bản tin, bit6..0 = số thứ tự.
 * Bản tin: TYPE(1) LEN(2, byte thấp trước) PAYLOAD CRC16(2).
 */
object HudProto {
    val NUS_SERVICE: UUID = UUID.fromString("6E400001-B5A3-F393-E0A9-E50E24DCCA9E")
    val NUS_RX: UUID = UUID.fromString("6E400002-B5A3-F393-E0A9-E50E24DCCA9E")   // app ghi vào
    val NUS_TX: UUID = UUID.fromString("6E400003-B5A3-F393-E0A9-E50E24DCCA9E")   // HUD báo về

    const val MSG_PING = 0x01
    const val MSG_HELLO_REQ = 0x02
    const val MSG_NAV = 0x10
    const val MSG_NAV_CLEAR = 0x11
    const val MSG_SPEED = 0x12
    const val MSG_ICON = 0x20
    const val MSG_DISPLAY_TEST = 0x30
    const val MSG_SETTINGS = 0x31
    const val MSG_PONG = 0x81
    const val MSG_HELLO = 0x82
    const val MSG_ICON_REQ = 0x90
    const val MSG_TEST_RESULT = 0xA0

    private const val TAG_DIST = 1
    private const val TAG_ROAD = 2
    private const val TAG_DESC = 3
    private const val TAG_ETE = 4
    private const val TAG_TOTAL = 5
    private const val TAG_ETA = 6
    private const val TAG_ICON = 7

    const val PKT_DATA_MAX = 19
    const val ICON_SIZE = 48
    const val PING_MAX = 64

    fun crc16(d: ByteArray, len: Int = d.size): Int {
        var crc = 0xFFFF
        for (i in 0 until len) {
            crc = crc xor ((d[i].toInt() and 0xFF) shl 8)
            repeat(8) { crc = if (crc and 0x8000 != 0) ((crc shl 1) xor 0x1021) and 0xFFFF else (crc shl 1) and 0xFFFF }
        }
        return crc
    }

    fun message(type: Int, payload: ByteArray = ByteArray(0)): ByteArray {
        val m = ByteArray(3 + payload.size + 2)
        m[0] = type.toByte()
        m[1] = (payload.size and 0xFF).toByte()
        m[2] = (payload.size shr 8).toByte()
        System.arraycopy(payload, 0, m, 3, payload.size)
        val c = crc16(m, 3 + payload.size)
        m[m.size - 2] = (c and 0xFF).toByte()
        m[m.size - 1] = (c shr 8).toByte()
        return m
    }

    /** Cắt bản tin thành các gói, đánh số thứ tự liên tục qua các bản tin. */
    class Packetizer {
        private var seq = 0
        fun packets(type: Int, payload: ByteArray = ByteArray(0)): List<ByteArray> {
            val m = message(type, payload)
            val out = ArrayList<ByteArray>()
            var pos = 0
            while (pos < m.size) {
                val n = minOf(PKT_DATA_MAX, m.size - pos)
                val p = ByteArray(n + 1)
                p[0] = ((seq and 0x7F) or (if (pos == 0) 0x80 else 0)).toByte()
                System.arraycopy(m, pos, p, 1, n)
                out.add(p)
                seq = (seq + 1) and 0x7F
                pos += n
            }
            return out
        }
    }

    /** Ghép các gói HUD gửi lên thành bản tin. Trả về (loại, nội dung) khi đủ và đúng CRC. */
    class Reassembler {
        private var buf: ByteArray? = null
        private var len = 0
        private var nextSeq = 0
        var errors = 0
            private set

        fun feed(pkt: ByteArray): Pair<Int, ByteArray>? {
            if (pkt.size < 2) return null
            val hdr = pkt[0].toInt() and 0xFF
            val seq = hdr and 0x7F
            if (hdr and 0x80 != 0) {
                buf = ByteArray(512); len = 0
            } else if (buf == null || seq != nextSeq) {
                buf = null; errors++
                return null
            }
            nextSeq = (seq + 1) and 0x7F
            val b = buf!!
            if (len + pkt.size - 1 > b.size) { buf = null; errors++; return null }
            System.arraycopy(pkt, 1, b, len, pkt.size - 1)
            len += pkt.size - 1
            if (len >= 3) {
                val plen = (b[1].toInt() and 0xFF) or ((b[2].toInt() and 0xFF) shl 8)
                val need = 3 + plen + 2
                if (need > b.size) { buf = null; errors++; return null }
                if (len >= need) {
                    buf = null
                    val got = (b[need - 2].toInt() and 0xFF) or ((b[need - 1].toInt() and 0xFF) shl 8)
                    if (got != crc16(b, need - 2)) { errors++; return null }
                    return (b[0].toInt() and 0xFF) to b.copyOfRange(3, 3 + plen)
                }
            }
            return null
        }
    }

    /** Chuẩn hoá chữ: dạng dựng sẵn (một mã cho mỗi chữ có dấu), bỏ khoảng trắng đặc biệt. */
    fun clean(s: String): String =
        Normalizer.normalize(s, Normalizer.Form.NFC)
            .replace(' ', ' ').replace(' ', ' ').replace(' ', ' ').trim()

    private fun cutUtf8(s: String, maxBytes: Int): ByteArray {
        var t = clean(s)
        var b = t.toByteArray(Charsets.UTF_8)
        while (b.size > maxBytes && t.isNotEmpty()) {
            t = t.substring(0, t.length - 1)
            if (t.isNotEmpty() && Character.isHighSurrogate(t.last())) t = t.substring(0, t.length - 1)
            b = t.toByteArray(Charsets.UTF_8)
        }
        return b
    }

    private fun put(out: java.io.ByteArrayOutputStream, tag: Int, s: String, max: Int) {
        if (s.isBlank()) return
        val b = cutUtf8(s, max)
        if (b.isEmpty()) return
        out.write(tag); out.write(b.size); out.write(b)
    }

    fun navPayload(dist: String, road: String, desc: String, ete: String, total: String, eta: String,
                   iconHash: Long?): ByteArray {
        val o = java.io.ByteArrayOutputStream()
        put(o, TAG_DIST, dist, 15)
        put(o, TAG_ROAD, road, 63)
        put(o, TAG_DESC, desc, 31)
        put(o, TAG_ETE, ete, 15)
        put(o, TAG_TOTAL, total, 15)
        put(o, TAG_ETA, eta, 7)
        if (iconHash != null) {
            o.write(TAG_ICON); o.write(4)
            for (i in 0..3) o.write(((iconHash shr (8 * i)) and 0xFF).toInt())
        }
        return o.toByteArray()
    }

    /** Ảnh mũi tên -> 48x48, 1 bit mỗi điểm (bit cao trước), điểm sáng = phần không trong suốt. */
    fun iconBits(src: Bitmap): ByteArray {
        val b = if (src.width == ICON_SIZE && src.height == ICON_SIZE) src
                else Bitmap.createScaledBitmap(src, ICON_SIZE, ICON_SIZE, true)
        val px = IntArray(ICON_SIZE * ICON_SIZE)
        b.getPixels(px, 0, ICON_SIZE, 0, 0, ICON_SIZE, ICON_SIZE)
        val out = ByteArray(ICON_SIZE * ICON_SIZE / 8)
        for (i in px.indices) if ((px[i] ushr 24) >= 0x80) out[i / 8] = (out[i / 8].toInt() or (0x80 ushr (i % 8))).toByte()
        return out
    }

    fun iconHash(bits: ByteArray): Long = CRC32().apply { update(bits) }.value

    fun iconPayload(bits: ByteArray): ByteArray {
        val h = iconHash(bits)
        val p = ByteArray(6 + bits.size)
        for (i in 0..3) p[i] = ((h shr (8 * i)) and 0xFF).toByte()
        p[4] = ICON_SIZE.toByte(); p[5] = ICON_SIZE.toByte()
        System.arraycopy(bits, 0, p, 6, bits.size)
        return p
    }

    fun u16(p: ByteArray, o: Int) = (p[o].toInt() and 0xFF) or ((p[o + 1].toInt() and 0xFF) shl 8)
    fun u32(p: ByteArray, o: Int) = u16(p, o).toLong() or (u16(p, o + 2).toLong() shl 16)

    /** Diễn giải bản tin HELLO thành một dòng dễ đọc. */
    fun describeHello(p: ByteArray): String {
        if (p.size < 20) return "HELLO ngắn bất thường (${p.size} byte)"
        val reset = p[3].toInt() and 0xFF
        val why = buildList {
            if (reset == 0) add("cấp nguồn")
            if (reset and 0x01 != 0) add("nút reset")
            if (reset and 0x02 != 0) add("watchdog")
            if (reset and 0x04 != 0) add("reset mềm")
            if (reset and 0x08 != 0) add("lockup")
            if (reset and 0x80 != 0) add("khác")
        }.joinToString("+")
        val fault = when (p[4].toInt()) { 0 -> "không"; 1 -> "lỗi thư viện"; 2 -> "hardfault"; 3 -> "lỗi SoftDevice"; else -> "mã ${p[4]}" }
        val stack = if (p.size >= 22) u16(p, 20).let { if (it == 0xFFFF) "?" else "$it" } else "?"
        return "HUD giao thức v${p[0]}, firmware ${p[1]}.${p[2]}, khởi động do: $why, lỗi lần trước: $fault, " +
            "chạy ${u32(p, 10)} s, lỗi nhận ${u16(p, 14)}, lỗi màn hình ${u16(p, 16)}, " +
            "vẽ lâu nhất ${p[18].toInt() and 0xFF} ms, màn hình ${if (p[19].toInt() != 0) "tốt" else "LỖI"}, ngăn xếp dư $stack"
    }
}
