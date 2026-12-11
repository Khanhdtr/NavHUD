package com.navhud.mapslogger

import android.graphics.Bitmap
import android.os.Handler
import android.os.Looper

/** Trạng thái mới nhất, Activity đăng ký để hiển thị. */
object NavState {
    var parsedText: String = "(chưa có dữ liệu)"
    var rawText: String = ""
    var icon: Bitmap? = null
    var active = false          // Maps đang chỉ đường (notification còn treo)
    var dist = ""; var road = ""; var roadDesc = ""; var ete = ""; var totalDist = ""; var eta = ""
    var eventCount = 0
    var listenerConnected = false

    private val main = Handler(Looper.getMainLooper())
    private var observer: (() -> Unit)? = null
    private val listeners = java.util.concurrent.CopyOnWriteArrayList<() -> Unit>()

    fun observe(cb: (() -> Unit)?) { observer = cb }
    fun addListener(cb: () -> Unit) { listeners.addIfAbsent(cb) }
    fun removeListener(cb: () -> Unit) { listeners.remove(cb) }
    private fun fire() { main.post { observer?.invoke(); for (l in listeners) l() } }

    fun publish(parsed: String, raw: String, bmp: Bitmap?, active: Boolean,
                dist: String, road: String, roadDesc: String, ete: String, totalDist: String, eta: String) {
        parsedText = parsed; rawText = raw; eventCount++
        this.active = active
        if (active) {
            this.dist = dist; this.road = road; this.roadDesc = roadDesc
            this.ete = ete; this.totalDist = totalDist; this.eta = eta
            if (bmp != null) icon = bmp
        } else icon = null
        fire()
    }

    fun notifyChanged() { fire() }
}
