package com.navhud.mapslogger

import android.graphics.Bitmap
import android.os.Handler
import android.os.Looper

/** Chỉ dẫn mới nhất đọc được từ Google Maps. Dịch vụ HUD đăng ký để gửi sang màn hình. */
object NavState {
    var icon: Bitmap? = null
    var active = false          // Maps đang chỉ đường (notification còn treo)
    var dist = ""; var road = ""; var roadDesc = ""; var ete = ""; var totalDist = ""; var eta = ""
    var listenerConnected = false

    private val main = Handler(Looper.getMainLooper())
    private val listeners = java.util.concurrent.CopyOnWriteArrayList<() -> Unit>()

    fun addListener(cb: () -> Unit) { listeners.addIfAbsent(cb) }
    fun removeListener(cb: () -> Unit) { listeners.remove(cb) }
    private fun fire() { main.post { for (l in listeners) l() } }

    fun publish(bmp: Bitmap?, active: Boolean,
                dist: String, road: String, roadDesc: String, ete: String, totalDist: String, eta: String) {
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
