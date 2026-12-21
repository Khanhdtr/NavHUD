package com.navhud.mapslogger

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.app.NotificationManager
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothManager
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.PowerManager
import android.os.SystemClock
import android.provider.Settings
import android.view.View
import android.widget.Switch
import android.widget.TextView

/**
 * Màn hình chính: một công tắc bật tắt, tình trạng kết nối thiết bị và phiên bản.
 * Lần mở đầu tiên (và mỗi lần gạt bật mà còn thiếu quyền) app lần lượt xin các quyền cần thiết.
 */
class MainActivity : Activity() {
    private lateinit var sw: Switch
    private lateinit var swSub: TextView
    private lateinit var vDevice: TextView
    private lateinit var vFit: TextView
    private lateinit var swHud: Switch
    private lateinit var swFit: Switch
    private lateinit var vRun: TextView
    private lateinit var vFw: TextView
    private val ui = Handler(Looper.getMainLooper())
    private val prefs by lazy { getSharedPreferences("hud", Context.MODE_PRIVATE) }

    private var rendering = false        // đang tự đặt lại công tắc, không phải người dùng gạt
    private var setupActive = false      // đang đi qua chuỗi xin quyền
    private var wantEnable = false       // người dùng vừa gạt bật, chờ xin quyền xong sẽ bật
    private var askedRuntime = false
    private var askedListener = false
    private var awayForSetup = false     // vừa mở một màn hình cài đặt, quay lại thì đi tiếp
    private var dialog: AlertDialog? = null

    private val tick = object : Runnable {
        override fun run() { renderRun(); ui.postDelayed(this, 1000) }
    }

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContentView(R.layout.activity_main)
        sw = findViewById(R.id.sw)
        swSub = findViewById(R.id.swSub)
        vDevice = findViewById(R.id.vDevice)
        vFit = findViewById(R.id.vFit)
        swHud = findViewById(R.id.swHud)
        swFit = findViewById(R.id.swFit)
        vRun = findViewById(R.id.vRun)
        vFw = findViewById(R.id.vFw)
        findViewById<TextView>(R.id.vApp).text = appVersion()
        findViewById<View>(R.id.rowSwitch).setOnClickListener { sw.toggle() }
        findViewById<View>(R.id.rowHud).setOnClickListener { swHud.toggle() }
        findViewById<View>(R.id.rowFit).setOnClickListener { swFit.toggle() }
        sw.setOnCheckedChangeListener { _, on -> if (!rendering) onUserToggle(on) }
        swHud.setOnCheckedChangeListener { _, on -> if (!rendering) { HudService.setTarget(this, HudService.TARGET_HUD, on); render() } }
        swFit.setOnCheckedChangeListener { _, on -> if (!rendering) { HudService.setTarget(this, HudService.TARGET_FIT3, on); render() } }

