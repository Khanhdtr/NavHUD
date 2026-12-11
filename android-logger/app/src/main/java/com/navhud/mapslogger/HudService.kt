package com.navhud.mapslogger

import android.Manifest
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.content.pm.ServiceInfo
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import java.text.SimpleDateFormat
import java.util.ArrayDeque
import java.util.Date
import java.util.Locale

/**
 * Giữ kết nối với HUD khi app chạy nền và đẩy dữ liệu chỉ đường sang HUD.
 *
 * Trình tự bắt tay mỗi lần nối được:
 *   1. app gửi HELLO_REQ, HUD trả HELLO (phiên bản, lý do khởi động, tình trạng màn hình)
 *   2. app gửi toàn bộ trạng thái hiện tại: NAV (hoặc NAV_CLEAR) + SPEED
 *   3. HUD thiếu ảnh mũi tên nào thì gửi ICON_REQ, app trả ICON
 * Sau đó mỗi khi Google Maps cập nhật thông báo, app gửi NAV mới. Cứ 5 giây app gửi lại
 * trạng thái một lần để HUD luôn đúng kể cả khi có bản tin bị rớt.
 */
class HudService : Service(), LocationListener, HudTransport.Callbacks {

    companion object {
        const val ACTION_START = "start"       // extra "transport": "ble" (mặc định) hoặc "tcp"
        const val ACTION_STOP = "stop"
        const val ACTION_PING = "ping"         // extra "text"
        const val ACTION_TEST = "test"         // extra "mode" 0..5
        const val ACTION_CONTRAST = "contrast" // extra "value" 0..255
        private const val TAG = "HudService"
        private const val RESEND_MS = 5000L
        private const val SPEED_STALE_MS = 5000L

        @Volatile var running = false
        @Volatile var ready = false
        @Volatile var status = "chưa chạy"
        @Volatile var transportName = ""
        var onChange: (() -> Unit)? = null

        // Khung log tạm để theo dõi giai đoạn thử nghiệm (sẽ bỏ khi hoàn thiện)
        private val lines = ArrayDeque<String>()
        private val fmt = SimpleDateFormat("HH:mm:ss.SSS", Locale.US)
        private val main = Handler(Looper.getMainLooper())

        fun log(s: String) {
            Log.i(TAG, s)
            synchronized(lines) {
                lines.addLast("${fmt.format(Date())}  $s")
                while (lines.size > 60) lines.removeFirst()
            }
            main.post { onChange?.invoke() }
        }

        fun logText(): String = synchronized(lines) { lines.toList().asReversed().joinToString("\n") }
    }

    private var transport: HudTransport? = null
    private var pk = HudProto.Packetizer()
    private var ra = HudProto.Reassembler()
    private var lastNav: ByteArray? = null
    private var lastCleared = false
    private var lastSpeed = -2
    private var speedKmh = -1
    private var speedAt = 0L
    private val icons = LinkedHashMap<Long, ByteArray>()      // ảnh đã thấy, để trả lời khi HUD hỏi
    private var iconSrc: android.graphics.Bitmap? = null
    private var iconHash: Long? = null
    private var pingAt = 0L
    private var sentMsgs = 0
    private var recvMsgs = 0
    private val navListener: () -> Unit = { pushState(false) }

