package com.navhud.mapslogger

import android.Manifest
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import no.nordicsemi.android.ble.BleManager
import no.nordicsemi.android.ble.observer.ConnectionObserver

/**
 * Đường ghi sang đồng hồ Galaxy Fit3 qua GATT (dịch vụ phụ kiện Samsung 0x1A1A).
 *
 * Android dùng chung một kết nối Bluetooth cho mọi app, nên Galaxy Wearable vẫn nối và hoạt động bình thường
 * trong lúc NavHUD ghi khung của mình. Mỗi lần gọi [send] là đúng một khung, một lần ghi (đồng hồ sao chép từng
 * lần ghi thành một bản tin riêng trong RAM). Không bao giờ đọc hay trả lời gì về phía đồng hồ.
 *
 * Tìm đồng hồ: thiết bị đã ghép đôi có tên bắt đầu bằng "Galaxy Fit3" (ưu tiên địa chỉ đã nhớ); nếu điện thoại
 * chưa ghép đôi với đồng hồ (firmware đã vá Bluetooth) thì quét theo tên.
 */
class Fit3Link(private val ctx: Context, private val cb: HudTransport.Callbacks) : HudTransport {
    companion object {
        const val NAME_PREFIX = "Galaxy Fit3"
        private const val MIN_GAP_MS = 120L           // thưa khung ra: vài khung mỗi giây là đủ
        private const val PREF_ADDR = "fit3_addr"
        private const val SHARED_MTU = 517            // MTU Galaxy Wearable thoả thuận với đồng hồ (docs/ble.md của toolkit)
    }

    private val main = Handler(Looper.getMainLooper())
    private val prefs = ctx.getSharedPreferences("hud", Context.MODE_PRIVATE)
    private val mgr = Mgr(ctx)
    private var stopped = true
    private var scanning = false
    private val queue = ArrayDeque<ByteArray>()
    private var lastSendAt = 0L
    private var sending = false
    private var linkMtu = 23
    fun mtu() = linkMtu

    private inner class Mgr(c: Context) : BleManager(c) {
        private var wr: BluetoothGattCharacteristic? = null
        private var writeType = BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT

        override fun getMinLogPriority() = Log.INFO
        override fun log(priority: Int, message: String) { Log.println(priority, "Fit3Link", message) }

        override fun isRequiredServiceSupported(gatt: BluetoothGatt): Boolean {
            val s = gatt.getService(Fit3Proto.SERVICE) ?: return false
            val c = s.getCharacteristic(Fit3Proto.WRITE) ?: return false
            val p = c.properties
            writeType = if (p and BluetoothGattCharacteristic.PROPERTY_WRITE != 0) BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
                        else BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE
            wr = c
            return true
        }

        override fun initialize() {
            // BLE chỉ cho thoả thuận MTU một lần mỗi kết nối. Khi Galaxy Wearable đã thoả thuận trước (517),
            // đồng hồ trả lời INVALID PDU cho lần xin của ta; khi đó dùng MTU của kết nối chung.
            requestMtu(517)
                .with { _, m -> linkMtu = m; Log.i("Fit3Link", "MTU $m") }
                .fail { _, status -> linkMtu = SHARED_MTU; Log.i("Fit3Link", "xin MTU lỗi $status, dùng MTU chung $SHARED_MTU") }
                .enqueue()
        }

        override fun onServicesInvalidated() { wr = null }

        fun write(f: ByteArray, done: () -> Unit) {
            val c = wr ?: run { done(); return }
            if (f.size > linkMtu - 3) {
                Log.w("Fit3Link", "khung ${f.size} byte vượt MTU $linkMtu, bỏ qua")
                done(); return
            }
            writeCharacteristic(c, f, writeType)
                .done { done() }
                .fail { _, status -> Log.w("Fit3Link", "ghi lỗi $status"); done() }
                .enqueue()
        }
    }

    init {
        mgr.setConnectionObserver(object : ConnectionObserver {
            override fun onDeviceConnecting(device: BluetoothDevice) { cb.onStatus("đang nối đồng hồ") }
            override fun onDeviceConnected(device: BluetoothDevice) { cb.onStatus("đã nối đồng hồ, đang dò dịch vụ") }
            override fun onDeviceReady(device: BluetoothDevice) {
                prefs.edit().putString(PREF_ADDR, device.address).apply()
                cb.onStatus("đã nối đồng hồ")
                cb.onReady()
            }
            override fun onDeviceDisconnecting(device: BluetoothDevice) {}
            override fun onDeviceFailedToConnect(device: BluetoothDevice, reason: Int) {
                cb.onStatus("không nối được đồng hồ (mã $reason), sẽ thử lại")
                cb.onLost(); retryLater()
            }
            override fun onDeviceDisconnected(device: BluetoothDevice, reason: Int) {
                queue.clear(); sending = false
                cb.onLost()
                if (reason == ConnectionObserver.REASON_LINK_LOSS) cb.onStatus("mất sóng đồng hồ, chờ nối lại")
                else { cb.onStatus("đồng hồ đã ngắt (mã $reason)"); retryLater() }
            }
        })
    }

