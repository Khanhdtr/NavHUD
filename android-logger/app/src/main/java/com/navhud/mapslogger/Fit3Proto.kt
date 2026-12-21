package com.navhud.mapslogger

/**
 * Gói tin gửi sang đồng hồ Galaxy Fit3 (app NavHUD .f3x trong fit3/app/navhud.c).
 *
 * Đồng hồ không có bộ xử lý riêng cho app: điện thoại ghi một khung của giao thức phụ kiện Samsung
 * lên dịch vụ số 25 (không ai nhận), firmware bỏ qua nhưng giữ bản sao trong RAM vài giây,
 * app trên đồng hồ quét RAM tìm dấu hiệu "NHD1". Xem fit3-toolkit/docs/ble.md.
 *
 * Bản tin NavHUD: "NHD1" SEQ(2) TYPE(1) LEN(2) PAYLOAD CRC16-CCITT(2, byte thấp trước, tính từ TYPE đến hết PAYLOAD).
 * Khung Samsung: L L | 00 00 19 19 bản-tin | CRC16-ARC (byte cao trước) của phần giữa.
 */
object Fit3Proto {
    val SERVICE: java.util.UUID = java.util.UUID.fromString("00001a1a-0000-1000-8000-00805f9b34fb")
    val WRITE: java.util.UUID = java.util.UUID.fromString("63e30bad-4206-4596-839f-e47cbf7a4b5d")

    const val ACC_SERVICE = 25            // số dịch vụ không có bộ xử lý trên đồng hồ
    const val MSG_ICON_PART = 0x21
    const val ICON_PARTS = 2
    const val BODY_MAX = 255

    private val MARK = "NHD1".toByteArray(Charsets.US_ASCII)

    /** CRC16-ARC (đa thức đảo 0xA001, khởi đầu 0) của giao thức phụ kiện Samsung. */
    fun crcArc(d: ByteArray): Int {
        var crc = 0
        for (b in d) {
            crc = crc xor (b.toInt() and 0xFF)
            repeat(8) { crc = if (crc and 1 != 0) (crc ushr 1) xor 0xA001 else crc ushr 1 }
        }
        return crc and 0xFFFF
    }

    /** Bản tin NavHUD với số thứ tự [seq] (0..65535, tăng dần). */
    fun message(seq: Int, type: Int, payload: ByteArray): ByteArray {
        val m = ByteArray(4 + 2 + 3 + payload.size + 2)
        System.arraycopy(MARK, 0, m, 0, 4)
        m[4] = (seq and 0xFF).toByte(); m[5] = ((seq shr 8) and 0xFF).toByte()
        m[6] = type.toByte()
        m[7] = (payload.size and 0xFF).toByte(); m[8] = (payload.size shr 8).toByte()
        System.arraycopy(payload, 0, m, 9, payload.size)
        val c = HudProto.crc16(m.copyOfRange(6, 9 + payload.size))
        m[m.size - 2] = (c and 0xFF).toByte(); m[m.size - 1] = (c shr 8).toByte()
        return m
    }

    /** Khung đơn (loại 0, số 0) trên dịch vụ [service] mang [msg]. Null nếu quá dài cho một khung. */
    fun frame(service: Int, msg: ByteArray): ByteArray? {
        val body = ByteArray(4 + msg.size)
        body[0] = 0; body[1] = 0
        body[2] = service.toByte(); body[3] = service.toByte()
        System.arraycopy(msg, 0, body, 4, msg.size)
        if (body.size > BODY_MAX) return null
        val c = crcArc(body)
        val f = ByteArray(2 + body.size + 2)
        f[0] = body.size.toByte(); f[1] = body.size.toByte()
        System.arraycopy(body, 0, f, 2, body.size)
        f[f.size - 2] = (c shr 8).toByte(); f[f.size - 1] = (c and 0xFF).toByte()
        return f
    }

    /** Ảnh mũi tên 48x48 1 bit (288 byte) cắt làm [ICON_PARTS] phần: hash u32, w, h, phần, số phần, 144 byte. */
    fun iconParts(bits: ByteArray): List<ByteArray> {
        val h = HudProto.iconHash(bits)
        val n = bits.size / ICON_PARTS
        return (0 until ICON_PARTS).map { i ->
            val p = ByteArray(8 + n)
            for (k in 0..3) p[k] = ((h shr (8 * k)) and 0xFF).toByte()
            p[4] = HudProto.ICON_SIZE.toByte(); p[5] = HudProto.ICON_SIZE.toByte()
            p[6] = i.toByte(); p[7] = ICON_PARTS.toByte()
            System.arraycopy(bits, i * n, p, 8, n)
            p
        }
    }
}
