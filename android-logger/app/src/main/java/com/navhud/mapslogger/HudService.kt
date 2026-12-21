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
        const val ACTION_RETARGET = "retarget" // người dùng đổi thiết bị nhận trong lúc đang chạy
        const val ACTION_FIT3_DUMP = "fit3dump" // debug: ghi ra logcat các khung sẽ gửi đồng hồ (chỉ đường thật nếu có, không thì mẫu)
        private const val TAG = "HudService"
        private const val PREFS = "hud"
        private const val CHANNEL = "hud_state"
        private const val NOTIF_ID = 3
        private const val RESEND_MS = 5000L
        private const val SPEED_STALE_MS = 5000L
        private const val FIT3_ICON_RESEND_MS = 10000L   // đồng hồ không hỏi lại ảnh được: gửi lại đều đặn
        const val TARGET_HUD = "target_hud"               // mạch HUD (ESP32/nRF) qua Nordic UART
        const val TARGET_FIT3 = "target_fit3"             // đồng hồ Galaxy Fit3

        @Volatile var running = false
        @Volatile var ready = false           // đã nối và bắt tay xong với HUD
        @Volatile var status = ""             // mô tả ngắn tình trạng kết nối
        @Volatile var firmware = ""           // phiên bản firmware HUD báo về, rỗng nếu chưa biết
        @Volatile var fitReady = false        // đã nối đồng hồ Fit3
        @Volatile var fitStatus = ""
        @Volatile var startedAt = 0L          // SystemClock.elapsedRealtime() lúc bật
        var onChange: (() -> Unit)? = null

        private val main = Handler(Looper.getMainLooper())

        /** Người dùng đang để công tắc ở vị trí bật (còn nhớ qua các lần mở app). */
        fun isEnabled(ctx: Context): Boolean =
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean("enabled", false)

        fun setEnabled(ctx: Context, on: Boolean) {
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putBoolean("enabled", on).apply()
        }

        /** Thiết bị nhận chỉ đường: mặc định chỉ mạch HUD, giữ nguyên cách dùng cũ. */
        fun target(ctx: Context, key: String): Boolean =
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getBoolean(key, key == TARGET_HUD)

        /** Đổi thiết bị nhận; đang chạy thì dịch vụ nối lại theo lựa chọn mới. */
        fun setTarget(ctx: Context, key: String, on: Boolean) {
            ctx.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putBoolean(key, on).apply()
            if (running) ctx.startService(Intent(ctx, HudService::class.java).setAction(ACTION_RETARGET))
        }

        /** Có ít nhất một thiết bị đã nối. */
        fun anyReady() = ready || fitReady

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
    private var fit3: Fit3Link? = null
    private var fLastNav: ByteArray? = null      // trạng thái đã gửi sang đồng hồ, tách riêng với mạch HUD
    private var fLastCleared = false
    private var fLastSpeed = -2
    private var fIconHash: Long? = null
    private var fIconAt = 0L
    private var fSeq = 0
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
            ACTION_RETARGET -> if (running) { val k = transportKind; shutdown(); startLink(k) }
            ACTION_FIT3_DUMP -> if (DevHooks.DEBUG) fit3Dump()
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
        val wantHud = dev != null || target(this, TARGET_HUD)
        val wantFit = target(this, TARGET_FIT3)
        transport = if (wantHud) dev ?: BleTransport(this, this) else null
        fit3 = if (wantFit) Fit3Link(this, fitCb) else null
        running = true
        firmware = ""
        startedAt = SystemClock.elapsedRealtime()
        startedWall = System.currentTimeMillis()
        status = if (wantHud) "đang khởi động" else ""
        fitStatus = if (wantFit) "đang khởi động" else ""
        fSeq = (getSharedPreferences(PREFS, Context.MODE_PRIVATE).getInt("fit3_seq", 0) + 64) and 0xFFFF
        log("bắt đầu, kênh: $transportKind, mạch HUD: $wantHud, Fit3: $wantFit")
        // Một số máy ngắt dịch vụ đọc thông báo khi dọn nền: yêu cầu hệ thống nối lại
        if (!NavState.listenerConnected) try {
            NotificationListenerService.requestRebind(ComponentName(this, MapsNotificationListener::class.java))
        } catch (_: Throwable) {}
        transport?.start()
        fit3?.start()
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
        fit3?.stop()
        fit3 = null
        fitReady = false
        status = ""
        fitStatus = ""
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
        transport == null && fit3 == null -> "Chưa chọn thiết bị nhận"
        ready && fitReady -> "Đã kết nối mạch HUD và đồng hồ"
        ready && fit3 == null -> "Đã kết nối thiết bị"
        fitReady && transport == null -> "Đã kết nối đồng hồ"
        ready -> "Đã nối mạch HUD, đồng hồ: $fitStatus"
        fitReady -> "Đã nối đồng hồ, mạch HUD: $status"
        else -> (if (status.isNotEmpty()) status else fitStatus).replaceFirstChar { it.uppercase() }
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

    /** Gọi lại từ đường nối đồng hồ Fit3. */
    private val fitCb = object : HudTransport.Callbacks {
        override fun onStatus(text: String) { if (text != fitStatus) { fitStatus = text; log("Fit3: $text"); changed() } }
        override fun onReady() {
            fitReady = true
            fLastNav = null; fLastCleared = false; fLastSpeed = -2; fIconHash = null; fIconAt = 0
            pushState(true)
            changed()
        }
        override fun onLost() { if (fitReady) log("mất kết nối với đồng hồ"); fitReady = false; changed() }
        override fun onPacket(pkt: ByteArray) {}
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

    /** Gửi trạng thái chỉ đường hiện tại tới mọi thiết bị đã nối. force = gửi cả khi không đổi. */
    private fun pushState(force: Boolean) {
        if (!ready && !fitReady) return
        var nav: ByteArray? = null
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
            nav = HudProto.navPayload(NavState.dist, NavState.road, NavState.roadDesc,
                NavState.ete, NavState.totalDist, NavState.eta, iconHash)
            if (!nav.contentEquals(lastNav) && !nav.contentEquals(fLastNav))
                log("→ chỉ đường: ${NavState.dist} | ${NavState.roadDesc} | ${NavState.road} | ${NavState.ete} · ${NavState.totalDist} · ${NavState.eta}")
        } else if (!lastCleared && !fLastCleared) log("→ hết chỉ đường")
        val speed = (if (speedKmh < 0) 0xFF else speedKmh).toByte()

        if (ready) {
            if (nav != null) {
                if (force || !nav.contentEquals(lastNav)) { sendMsg(HudProto.MSG_NAV, nav); lastNav = nav }
                lastCleared = false
            } else if (force || !lastCleared) { sendMsg(HudProto.MSG_NAV_CLEAR); lastCleared = true; lastNav = null }
            if (force || speedKmh != lastSpeed) { sendMsg(HudProto.MSG_SPEED, byteArrayOf(speed)); lastSpeed = speedKmh }
        }

        if (fitReady) {
            val now = SystemClock.elapsedRealtime()
            if (nav != null) {
                // ảnh đi trước bản tin NAV để đồng hồ có mũi tên ngay khi vẽ; gửi lại đều vì đồng hồ không hỏi lại được
                val h = iconHash
                if (h != null && (h != fIconHash || now - fIconAt >= FIT3_ICON_RESEND_MS)) {
                    icons[h]?.let { bits -> for (p in Fit3Proto.iconParts(bits)) fitSend(Fit3Proto.MSG_ICON_PART, p) }
                    fIconHash = h; fIconAt = now
                }
                if (force || !nav.contentEquals(fLastNav)) { fitSend(HudProto.MSG_NAV, nav); fLastNav = nav }
                fLastCleared = false
            } else if (force || !fLastCleared) { fitSend(HudProto.MSG_NAV_CLEAR, ByteArray(0)); fLastCleared = true; fLastNav = null; fIconHash = null }
            if (force || speedKmh != fLastSpeed) { fitSend(HudProto.MSG_SPEED, byteArrayOf(speed)); fLastSpeed = speedKmh }
        }
    }

    /** Một bản tin NavHUD trong một khung Samsung sang đồng hồ. Số thứ tự tăng dần và được nhớ qua các lần mở app. */
    private fun fitSend(type: Int, payload: ByteArray) {
        val sink = fitSink ?: fit3?.let { it::send } ?: return
        val f = Fit3Proto.frame(Fit3Proto.ACC_SERVICE, Fit3Proto.message(fSeq, type, payload))
        if (f == null) { log("bản tin 0x${"%02x".format(type)} dài ${payload.size} byte, không vừa một khung") ; return }
        fSeq = (fSeq + 1) and 0xFFFF
        if (fSeq and 15 == 0) getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putInt("fit3_seq", fSeq).apply()
        sink(f)
    }

    private var fitSink: ((ByteArray) -> Unit)? = null

    /**
     * Debug: tạo đúng các khung sẽ ghi sang đồng hồ và in hex ra logcat (mỗi dòng "fit3 frame <hex>"), không cần đồng hồ.
     * Dùng chỉ đường thật nếu Google Maps đang chỉ đường, không thì một bộ mẫu có ảnh mũi tên vẽ tay.
     * Trên máy tính: fit3/emu/shots.py --replay bơm các khung này vào bộ mô phỏng chạy mã app của đồng hồ.
     */
    private fun fit3Dump() {
        val real = NavState.active
        if (!real) {
            val bmp = android.graphics.Bitmap.createBitmap(48, 48, android.graphics.Bitmap.Config.ARGB_8888)
            val c = android.graphics.Canvas(bmp)
            val p = android.graphics.Paint().apply { color = 0xFFFFFFFF.toInt(); strokeWidth = 7f; style = android.graphics.Paint.Style.STROKE; isAntiAlias = false }
            c.drawLine(14f, 44f, 14f, 16f, p); c.drawLine(14f, 16f, 34f, 16f, p)
            p.style = android.graphics.Paint.Style.FILL
            c.drawPath(android.graphics.Path().apply { moveTo(32f, 4f); lineTo(46f, 16f); lineTo(32f, 28f); close() }, p)
            NavState.publish(bmp, true, "450 m", "Đ. Lê Văn Duyệt", "về hướng Bến Thành", "14 phút", "4,3 km", "11:46")
        }
        val keepReady = fitReady; val keepSeq = fSeq
        val saved = arrayOf(fLastNav, fLastCleared, fLastSpeed, fIconHash, fIconAt)
        fLastNav = null; fLastCleared = false; fLastSpeed = -2; fIconHash = null; fIconAt = 0
        if (speedKmh < 0) { speedKmh = 42 }
        var n = 0
        fitSink = { f -> n++; log("fit3 frame " + f.joinToString("") { "%02x".format(it) }) }
        fitReady = true
        try { pushState(true) } finally {
            fitSink = null; fitReady = keepReady; fSeq = keepSeq
            @Suppress("UNCHECKED_CAST")
            run { fLastNav = saved[0] as ByteArray?; fLastCleared = saved[1] as Boolean; fLastSpeed = saved[2] as Int; fIconHash = saved[3] as Long?; fIconAt = saved[4] as Long }
        }
        log("fit3 dump: $n khung, nguồn: ${if (real) "Google Maps" else "mẫu"}")
        if (!real) NavState.publish(null, false, "", "", "", "", "", "")
    }
}
