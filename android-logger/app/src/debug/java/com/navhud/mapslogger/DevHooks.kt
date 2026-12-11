package com.navhud.mapslogger

import android.os.Handler
import android.os.Looper
import android.util.Log
import java.io.InputStream
import java.io.OutputStream
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.LinkedBlockingQueue

/**
 * Công cụ chỉ có trong bản debug: nối bộ giả lập trên máy tính và ghi log ra logcat.
 * Bản release có tệp cùng tên nhưng rỗng (src/release).
 */
object DevHooks {
    const val DEBUG = true

    /** Kênh truyền thay thế cho Bluetooth, hoặc null nếu không có. */
    fun transport(kind: String, cb: HudTransport.Callbacks): HudTransport? =
        if (kind == "tcp") TcpTransport(cb) else null

    fun log(tag: String, s: String) { Log.i(tag, s) }
}

/* ------------------------------------------------------------------ nối bộ giả lập trên máy tính */

/**
 * Dùng khi chưa có mạch thật: nối tới chương trình giả lập firmware chạy trên máy tính
 * qua cáp USB (adb reverse tcp:47800 tcp:47800). Mỗi gói truyền dạng [độ dài 1 byte][dữ liệu].
 */
class TcpTransport(private val cb: HudTransport.Callbacks,
                   private val host: String = "127.0.0.1", private val port: Int = 47800) : HudTransport {
    private val main = Handler(Looper.getMainLooper())
    private val queue = LinkedBlockingQueue<ByteArray>()
    @Volatile private var running = false
    @Volatile private var socket: Socket? = null
    private var thread: Thread? = null

    override fun start() {
        running = true
        thread = Thread({ loop() }, "HudTcp").also { it.start() }
    }

    override fun stop() {
        running = false
        try { socket?.close() } catch (_: Throwable) {}
        thread?.interrupt()
    }

    override fun send(pkt: ByteArray) { if (socket != null) queue.offer(pkt) }

    private fun loop() {
        while (running) {
            var writer: Thread? = null
            try {
                main.post { cb.onStatus("đang nối bộ giả lập $host:$port") }
                val s = Socket()
                s.tcpNoDelay = true
                s.connect(InetSocketAddress(host, port), 3000)
                socket = s
                queue.clear()
                val out: OutputStream = s.getOutputStream()
                val inp: InputStream = s.getInputStream()
                writer = Thread({
                    try {
                        while (running && !s.isClosed) {
                            val p = queue.take()
                            out.write(p.size); out.write(p); out.flush()
                        }
                    } catch (_: Throwable) { try { s.close() } catch (_: Throwable) {} }
                }, "HudTcpW").also { it.start() }
                main.post { cb.onStatus("đã nối bộ giả lập"); cb.onReady() }
                while (running) {
                    val n = inp.read()
                    if (n < 0) break
                    val p = ByteArray(n)
                    var got = 0
                    while (got < n) {
                        val r = inp.read(p, got, n - got)
                        if (r < 0) throw java.io.EOFException()
                        got += r
                    }
                    main.post { cb.onPacket(p) }
                }
            } catch (_: Throwable) {
            } finally {
                val had = socket != null
                try { socket?.close() } catch (_: Throwable) {}
                socket = null
                writer?.interrupt()
                if (had) main.post { cb.onLost() }
            }
            if (running) {
                main.post { cb.onStatus("chưa nối được bộ giả lập, thử lại") }
                try { Thread.sleep(2000) } catch (_: InterruptedException) {}
            }
        }
    }
}