        if (!prefs.getBoolean("onboarded", false)) startSetup(enableAfter = false)
    }

    override fun onResume() {
        super.onResume()
        HudService.onChange = { render() }
        if (HudService.isEnabled(this) && !setupActive) {
            if (missingRequired().isNotEmpty() || !listenerGranted()) HudService.stop(this)   // quyền đã bị thu: gạt về tắt
            else if (!HudService.running) HudService.start(this)       // dịch vụ đã bị hệ thống dừng: chạy lại
        }
        if (awayForSetup) { awayForSetup = false; continueSetup() }
        render()
        ui.post(tick)
    }

    override fun onPause() {
        HudService.onChange = null
        ui.removeCallbacks(tick)
        super.onPause()
    }

    override fun onDestroy() {
        dialog?.dismiss()
        super.onDestroy()
    }

    /* ---------------------------------------------------------------- hiển thị */

    private fun appVersion(): String = try {
        packageManager.getPackageInfo(packageName, 0).versionName ?: "?"
    } catch (_: Throwable) { "?" } + if (DevHooks.DEBUG) " (debug)" else ""

    private fun render() {
        val on = HudService.isEnabled(this) || wantEnable
        val tHud = HudService.target(this, HudService.TARGET_HUD)
        val tFit = HudService.target(this, HudService.TARGET_FIT3)
        rendering = true
        if (sw.isChecked != on) sw.isChecked = on
        if (swHud.isChecked != tHud) swHud.isChecked = tHud
        if (swFit.isChecked != tFit) swFit.isChecked = tFit
        rendering = false
        val run = HudService.running
        swSub.text = when {
            !run -> "Đang tắt"
            !tHud && !tFit -> "Chưa chọn thiết bị nhận"
            HudService.anyReady() -> "Đã kết nối thiết bị"
            else -> "Đang chờ thiết bị"
        }
        vDevice.text = when {
            !tHud -> "Không dùng"
            !run -> "Chưa kết nối"
            HudService.status.isBlank() -> "Đang khởi động"
            else -> HudService.status.replaceFirstChar { it.uppercase() }
        }
        vFit.text = when {
            !tFit -> "Không dùng"
            !run -> "Chưa kết nối"
            HudService.fitStatus.isBlank() -> "Đang khởi động"
            else -> HudService.fitStatus.replaceFirstChar { it.uppercase() }
        }
        vFw.text = if (run && HudService.ready && HudService.firmware.isNotEmpty()) HudService.firmware else "Chưa rõ"
        renderRun()
    }

    private fun renderRun() {
        vRun.text = if (HudService.running) {
            val s = (SystemClock.elapsedRealtime() - HudService.startedAt) / 1000
            "Đang chạy · %02d:%02d:%02d".format(s / 3600, s / 60 % 60, s % 60)
        } else "Đang tắt"
    }

    /* ---------------------------------------------------------------- bật tắt */

    private fun onUserToggle(on: Boolean) {
        if (on) startSetup(enableAfter = true)
        else {
            wantEnable = false
            setupActive = false
            HudService.stop(this)
            render()
        }
    }

    /** Bật dịch vụ nếu đã đủ các quyền bắt buộc, không thì nói rõ còn thiếu gì. */
    private fun enable() {
        val miss = missingRequired()
        if (miss.isNotEmpty()) {
            ask("Thiếu quyền Bluetooth",
                "NavHUD cần quyền Thiết bị ở gần để tìm và kết nối với thiết bị. Hãy cấp quyền trong phần cài đặt của app.",
                "Mở cài đặt") { openAppSettings() }
            render(); return
        }
        if (!listenerGranted()) {
            ask("Thiếu quyền đọc thông báo",
                "NavHUD lấy chỉ dẫn đường đi từ thông báo của Google Maps. Hãy bật NavHUD trong danh sách quyền truy cập thông báo.",
                "Mở cài đặt") { openListenerSettings() }
            render(); return
        }
        requestBluetoothOn()
        HudService.start(this)
        render()
    }

    @Suppress("MissingPermission")
    private fun requestBluetoothOn() {
        try {
            val a = (getSystemService(BLUETOOTH_SERVICE) as BluetoothManager).adapter ?: return
            if (!a.isEnabled) startActivity(Intent(BluetoothAdapter.ACTION_REQUEST_ENABLE))
        } catch (_: Throwable) {}     // không bật hộ được thì dịch vụ vẫn chờ tới khi Bluetooth được bật
    }

    /* ---------------------------------------------------------------- xin quyền */

    private fun granted(p: String) = checkSelfPermission(p) == PackageManager.PERMISSION_GRANTED

    /** Mọi quyền hệ thống hỏi bằng hộp thoại. */
    private fun runtimeWanted(): List<String> = buildList {
        if (Build.VERSION.SDK_INT >= 31) { add(Manifest.permission.BLUETOOTH_SCAN); add(Manifest.permission.BLUETOOTH_CONNECT) }
        add(Manifest.permission.ACCESS_FINE_LOCATION)        // tốc độ GPS; máy trước Android 12 còn cần để quét Bluetooth
        add(Manifest.permission.ACCESS_COARSE_LOCATION)
        if (Build.VERSION.SDK_INT >= 33) add(Manifest.permission.POST_NOTIFICATIONS)   // hiện trạng thái chạy nền
    }

    /** Quyền thiếu thì không thể kết nối. */
    private fun missingRequired(): List<String> =
        (if (Build.VERSION.SDK_INT >= 31) listOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
         else listOf(Manifest.permission.ACCESS_FINE_LOCATION)).filterNot { granted(it) }

    private fun listenerGranted(): Boolean {
        val cn = ComponentName(this, MapsNotificationListener::class.java)
        if (Build.VERSION.SDK_INT >= 27)
            return (getSystemService(NOTIFICATION_SERVICE) as NotificationManager).isNotificationListenerAccessGranted(cn)
        val s = Settings.Secure.getString(contentResolver, "enabled_notification_listeners") ?: return false
        return s.split(":").any { it == cn.flattenToString() }
    }

    private fun batteryExempt(): Boolean =
        (getSystemService(POWER_SERVICE) as PowerManager).isIgnoringBatteryOptimizations(packageName)

    private fun startSetup(enableAfter: Boolean) {
        wantEnable = enableAfter
        setupActive = true
        askedRuntime = false
        askedListener = false
        continueSetup()
    }

    /** Đi bước xin quyền kế tiếp. Mỗi bước chỉ hỏi một lần trong một lượt. */
    private fun continueSetup() {
        if (!setupActive) return
        val miss = runtimeWanted().filterNot { granted(it) }
        if (miss.isNotEmpty() && !askedRuntime) {
            askedRuntime = true
            requestPermissions(miss.toTypedArray(), 1)
            return
        }
        if (!listenerGranted() && !askedListener) {
            askedListener = true
            ask("Quyền đọc thông báo",
                "NavHUD lấy chỉ dẫn đường đi từ thông báo của Google Maps. Ở màn hình tiếp theo, hãy bật NavHUD trong danh sách.",
                "Mở cài đặt", onSkip = { continueSetup() }) { awayForSetup = true; openListenerSettings() }
            return
        }
        if (!batteryExempt() && !prefs.getBoolean("battery_asked", false)) {
            prefs.edit().putBoolean("battery_asked", true).apply()
            ask("Chạy nền không bị ngắt",
                "Để kết nối không bị hệ thống ngắt khi tắt màn hình, hãy cho phép NavHUD chạy nền không giới hạn pin.",
                "Cho phép", onSkip = { continueSetup() }) { awayForSetup = true; openBatteryDialog() }
            return
        }
        setupActive = false
        prefs.edit().putBoolean("onboarded", true).apply()
        if (wantEnable) { wantEnable = false; enable() } else render()
    }

    override fun onRequestPermissionsResult(code: Int, perms: Array<out String>, res: IntArray) {
        if (code == 1) continueSetup()
    }

    private fun ask(title: String, msg: String, ok: String, onSkip: (() -> Unit)? = null, onOk: () -> Unit) {
        dialog?.dismiss()
        var acted = false
        dialog = AlertDialog.Builder(this)
            .setTitle(title).setMessage(msg)
            .setPositiveButton(ok) { _, _ -> acted = true; onOk() }
            .setNegativeButton("Để sau") { _, _ -> acted = true; cancelPending(onSkip) }
            .setOnDismissListener { if (!acted) cancelPending(onSkip) }
            .show()
    }

    /** Người dùng bỏ qua một bước: đi tiếp nếu đang trong chuỗi xin quyền, không thì gạt công tắc về tắt. */
    private fun cancelPending(onSkip: (() -> Unit)?) {
        if (onSkip != null) onSkip() else { wantEnable = false; render() }
    }

    private fun openListenerSettings() {
        val cn = ComponentName(this, MapsNotificationListener::class.java)
        if (Build.VERSION.SDK_INT >= 30) try {
            startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_DETAIL_SETTINGS)
                .putExtra(Settings.EXTRA_NOTIFICATION_LISTENER_COMPONENT_NAME, cn.flattenToString()))
            return
        } catch (_: Throwable) {}
        try { startActivity(Intent(Settings.ACTION_NOTIFICATION_LISTENER_SETTINGS)) }
        catch (_: Throwable) { openAppSettings() }
    }

    @Suppress("BatteryLife")
    private fun openBatteryDialog() {
        try {
            startActivity(Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, Uri.parse("package:$packageName")))
        } catch (_: Throwable) {
            try { startActivity(Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS)) }
            catch (_: Throwable) { awayForSetup = false; continueSetup() }
        }
    }

    private fun openAppSettings() {
        try {
            startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:$packageName")))
        } catch (_: Throwable) {}
    }
}
