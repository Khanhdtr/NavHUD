package com.navhud.mapslogger

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.Service
import android.content.Context
import android.content.Intent
import android.location.Location
import android.location.LocationManager
import android.location.provider.ProviderProperties
import android.os.Build
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.SystemClock
import android.util.Log
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import kotlin.concurrent.thread

/**
 * Bơm vị trí giả dọc theo tuyến đường lấy từ OSRM, mỗi giây một điểm.
 * Cần: adb shell appops set <pkg> android:mock_location allow
 */
class MockRouteService : Service() {
    companion object {
        const val TAG = "MockRoute"
        const val ACTION_START = "start"
        const val ACTION_STOP = "stop"
        const val EXTRA_START = "start"   // "lat,lng"
        const val EXTRA_DEST = "dest"
        const val EXTRA_SPEED = "speed"   // km/h
        private val PROVIDERS = listOf(LocationManager.GPS_PROVIDER, LocationManager.NETWORK_PROVIDER)

        @Volatile var running = false
        @Volatile var status = "chưa chạy"
        var onStatus: (() -> Unit)? = null
        private fun updateStatus(s: String) { status = s; Handler(Looper.getMainLooper()).post { onStatus?.invoke() } }
    }

    private lateinit var lm: LocationManager
    private val handler = Handler(Looper.getMainLooper())
    private var route: List<DoubleArray> = emptyList()  // [lat, lng]
    private var cum: DoubleArray = DoubleArray(0)         // khoảng cách tích lũy (m)
    private var speedMps = 8.0
    private var travelled = 0.0
    private var ticker: Runnable? = null

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        lm = getSystemService(Context.LOCATION_SERVICE) as LocationManager
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        when (intent?.action) {
            ACTION_START -> {
                startForeground(2, buildNotif("Đang giả lập di chuyển"))
                val startStr = intent.getStringExtra(EXTRA_START) ?: ""
                val destStr = intent.getStringExtra(EXTRA_DEST) ?: ""
                speedMps = (intent.getIntExtra(EXTRA_SPEED, 30)) / 3.6
                begin(startStr, destStr)
            }
            ACTION_STOP -> {
                // Lệnh dừng cũng có thể tới khi dịch vụ chưa chạy: vẫn phải vào chế độ nền trước rồi mới thoát
                startForeground(2, buildNotif("Đang dừng giả lập"))
                stopAll()
            }
        }
        return START_NOT_STICKY
    }

    private fun begin(startStr: String, destStr: String) {
        stopTicker()
        running = true
        updateStatus("đang lấy tuyến đường...")
        thread {
            try {
                val start = if (startStr.isBlank()) currentLocation() else parse(startStr)
                val dest = parse(destStr)
                route = fetchRoute(start, dest)
                cum = DoubleArray(route.size)
                for (i in 1 until route.size) cum[i] = cum[i - 1] + dist(route[i - 1], route[i])
                travelled = 0.0
                setupProviders()
                handler.post { startTicker() }
                updateStatus("tuyến ${"%.1f".format(cum.last() / 1000)} km, ${route.size} điểm. Bắt đầu.")
            } catch (e: Throwable) {
                Log.e(TAG, "begin failed", e)
                updateStatus("LỖI: $e")
                running = false
                stopSelf()
            }
        }
    }

    private fun parse(s: String): DoubleArray {
        val p = s.split(",").map { it.trim().toDouble() }
        return doubleArrayOf(p[0], p[1])
    }

    @Suppress("MissingPermission")
    private fun currentLocation(): DoubleArray {
        for (p in listOf(LocationManager.GPS_PROVIDER, LocationManager.NETWORK_PROVIDER, LocationManager.PASSIVE_PROVIDER)) {
            val l = try { lm.getLastKnownLocation(p) } catch (_: Throwable) { null }
            if (l != null) return doubleArrayOf(l.latitude, l.longitude)
        }
        throw IllegalStateException("Không có vị trí hiện tại, hãy nhập điểm đi")
    }

    private fun fetchRoute(a: DoubleArray, b: DoubleArray): List<DoubleArray> {
        val url = "https://router.project-osrm.org/route/v1/driving/${a[1]},${a[0]};${b[1]},${b[0]}?overview=full&geometries=geojson"
        val c = URL(url).openConnection() as HttpURLConnection
        c.connectTimeout = 15000; c.readTimeout = 15000
        c.setRequestProperty("User-Agent", "MapsLogger-dev")
        val body = c.inputStream.bufferedReader().readText()
        val j = JSONObject(body)
        if (j.getString("code") != "Ok") throw IllegalStateException("OSRM: ${j.optString("message")}")
        val coords = j.getJSONArray("routes").getJSONObject(0).getJSONObject("geometry").getJSONArray("coordinates")
        val out = ArrayList<DoubleArray>(coords.length())
        for (i in 0 until coords.length()) {
            val c2 = coords.getJSONArray(i)
            out.add(doubleArrayOf(c2.getDouble(1), c2.getDouble(0)))
        }
        if (out.size < 2) throw IllegalStateException("Tuyến quá ngắn")
        return out
    }

    private fun setupProviders() {
        for (p in PROVIDERS) {
            try { lm.removeTestProvider(p) } catch (_: Throwable) {}
            if (Build.VERSION.SDK_INT >= 31) {
                lm.addTestProvider(p, false, false, false, false, true, true, true,
                    ProviderProperties.POWER_USAGE_LOW, ProviderProperties.ACCURACY_FINE)
            } else {
                @Suppress("DEPRECATION")
                lm.addTestProvider(p, false, false, false, false, true, true, true, 1, 1)
            }
            lm.setTestProviderEnabled(p, true)
        }
    }

    private fun startTicker() {
        ticker = object : Runnable {
            override fun run() {
                if (!running) return
                val total = cum.last()
                if (travelled >= total) {
                    push(route.last(), bearing(route[route.size - 2], route.last()), 0f)
                    updateStatus("ĐÃ ĐẾN ĐÍCH (${"%.1f".format(total / 1000)} km)")
                    running = false
                    stopSelf()
                    return
                }
                val (pos, brg) = at(travelled)
                push(pos, brg, speedMps.toFloat())
                updateStatus("đi ${"%.2f".format(travelled / 1000)} / ${"%.2f".format(total / 1000)} km  " +
                    "${"%.0f".format(speedMps * 3.6)} km/h  ${"%.5f".format(pos[0])},${"%.5f".format(pos[1])}")
                travelled += speedMps
                handler.postDelayed(this, 1000)
            }
        }
        handler.post(ticker!!)
    }

    private fun at(d: Double): Pair<DoubleArray, Float> {
        var i = 1
        while (i < cum.size - 1 && cum[i] < d) i++
        val a = route[i - 1]; val b = route[i]
        val seg = cum[i] - cum[i - 1]
        val t = if (seg <= 0) 0.0 else ((d - cum[i - 1]) / seg).coerceIn(0.0, 1.0)
        val pos = doubleArrayOf(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t)
        return pos to bearing(a, b)
    }

    private fun push(pos: DoubleArray, brg: Float, spd: Float) {
        for (p in PROVIDERS) {
            val loc = Location(p).apply {
                latitude = pos[0]; longitude = pos[1]
                altitude = 10.0; accuracy = 5f; bearing = brg; speed = spd
                time = System.currentTimeMillis()
                elapsedRealtimeNanos = SystemClock.elapsedRealtimeNanos()
                if (Build.VERSION.SDK_INT >= 26) { bearingAccuracyDegrees = 5f; speedAccuracyMetersPerSecond = 1f; verticalAccuracyMeters = 5f }
            }
            try { lm.setTestProviderLocation(p, loc) } catch (e: Throwable) { Log.w(TAG, "set $p failed: $e") }
        }
    }

    private fun stopTicker() { ticker?.let { handler.removeCallbacks(it) }; ticker = null }

    private fun stopAll() {
        running = false
        stopTicker()
        for (p in PROVIDERS) try { lm.removeTestProvider(p) } catch (_: Throwable) {}
        updateStatus("đã dừng")
        stopForeground(STOP_FOREGROUND_REMOVE)
        stopSelf()
    }

    override fun onDestroy() {
        running = false
        stopTicker()
        for (p in PROVIDERS) try { lm.removeTestProvider(p) } catch (_: Throwable) {}
        super.onDestroy()
    }

    private fun dist(a: DoubleArray, b: DoubleArray): Double {
        val r = FloatArray(1); Location.distanceBetween(a[0], a[1], b[0], b[1], r); return r[0].toDouble()
    }

    private fun bearing(a: DoubleArray, b: DoubleArray): Float {
        val la = Location("").apply { latitude = a[0]; longitude = a[1] }
        val lb = Location("").apply { latitude = b[0]; longitude = b[1] }
        return (la.bearingTo(lb) + 360f) % 360f
    }

    private fun buildNotif(text: String): Notification {
        val nm = getSystemService(NotificationManager::class.java)
        if (Build.VERSION.SDK_INT >= 26)
            nm.createNotificationChannel(NotificationChannel("mock", "Mock GPS", NotificationManager.IMPORTANCE_LOW))
        val b = if (Build.VERSION.SDK_INT >= 26) Notification.Builder(this, "mock") else @Suppress("DEPRECATION") Notification.Builder(this)
        return b.setContentTitle("Maps Logger").setContentText(text)
            .setSmallIcon(android.R.drawable.ic_menu_mylocation).setOngoing(true).build()
    }
}