    private val resend = object : Runnable {
        override fun run() {
            if (speedKmh >= 0 && SystemClock.elapsedRealtime() - speedAt > SPEED_STALE_MS) speedKmh = -1
            pushState(true)
            main.postDelayed(this, RESEND_MS)
        }
    }

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        goForeground()      // mọi lệnh đều có thể tới khi dịch vụ chưa chạy
        when (intent?.action) {
            ACTION_STOP -> { shutdown(); stopForeground(STOP_FOREGROUND_REMOVE); stopSelf() }
            ACTION_PING -> sendPing(intent.getStringExtra("text") ?: "xin chao HUD")
            ACTION_TEST -> sendTest(intent.getIntExtra("mode", 0))
            ACTION_CONTRAST -> sendMsg(HudProto.MSG_SETTINGS, byteArrayOf(intent.getIntExtra("value", 0xCF).toByte()))
            else -> {
                // intent rỗng = hệ thống tự dựng lại dịch vụ sau khi bị dừng: dùng lại kênh lần trước
                val prefs = getSharedPreferences("hud", Context.MODE_PRIVATE)
                val kind = intent?.getStringExtra("transport") ?: prefs.getString("transport", "ble") ?: "ble"
                prefs.edit().putString("transport", kind).apply()
                startLink(kind)
            }
        }
        if (!running) {     // lệnh lẻ tới khi chưa bật kết nối: không giữ dịch vụ lại
            stopForeground(STOP_FOREGROUND_REMOVE)
            stopSelf()
            return START_NOT_STICKY
        }
        return START_STICKY
    }

    private fun startLink(kind: String) {
        if (running && kind == transportName) return
        shutdown()
        running = true
        transportName = kind
        transport = if (kind == "tcp") TcpTransport(this) else BleTransport(this, this)
        log("bắt đầu, kênh: ${if (kind == "tcp") "bộ giả lập qua USB" else "Bluetooth"}")
        transport?.start()
        NavState.addListener(navListener)
        startSpeed()
        main.postDelayed(resend, RESEND_MS)
    }

    private fun shutdown() {
        if (!running) return
        running = false
        ready = false
        main.removeCallbacks(resend)
        NavState.removeListener(navListener)
        try { (getSystemService(LOCATION_SERVICE) as LocationManager).removeUpdates(this) } catch (_: Throwable) {}
        transport?.stop()
        transport = null
        status = "đã dừng"
        log("đã dừng")
    }

    override fun onDestroy() {
        shutdown()
        super.onDestroy()
    }

    private fun goForeground() {
        val nm = getSystemService(NOTIFICATION_SERVICE) as NotificationManager
        nm.createNotificationChannel(NotificationChannel("hud", "Kết nối HUD", NotificationManager.IMPORTANCE_LOW))
        val n = Notification.Builder(this, "hud")
            .setContentTitle("NavHUD")
            .setContentText("Đang giữ kết nối với màn hình HUD")
            .setSmallIcon(android.R.drawable.stat_sys_data_bluetooth)
            .setOngoing(true)
            .build()
        if (Build.VERSION.SDK_INT >= 29) {
            var type = ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
            if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED)
                type = type or ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION
            startForeground(3, n, type)
        } else startForeground(3, n)
    }

    /* ---------------------------------------------------------------- tốc độ từ GPS */

    @Suppress("MissingPermission")
    private fun startSpeed() {
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED) return
        val lm = getSystemService(Context.LOCATION_SERVICE) as LocationManager
        try { lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1000, 0f, this, Looper.getMainLooper()) } catch (_: Throwable) {}
    }

    override fun onLocationChanged(loc: Location) {
        speedKmh = if (loc.hasSpeed()) Math.round(loc.speed * 3.6f).coerceIn(0, 254) else -1
        speedAt = SystemClock.elapsedRealtime()
        pushState(false)
    }

    /* ---------------------------------------------------------------- kênh truyền gọi lại */

    override fun onStatus(text: String) {
        if (text != status) { status = text; log(text) }
    }

    override fun onReady() {
        pk = HudProto.Packetizer()
        ra = HudProto.Reassembler()
        ready = true
        lastNav = null; lastCleared = false; lastSpeed = -2
        sendMsg(HudProto.MSG_HELLO_REQ)
        pushState(true)
        main.post { onChange?.invoke() }
    }

    override fun onLost() {
        if (ready) log("mất kết nối với HUD")
        ready = false
        main.post { onChange?.invoke() }
    }

    override fun onPacket(pkt: ByteArray) {
        val m = ra.feed(pkt) ?: return
        recvMsgs++
        val p = m.second
        when (m.first) {
            HudProto.MSG_HELLO -> log("← " + HudProto.describeHello(p))
            HudProto.MSG_PONG -> {
                val ms = SystemClock.elapsedRealtime() - pingAt
                log("← HUD gửi lại ${p.size} byte sau $ms ms: \"${String(p, Charsets.UTF_8)}\"")
            }
            HudProto.MSG_ICON_REQ -> if (p.size >= 4) {
                val h = HudProto.u32(p, 0)
                val bits = icons[h]
                if (bits != null) {
                    sendMsg(HudProto.MSG_ICON, HudProto.iconPayload(bits))
                    log("← HUD xin ảnh mũi tên ${"%08x".format(h)}, đã gửi ${bits.size} byte")
                } else log("← HUD xin ảnh ${"%08x".format(h)} nhưng app không còn giữ")
            }
            HudProto.MSG_TEST_RESULT -> if (p.size >= 5) {
                val frames = HudProto.u16(p, 1); val ms = HudProto.u16(p, 3)
                log("← kết quả thử màn hình: $frames khung trong $ms ms = ${"%.1f".format(frames * 1000.0 / ms)} khung/giây")
            }
            else -> log("← bản tin lạ loại 0x${"%02x".format(m.first)} (${p.size} byte)")
        }
    }

    /* ---------------------------------------------------------------- gửi */

    private fun sendMsg(type: Int, payload: ByteArray = ByteArray(0)) {
        val t = transport ?: return
        if (!ready) return
        for (p in pk.packets(type, payload)) t.send(p)
        sentMsgs++
    }

    private fun sendPing(text: String) {
        if (!ready) { log("chưa kết nối HUD, không gửi được"); return }
        var b = text.toByteArray(Charsets.UTF_8)
        if (b.size > HudProto.PING_MAX) b = b.copyOf(HudProto.PING_MAX)
        pingAt = SystemClock.elapsedRealtime()
        sendMsg(HudProto.MSG_PING, b)
        log("→ gửi thử ${b.size} byte: \"$text\"")
    }

    private fun sendTest(mode: Int) {
        if (!ready) { log("chưa kết nối HUD, không gửi được"); return }
        sendMsg(HudProto.MSG_DISPLAY_TEST, byteArrayOf(mode.toByte()))
        log("→ thử màn hình, chế độ $mode")
    }

    /** Gửi trạng thái chỉ đường hiện tại. force = gửi cả khi không đổi. */
    private fun pushState(force: Boolean) {
        if (!ready) return
        if (NavState.active) {
            val bmp = NavState.icon
            if (bmp !== iconSrc) {
                iconSrc = bmp
                iconHash = bmp?.let {
                    val bits = HudProto.iconBits(it)
                    val h = HudProto.iconHash(bits)
                    icons[h] = bits
                    while (icons.size > 24) icons.remove(icons.keys.first())
                    h
                }
            }
            val nav = HudProto.navPayload(NavState.dist, NavState.road, NavState.roadDesc,
                NavState.ete, NavState.totalDist, NavState.eta, iconHash)
            if (force || !nav.contentEquals(lastNav)) {
                sendMsg(HudProto.MSG_NAV, nav)
                if (!nav.contentEquals(lastNav))
                    log("→ chỉ đường: ${NavState.dist} | ${NavState.roadDesc} | ${NavState.road} | ${NavState.ete} · ${NavState.totalDist} · ${NavState.eta}")
                lastNav = nav
            }
            lastCleared = false
        } else if (force || !lastCleared) {
            sendMsg(HudProto.MSG_NAV_CLEAR)
            if (!lastCleared) log("→ hết chỉ đường")
            lastCleared = true
            lastNav = null
        }
        if (force || speedKmh != lastSpeed) {
            sendMsg(HudProto.MSG_SPEED, byteArrayOf((if (speedKmh < 0) 0xFF else speedKmh).toByte()))
            lastSpeed = speedKmh
        }
    }
}
