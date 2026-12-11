package com.navhud.mapslogger

import android.Manifest
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothManager
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanFilter
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.content.pm.PackageManager
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelUuid
import android.util.Log
import no.nordicsemi.android.ble.BleManager
import no.nordicsemi.android.ble.observer.ConnectionObserver
import java.io.InputStream
import java.io.OutputStream
import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.LinkedBlockingQueue

/** Kênh truyền gói tới HUD. Mọi hàm gọi lại đều chạy trên luồng chính. */
interface HudTransport {
    interface Callbacks {
        fun onStatus(text: String)
        fun onReady()                 // đã nối và sẵn sàng gửi/nhận
        fun onLost()
        fun onPacket(pkt: ByteArray)
    }
    fun start()
    fun stop()
    fun send(pkt: ByteArray)
}

/* ------------------------------------------------------------------ Bluetooth LE thật */

class BleTransport(private val ctx: Context, private val cb: HudTransport.Callbacks) : HudTransport {
    private val main = Handler(Looper.getMainLooper())
    private val prefs = ctx.getSharedPreferences("hud", Context.MODE_PRIVATE)
    private val mgr = Mgr(ctx)
    private var stopped = true
    private var scanning = false

    private inner class Mgr(c: Context) : BleManager(c) {
        private var rx: BluetoothGattCharacteristic? = null
        private var tx: BluetoothGattCharacteristic? = null

        override fun getMinLogPriority() = Log.INFO
        override fun log(priority: Int, message: String) { Log.println(priority, "HudBle", message) }

        override fun isRequiredServiceSupported(gatt: BluetoothGatt): Boolean {
            val s = gatt.getService(HudProto.NUS_SERVICE) ?: return false
            rx = s.getCharacteristic(HudProto.NUS_RX)
            tx = s.getCharacteristic(HudProto.NUS_TX)
            return rx != null && tx != null
        }

        override fun initialize() {
            setNotificationCallback(tx).with { _, data -> data.value?.let { cb.onPacket(it) } }
            enableNotifications(tx).enqueue()
        }

        override fun onServicesInvalidated() { rx = null; tx = null }

        fun write(p: ByteArray) {
            val c = rx ?: return
            // Ghi không cần phản hồi; thư viện tự xếp hàng và chờ hệ thống báo xong từng gói
            writeCharacteristic(c, p, BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE).enqueue()
        }
    }

    init {
        mgr.setConnectionObserver(object : ConnectionObserver {
            override fun onDeviceConnecting(device: BluetoothDevice) { cb.onStatus("đang kết nối ${device.address}") }
            override fun onDeviceConnected(device: BluetoothDevice) { cb.onStatus("đã kết nối, đang dò dịch vụ") }
            override fun onDeviceReady(device: BluetoothDevice) {
                prefs.edit().putString("addr", device.address).apply()
                cb.onStatus("đã kết nối ${device.address}")
                cb.onReady()
            }
            override fun onDeviceDisconnecting(device: BluetoothDevice) {}
            override fun onDeviceFailedToConnect(device: BluetoothDevice, reason: Int) {
                cb.onStatus("kết nối thất bại (mã $reason), sẽ tìm lại")
                cb.onLost()
                retryLater()
            }
            override fun onDeviceDisconnected(device: BluetoothDevice, reason: Int) {
                cb.onLost()
                if (reason == ConnectionObserver.REASON_LINK_LOSS) {
                    cb.onStatus("mất kết nối, đang chờ HUD xuất hiện lại")   // thư viện tự nối lại
                } else {
                    cb.onStatus("đã ngắt (mã $reason)")
                    retryLater()
                }
            }
        })
    }

    private fun adapter(): BluetoothAdapter? =
        (ctx.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager).adapter

    private fun hasPermission(): Boolean {
        val need = if (Build.VERSION.SDK_INT >= 31)
            arrayOf(Manifest.permission.BLUETOOTH_SCAN, Manifest.permission.BLUETOOTH_CONNECT)
        else arrayOf(Manifest.permission.ACCESS_FINE_LOCATION)
        return need.all { ctx.checkSelfPermission(it) == PackageManager.PERMISSION_GRANTED }
    }

    private val scanCb = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, result: ScanResult) {
            if (!scanning || stopped) return
            stopScan()
            connect(result.device)
        }
        override fun onScanFailed(errorCode: Int) {
            scanning = false
            cb.onStatus("quét Bluetooth lỗi (mã $errorCode)")
            retryLater()
        }
    }

    private val scanTimeout = Runnable {
        if (!scanning || stopped) return@Runnable
        stopScan()
        val saved = prefs.getString("addr", null)
        val a = adapter()
        if (saved != null && a != null && BluetoothAdapter.checkBluetoothAddress(saved)) {
            cb.onStatus("chưa thấy HUD, chờ thiết bị đã nhớ $saved")
            connect(a.getRemoteDevice(saved))
        } else {
            cb.onStatus("chưa thấy HUD, quét tiếp")
            retryLater()
        }
    }

    private val retry = Runnable { if (!stopped) startScan() }
    private fun retryLater() { main.removeCallbacks(retry); main.postDelayed(retry, 3000) }

    @Suppress("MissingPermission")
    private fun startScan() {
        if (stopped || scanning || mgr.isConnected) return
        val a = adapter()
        if (a == null || !a.isEnabled) { cb.onStatus("Bluetooth đang tắt"); retryLater(); return }
        if (!hasPermission()) { cb.onStatus("chưa cấp quyền Bluetooth cho app"); retryLater(); return }
        val scanner = a.bluetoothLeScanner ?: run { retryLater(); return }
        val filter = ScanFilter.Builder().setServiceUuid(ParcelUuid(HudProto.NUS_SERVICE)).build()
        val settings = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        try {
            scanner.startScan(listOf(filter), settings, scanCb)
            scanning = true
            cb.onStatus("đang tìm HUD")
            main.postDelayed(scanTimeout, 15000)
        } catch (e: Throwable) {
            cb.onStatus("không quét được: ${e.message}")
            retryLater()
        }
    }

    @Suppress("MissingPermission")
    private fun stopScan() {
        main.removeCallbacks(scanTimeout)
        if (!scanning) return
        scanning = false
        try { adapter()?.bluetoothLeScanner?.stopScan(scanCb) } catch (_: Throwable) {}
    }

    private fun connect(device: BluetoothDevice) {
        mgr.connect(device)
            .retry(3, 300)
            .useAutoConnect(true)      // mất sóng thì hệ thống tự nối lại khi HUD xuất hiện
            .timeout(0)
            .enqueue()
    }

    override fun start() {
        stopped = false
        startScan()
    }

    override fun stop() {
        stopped = true
        main.removeCallbacks(retry)
        stopScan()
        mgr.disconnect().enqueue()
        mgr.close()
    }

    override fun send(pkt: ByteArray) = mgr.write(pkt)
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
