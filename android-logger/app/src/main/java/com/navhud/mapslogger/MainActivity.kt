package com.navhud.mapslogger

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.provider.Settings
import android.widget.Button
import android.widget.ImageView
import android.widget.TextView
import android.widget.EditText
import android.net.Uri
import android.Manifest
import android.content.pm.PackageManager
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager

class MainActivity : Activity(), LocationListener {
    private lateinit var status: TextView
    private lateinit var parsed: TextView
    private lateinit var raw: TextView
    private lateinit var files: TextView
    private lateinit var icon: ImageView
    private lateinit var log: LogWriter
    private lateinit var simStatus: TextView
    private lateinit var btnSim: Button

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)
        status = findViewById(R.id.status)
        parsed = findViewById(R.id.parsed)
        raw = findViewById(R.id.raw)
        files = findViewById(R.id.files)
        icon = findViewById(R.id.icon)
        log = LogWriter(this)
        findViewById<Button>(R.id.btnPerm).setOnClickListener {
            startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS))
        }
        simStatus = findViewById(R.id.simStatus)
        btnSim = findViewById(R.id.btnSim)
        btnSim.setOnClickListener {
            val i = Intent(this, MockRouteService::class.java)
            if (MockRouteService.running) {
                i.action = MockRouteService.ACTION_STOP
            } else {
                i.action = MockRouteService.ACTION_START
                i.putExtra(MockRouteService.EXTRA_START, findViewById<EditText>(R.id.edStart).text.toString())
                i.putExtra(MockRouteService.EXTRA_DEST, findViewById<EditText>(R.id.edDest).text.toString())
                i.putExtra(MockRouteService.EXTRA_SPEED, findViewById<EditText>(R.id.edSpeed).text.toString().toIntOrNull() ?: 30)
            }
            startForegroundService(i)
        }
        findViewById<Button>(R.id.btnHud).setOnClickListener { toggleHud("ble") }
        findViewById<Button>(R.id.btnHudSim).setOnClickListener { toggleHud("tcp") }
        findViewById<Button>(R.id.btnPing).setOnClickListener {
            hudAction(HudService.ACTION_PING) { putExtra("text", "Xin chào HUD ${++pingNo}") }
        }
        val tests = intArrayOf(R.id.btnT0, R.id.btnT1, R.id.btnT2, R.id.btnT3, R.id.btnT4, R.id.btnT5)
        for ((mode, id) in tests.withIndex())
            findViewById<Button>(id).setOnClickListener { hudAction(HudService.ACTION_TEST) { putExtra("mode", mode) } }
        findViewById<Button>(R.id.btnMaps).setOnClickListener {
            val d = findViewById<EditText>(R.id.edDest).text.toString().replace(" ", "")
            val i = Intent(Intent.ACTION_VIEW, Uri.parse("google.navigation:q=$d&mode=l"))
            i.setPackage("com.google.android.apps.maps")
            startActivity(i)
        }
    }

    private var pingNo = 0

    private fun hudAction(action: String, fill: Intent.() -> Unit = {}) {
        if (!HudService.running) return
        startForegroundService(Intent(this, HudService::class.java).setAction(action).apply(fill))
    }

    private fun toggleHud(kind: String) {
        if (HudService.running && HudService.transportName == kind) {
            startService(Intent(this, HudService::class.java).setAction(HudService.ACTION_STOP))
            return
        }
        if (kind == "ble" && android.os.Build.VERSION.SDK_INT >= 31) {
            val need = arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
            if (need.any { checkSelfPermission(it) != PackageManager.PERMISSION_GRANTED }) {
                requestPermissions(need, 2)
                return
            }
        }
        startForegroundService(Intent(this, HudService::class.java).setAction(HudService.ACTION_START).putExtra("transport", kind))
    }

    private fun renderHud() {
        val run = HudService.running
        findViewById<TextView>(R.id.hudStatus).text =
            if (!run) "Chưa chạy" else "${if (HudService.ready) "ĐÃ NỐI" else "chưa nối"} · ${HudService.status}"
        findViewById<Button>(R.id.btnHud).text = if (run && HudService.transportName == "ble") "Ngắt HUD" else "Kết nối HUD"
        findViewById<Button>(R.id.btnHudSim).text = if (run && HudService.transportName == "tcp") "Ngắt giả lập" else "Nối giả lập"
        findViewById<TextView>(R.id.hudLog).text = HudService.logText()
    }

    override fun onLocationChanged(loc: Location) {
        val kmh = if (loc.hasSpeed()) Math.round(loc.speed * 3.6f) else -1
        findViewById<TextView>(R.id.bSpeed).text = if (kmh >= 0) "$kmh km/h" else "-- km/h"
    }

    @Suppress("MissingPermission")
    private fun startSpeed() {
        if (checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(arrayOf(Manifest.permission.ACCESS_FINE_LOCATION), 1)
            return
        }
        val lm = getSystemService(LOCATION_SERVICE) as LocationManager
        try { lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1000, 0f, this) } catch (_: Throwable) {}
        try { lm.requestLocationUpdates(LocationManager.NETWORK_PROVIDER, 1000, 0f, this) } catch (_: Throwable) {}
    }

    override fun onRequestPermissionsResult(code: Int, perms: Array<out String>, res: IntArray) {
        if (code == 1 && res.isNotEmpty() && res[0] == PackageManager.PERMISSION_GRANTED) startSpeed()
        if (code == 2 && res.isNotEmpty() && res.all { it == PackageManager.PERMISSION_GRANTED }) toggleHud("ble")
    }

    override fun onResume() {
        super.onResume()
        startSpeed()
        NavState.observe { render() }
        MockRouteService.onStatus = { renderSim() }
        HudService.onChange = { renderHud() }
        render()
    }

    override fun onPause() {
        NavState.observe(null)
        MockRouteService.onStatus = null
        HudService.onChange = null
        (getSystemService(LOCATION_SERVICE) as LocationManager).removeUpdates(this)
        super.onPause()
    }

    private fun permissionGranted(): Boolean {
        val s = Settings.Secure.getString(contentResolver, "enabled_notification_listeners") ?: return false
        return s.contains(packageName)
    }

    private fun renderSim() {
        simStatus.text = "Giả lập: ${MockRouteService.status}"
        btnSim.text = if (MockRouteService.running) "Dừng giả lập" else "Chạy giả lập"
    }

    private fun renderBanner() {
        val bDist = findViewById<TextView>(R.id.bDist)
        val bRoad = findViewById<TextView>(R.id.bRoad)
        val bDesc = findViewById<TextView>(R.id.bRoadDesc)
        val bEta = findViewById<TextView>(R.id.bEta)
        val bIcon = findViewById<ImageView>(R.id.bIcon)
        if (NavState.active) {
            bDist.text = NavState.dist
            bRoad.text = NavState.road
            bDesc.text = NavState.roadDesc
            bEta.text = listOf(NavState.ete, NavState.totalDist, NavState.eta).filter { it.isNotBlank() }.joinToString("  ·  ")
            bIcon.setImageBitmap(NavState.icon)
        } else {
            bDist.text = ""
            bRoad.text = "Google Maps chưa chỉ đường"
            bDesc.text = ""
            bEta.text = ""
            bIcon.setImageBitmap(null)
        }
    }

    private fun render() {
        renderBanner()
        renderSim()
        renderHud()
        val perm = permissionGranted()
        status.text = "Quyền truy cập thông báo: ${if (perm) "ĐÃ CẤP" else "CHƯA CẤP"}\n" +
            "Listener: ${if (NavState.listenerConnected) "đang nối" else "chưa nối"}   " +
            "Sự kiện nhận: ${NavState.eventCount}\n" +
            "Mở Google Maps, bấm Bắt đầu chỉ đường, quay lại đây xem."
        parsed.text = NavState.parsedText
        raw.text = NavState.rawText
        icon.setImageBitmap(NavState.icon)
        files.text = log.describe()
    }
}
