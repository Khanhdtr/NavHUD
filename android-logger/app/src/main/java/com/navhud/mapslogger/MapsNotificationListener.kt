package com.navhud.mapslogger

import android.app.Notification
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Typeface
import android.graphics.drawable.Icon
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import android.text.Spanned
import android.text.style.StyleSpan
import android.util.Log

/** Đọc thông báo chỉ đường của Google Maps và đưa vào NavState. */
class MapsNotificationListener : NotificationListenerService() {
    companion object {
        const val TAG = "NavHudListener"
        const val GMAPS = "com.google.android.apps.maps"
    }

    override fun onListenerConnected() {
        NavState.listenerConnected = true
        NavState.notifyChanged()
        try {
            activeNotifications?.filter { it.packageName == GMAPS }?.forEach { handle(it, false) }
        } catch (e: Throwable) { Log.w(TAG, "activeNotifications failed", e) }
    }

    override fun onListenerDisconnected() {
        NavState.listenerConnected = false
        NavState.notifyChanged()
    }

    override fun onNotificationPosted(sbn: StatusBarNotification?) {
        if (sbn?.packageName == GMAPS) handle(sbn, false)
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification?) {
        if (sbn?.packageName == GMAPS) handle(sbn, true)
    }

    private fun handle(sbn: StatusBarNotification, removed: Boolean) {
        try {
            val n = sbn.notification
            val ex = n.extras
            val iconBmp: Bitmap? = n.getLargeIcon()?.let { iconToBitmap(it, 64) }

            val title = ex.getCharSequence(Notification.EXTRA_TITLE)
            val text = ex.getCharSequence(Notification.EXTRA_TEXT)
            val sub = ex.getCharSequence(Notification.EXTRA_SUB_TEXT)?.toString()
                ?.replace(" ", " ")

            var road = ""; var roadDesc = ""
            if (text is Spanned) {
                val (b, nrm) = splitBold(text)
                road = b; roadDesc = nrm
            } else road = text?.toString() ?: ""

            var ete = ""; var totalDist = ""; var eta = ""
            sub?.split("·")?.map { it.trim() }?.let { p ->
                if (p.size >= 3) { ete = p[0]; totalDist = p[1]; eta = p[2].replace("ETA", "").replace("Dự kiến", "").trim() }
            }

            NavState.publish(iconBmp, !removed, title?.toString() ?: "", road, roadDesc, ete, totalDist, eta)
        } catch (e: Throwable) {
            Log.e(TAG, "handle failed", e)
        }
    }

    /**
     * Tách câu chỉ dẫn thành (tên đường, phần mô tả).
     * Tên đường = từ chữ đậm đầu tiên đến chữ đậm cuối cùng, giữ nguyên phần nằm giữa
     * (ví dụ "QL1A Đỗ Mười", "Cầu vượt Quang Trung 2 / Tô Ký"). Mô tả = phần chữ thường đứng trước và sau.
     */
    private fun splitBold(s: Spanned): Pair<String, String> {
        var first = -1; var last = -1
        var i = 0
        while (i < s.length) {
            val next = s.nextSpanTransition(i, s.length, StyleSpan::class.java)
            val isBold = s.getSpans(i, next, StyleSpan::class.java).any { it.style and Typeface.BOLD != 0 }
            if (isBold && s.subSequence(i, next).isNotBlank()) {
                if (first < 0) first = i
                last = next
            }
            i = next
        }
        if (first < 0) return "" to s.toString().trim()
        val road = s.subSequence(first, last).toString().trim()
        val desc = (s.subSequence(0, first).toString().trim() + " " + s.subSequence(last, s.length).toString().trim()).trim()
        return road to desc
    }

    private fun iconToBitmap(ic: Icon, size: Int): Bitmap? {
        val d = ic.loadDrawable(this) ?: return null
        val b = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        val c = Canvas(b)
        d.setBounds(0, 0, size, size)
        d.draw(c)
        return b
    }
}