    private fun adapter(): BluetoothAdapter? = (ctx.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager).adapter

    private fun canConnect() = Build.VERSION.SDK_INT < 31 ||
        ctx.checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) == PackageManager.PERMISSION_GRANTED
    private fun canScan() = if (Build.VERSION.SDK_INT >= 31)
        ctx.checkSelfPermission(Manifest.permission.BLUETOOTH_SCAN) == PackageManager.PERMISSION_GRANTED
        else ctx.checkSelfPermission(Manifest.permission.ACCESS_FINE_LOCATION) == PackageManager.PERMISSION_GRANTED

    private val retry = Runnable { if (!stopped) find() }
    private fun retryLater() { main.removeCallbacks(retry); main.postDelayed(retry, 3000) }

    /** Chọn đồng hồ đã ghép đôi, không có thì quét theo tên. */
    @Suppress("MissingPermission")
    private fun find() {
        if (stopped || scanning || mgr.isConnected) return
        val a = adapter()
        if (a == null || !a.isEnabled) { cb.onStatus("Bluetooth đang tắt"); retryLater(); return }
        if (!canConnect()) { cb.onStatus("chưa cấp quyền Bluetooth cho app"); retryLater(); return }
        val saved = prefs.getString(PREF_ADDR, null)
        val bonded = try { a.bondedDevices.filter { (it.name ?: "").startsWith(NAME_PREFIX) } } catch (_: Throwable) { emptyList() }
        val dev = bonded.firstOrNull { it.address == saved } ?: bonded.firstOrNull()
        if (dev != null) { connect(dev); return }
        if (saved != null && BluetoothAdapter.checkBluetoothAddress(saved)) { connect(a.getRemoteDevice(saved)); return }
        startScan(a)
    }

    private val scanCb = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            if (!scanning || stopped) return
            val name = result.scanRecord?.deviceName ?: (try { result.device.name } catch (_: Throwable) { null }) ?: return
            if (!name.startsWith(NAME_PREFIX)) return
            stopScan(); connect(result.device)
        }
        override fun onScanFailed(errorCode: Int) { scanning = false; cb.onStatus("quét Bluetooth lỗi (mã $errorCode)"); retryLater() }
    }
    private val scanTimeout = Runnable { if (scanning && !stopped) { stopScan(); cb.onStatus("chưa thấy đồng hồ, tìm tiếp"); retryLater() } }

    @Suppress("MissingPermission")
    private fun startScan(a: BluetoothAdapter) {
        if (!canScan()) { cb.onStatus("chưa ghép đôi đồng hồ và thiếu quyền quét"); retryLater(); return }
        val scanner = a.bluetoothLeScanner ?: run { retryLater(); return }
        try {
            scanner.startScan(null, ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build(), scanCb)
            scanning = true
            cb.onStatus("đang tìm đồng hồ")
            main.postDelayed(scanTimeout, 15000)
        } catch (e: Throwable) { cb.onStatus("không quét được: ${e.message}"); retryLater() }
    }

    @Suppress("MissingPermission")
    private fun stopScan() {
        main.removeCallbacks(scanTimeout)
        if (!scanning) return
        scanning = false
        try { adapter()?.bluetoothLeScanner?.stopScan(scanCb) } catch (_: Throwable) {}
    }

    private fun connect(device: BluetoothDevice) {
        mgr.connect(device).retry(3, 300).useAutoConnect(true).timeout(0).enqueue()
    }

    override fun start() { stopped = false; find() }

    override fun stop() {
        stopped = true
        main.removeCallbacks(retry); main.removeCallbacks(pump)
        stopScan()
        queue.clear(); sending = false
        mgr.disconnect().enqueue()
        mgr.close()
    }

    /** Xếp một khung vào hàng; các khung được ghi lần lượt, cách nhau ít nhất [MIN_GAP_MS]. */
    override fun send(pkt: ByteArray) {
        if (!mgr.isConnected) return
        if (queue.size >= 16) queue.removeFirst()      // kẹt thì bỏ khung cũ, bản tin mới quan trọng hơn
        queue.addLast(pkt)
        pumpSoon()
    }

    private val pump = Runnable {
        if (sending || stopped) return@Runnable
        val f = queue.removeFirstOrNull() ?: return@Runnable
        sending = true
        lastSendAt = android.os.SystemClock.elapsedRealtime()
        mgr.write(f) { main.post { sending = false; pumpSoon() } }
    }

    private fun pumpSoon() {
        if (sending || queue.isEmpty()) return
        val wait = MIN_GAP_MS - (android.os.SystemClock.elapsedRealtime() - lastSendAt)
        main.removeCallbacks(pump)
        main.postDelayed(pump, if (wait > 0) wait else 0)
    }
}
