package com.navhud.mapslogger

import android.Manifest
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.ComponentName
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
import android.service.notification.NotificationListenerService
import android.util.Log

/**
 * Dịch vụ chạy nền, bật tắt bằng công tắc ở màn hình chính (giống công tắc VPN).
 * Khi bật: giữ kết nối với HUD và đẩy chỉ dẫn của Google Maps sang HUD, kể cả khi đã đóng app.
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
        const val ACTION_START = "start"
        const val ACTION_STOP = "stop"
        // Các lệnh dưới đây chỉ gọi được qua adb ở bản debug (dịch vụ không mở ra ngoài ở bản release)
        const val ACTION_PING = "ping"         // extra "text"
        const val ACTION_TEST = "test"         // extra "mode" 0..5
        const val ACTION_CONTRAST = "contrast" // extra "value" 0..255
        private const val TAG = "HudService"
        private const val PREFS = "hud"
        private const val CHANNEL = "hud_state"
        private const val NOTIF_ID = 3
        private const val RESEND_MS = 5000L
        private const val SPEED_STALE_MS = 5000L

        @Volatile var running = false
        @Volatile var ready = false           // đã nối và bắt tay xong với HUD
        @Volatile var status = ""             // mô tả ngắn tình trạng kết nối
        @Volatile var firmware = ""           // phiên bản firmware HUD báo về, rỗng nếu chưa biết
        @Volatile var startedAt = 0L          // SystemClock.elapsedRealtime() lúc bật
        var onChange: (() -> Unit)? = null

        private val main = Handler(Looper.getMainLooper())

        /** Người dùng đang để công tắc ở vị trí bật (còn nhớ qua các lần mở app). */
        fun isEnabled(ctx: Context): Boolean =
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean("enabled", false)

        fun setEnabled(ctx: Context, on: Boolean) {
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putBoolean("enabled", on).apply()
        }

        /** Bật. Chỉ gọi khi app đang hiện trên màn hình và đã đủ quyền. */
        fun start(ctx: Context) {
            setEnabled(ctx, true)
            ctx.startForegroundService(
                Intent(ctx, HudService::class.java).setAction(ACTION_START).putExtra("transport", "ble"))
        }

        fun stop(ctx: Context) {
            setEnabled(ctx, false)
            if (running) ctx.startService(Intent(ctx, HudService::class.java).setAction(ACTION_STOP))
            else main.post { onChange?.invoke() }
        }

        /** Đã có các quyền mà thiếu thì không thể tìm và kết nối thiết bị. */
        fun canUseBluetooth(ctx: Context): Boolean =
            (if (Build.VERSION.SDK_INT >= 31) listOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
             else listOf(Manifest.permission.ACCESS_FINE_LOCATION))
                .all { ctx.checkSelfPermission(it) == PackageManager.PERMISSION_GRANTED }

        private fun log(s: String) = DevHooks.log(TAG, s)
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
    private var startedWall = 0L
    private var shownText = ""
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
            ACTION_STOP -> { setEnabled(this, false); shutdown() }
            ACTION_PING -> sendPing(intent.getStringExtra("text") ?: "xin chao HUD")
            ACTION_TEST -> sendTest(intent.getIntExtra("mode", 0))
            ACTION_CONTRAST -> sendMsg(HudProto.MSG_SETTINGS, byteArrayOf(intent.getIntExtra("value", 0xCF).toByte()))
            else -> {
                // intent rỗng = hệ thống tự dựng lại dịch vụ sau khi bị dừng: chỉ chạy tiếp nếu công tắc còn bật
                val prefs = getSharedPreferences(PREFS, Context.MODE_PRIVATE)
                if (intent != null || isEnabled(this)) {
                    val kind = intent?.getStringExtra("transport") ?: prefs.getString("transport", "ble") ?: "ble"
                    if (DevHooks.transport(kind, this) == null && !canUseBluetooth(this)) {
                        // Quyền Bluetooth đã bị thu trong lúc chạy nền: tắt hẳn, lần mở app sau sẽ hỏi lại
                        setEnabled(this, false)
                        shutdown()
                    } else {
                        prefs.edit().putString("transport", kind).putBoolean("enabled", true).apply()
                        startLink(kind)
                    }
                }
            }
        }
        if (!running) {
            stopForeground(STOP_FOREGROUND_REMOVE)
            stopSelf()
            main.post { onChange?.invoke() }
            return START_NOT_STICKY
        }
        return START_STICKY
    }

    private fun startLink(kind: String) {
        if (running && kind == transportKind) return
        shutdown()
        val dev = DevHooks.transport(kind, this)
        transportKind = if (dev != null) kind else "ble"
        transport = dev ?: BleTransport(this, this)
        running = true
        firmware = ""
        startedAt = SystemClock.elapsedRealtime()
        startedWall = System.currentTimeMillis()
        status = "đang khởi động"
        log("bắt đầu, kênh: $transportKind")
        // Một số máy ngắt dịch vụ đọc thông báo khi dọn nền: yêu cầu hệ thống nối lại
        if (!NavState.listenerConnected) try {
            NotificationListenerService.requestRebind(ComponentName(this, MapsNotificationListener::class.java))
        } catch (_: Throwable) {}
        transport?.start()
        NavState.addListener(navListener)
        startSpeed()
        main.postDelayed(resend, RESEND_MS)
        changed()
    }

    private var transportKind = ""

    private fun shutdown() {
        if (!running) return
        running = false
        ready = false
        firmware = ""
        main.removeCallbacks(resend)
        NavState.removeListener(navListener)
        try { (getSystemService(LOCATION_SERVICE) as LocationManager).removeUpdates(this) } catch (_: Throwable) {}
        transport?.stop()
        transport = null
        status = ""
        log("đã dừng")
    }

    override fun onDestroy() {
        shutdown()
        main.post { onChange?.invoke() }
        super.onDestroy()
    }

    /* ---------------------------------------------------------------- thông báo trạng thái chạy nền */

    private fun stateText(): String = when {
        !running -> "Đang tắt"
        ready -> "Đã kết nối thiết bị"
        else -> status.replaceFirstChar { it.uppercase() }
    }

    private fun buildNotification(): Notification {
        val nm = getSystemService(NOTIFICATION_SERVICE) as NotificationManager
        nm.createNotificationChannel(
            NotificationChannel(CHANNEL, "Trạng thái NavHUD", NotificationManager.IMPORTANCE_LOW).apply { setShowBadge(false) })
        val open = PendingIntent.getActivity(this, 0,
            Intent(this, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        val off = PendingIntent.getService(this, 1,
            Intent(this, HudService::class.java).setAction(ACTION_STOP),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        shownText = stateText()
        val b = Notification.Builder(this, CHANNEL)
            .setContentTitle("NavHUD đang bật")
            .setContentText(shownText)
            .setSmallIcon(R.drawable.ic_stat_hud)
            .setColor(getColor(R.color.brand))
            .setContentIntent(open)
            .setOngoing(true)
            .setOnlyAlertOnce(true)
            .setCategory(Notification.CATEGORY_SERVICE)
            .setVisibility(Notification.VISIBILITY_PUBLIC)
            .addAction(Notification.Action.Builder(null, "Tắt", off).build())
        if (running) b.setWhen(startedWall).setUsesChronometer(true).setShowWhen(true)
        if (Build.VERSION.SDK_INT >= 31) b.setForegroundServiceBehavior(Notification.FOREGROUND_SERVICE_IMMEDIATE)
        return b.build()
    }

    private fun goForeground() {
        val n = buildNotification()
        try {
            if (Build.VERSION.SDK_INT >= 29) {
                val base = ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
                val withLocation = checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED
                try {
                    startForeground(NOTIF_ID, n, if (withLocation) base or ServiceInfo.FOREGROUND_SERVICE_TYPE_LOCATION else base)
                } catch (e: RuntimeException) {
                    // Hệ thống dựng lại dịch vụ lúc app ở nền thì không cho loại "vị trí": chạy tiếp không có tốc độ
                    if (!withLocation) throw e
                    startForeground(NOTIF_ID, n, base)
                }
            } else startForeground(NOTIF_ID, n)
        } catch (e: RuntimeException) {
            Log.w(TAG, "startForeground bị từ chối", e)
        }
    }

    /** Báo cho màn hình chính và cập nhật dòng trạng thái trên thanh thông báo. */
    private fun changed() {
        if (running && stateText() != shownText) try {
            (getSystemService(NOTIFICATION_SERVICE) as NotificationManager).notify(NOTIF_ID, buildNotification())
        } catch (_: Throwable) {}
        main.post { onChange?.invoke() }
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

    // Máy đời cũ gọi các hàm này trực tiếp, thiếu thì dịch vụ bị lỗi
    @Deprecated("Deprecated in Java")
    override fun onStatusChanged(provider: String?, status: Int, extras: android.os.Bundle?) {}
    override fun onProviderEnabled(provider: String) {}
    override fun onProviderDisabled(provider: String) {}

    /* ---------------------------------------------------------------- kênh truyền gọi lại */

    override fun onStatus(text: String) {
        if (text != status) { status = text; log(text); changed() }
    }

    override fun onReady() {
        pk = HudProto.Packetizer()
        ra = HudProto.Reassembler()
        ready = true
        lastNav = null; lastCleared = false; lastSpeed = -2
        sendMsg(HudProto.MSG_HELLO_REQ)
        pushState(true)
        changed()
    }

    override fun onLost() {
        if (ready) log("mất kết nối với HUD")
        ready = false
        firmware = ""
        changed()
    }

    override fun onPacket(pkt: ByteArray) {
        val m = ra.feed(pkt) ?: return
        val p = m.second
        when (m.first) {
            HudProto.MSG_HELLO -> {
                if (p.size >= 3) firmware = "${p[1].toInt() and 0xFF}.${p[2].toInt() and 0xFF}"
                log("← " + HudProto.describeHello(p))
                changed()
            }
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
