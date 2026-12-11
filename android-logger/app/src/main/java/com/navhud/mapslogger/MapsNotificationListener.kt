package com.navhud.mapslogger

import android.app.Notification
import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.Typeface
import android.graphics.drawable.Icon
import android.os.Build
import android.os.Bundle
import android.service.notification.NotificationListenerService
import android.service.notification.StatusBarNotification
import android.text.Html
import android.text.Spanned
import android.text.style.StyleSpan
import android.util.Log
import android.view.LayoutInflater
import android.view.View
import android.view.ViewGroup
import android.widget.ImageView
import android.widget.TextView
import org.json.JSONObject
import java.security.MessageDigest

class MapsNotificationListener : NotificationListenerService() {
    companion object {
        const val TAG = "MapsLogger"
        const val GMAPS = "com.google.android.apps.maps"
    }

    private lateinit var log: LogWriter

    override fun onCreate() {
        super.onCreate()
        log = LogWriter(this)
    }

    override fun onListenerConnected() {
        NavState.listenerConnected = true
        NavState.notifyChanged()
        log.raw("LISTENER CONNECTED. Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT}) ${Build.MANUFACTURER} ${Build.MODEL}")
        try {
            activeNotifications?.filter { it.packageName == GMAPS }?.forEach { handle("active", it) }
        } catch (e: Throwable) { Log.w(TAG, "activeNotifications failed", e) }
    }

    override fun onListenerDisconnected() {
        NavState.listenerConnected = false
        NavState.notifyChanged()
        log.raw("LISTENER DISCONNECTED")
    }

    override fun onNotificationPosted(sbn: StatusBarNotification?) {
        if (sbn?.packageName == GMAPS) handle("posted", sbn)
    }

    override fun onNotificationRemoved(sbn: StatusBarNotification?) {
        if (sbn?.packageName == GMAPS) handle("removed", sbn)
    }

    // ------------------------------------------------------------------

    private fun handle(event: String, sbn: StatusBarNotification) {
        try {
            val n = sbn.notification
            val ex = n.extras
            val sb = StringBuilder()
            sb.append("EVENT=$event pkg=${sbn.packageName} id=${sbn.id} tag=${sbn.tag} key=${sbn.key}\n")
            sb.append("ongoing=${sbn.isOngoing} clearable=${sbn.isClearable} flags=0x${Integer.toHexString(n.flags)} ")
            sb.append("channel=${n.channelId} group=${n.group} priority=${n.priority} postTime=${sbn.postTime}\n")
            sb.append("category=${n.category} visibility=${n.visibility} when=${n.`when`}\n")
            sb.append("largeIcon=${n.getLargeIcon() != null} smallIcon=${n.smallIcon != null} ")
            sb.append("contentView=${n.contentView != null} bigContentView=${n.bigContentView != null}\n")
            if (Build.VERSION.SDK_INT >= 36) {
                try {
                    val m = Notification::class.java.getMethod("getShortCriticalText")
                    sb.append("shortCriticalText=${m.invoke(n)}\n")
                } catch (_: Throwable) {}
            }
            sb.append("--- extras ---\n")
            for (k in ex.keySet().sorted()) sb.append("  $k = ${describe(ex.get(k))}\n")

            // RemoteViews: dựng lại giao diện và liệt kê mọi text/ảnh bên trong
            val rv = StringBuilder()
            dumpRemoteViews(n, rv)
            sb.append("--- remoteviews ---\n").append(rv)

            // Icon
            var iconHash = ""
            var iconBmp: Bitmap? = null
            n.getLargeIcon()?.let { ic ->
                iconBmp = iconToBitmap(ic, 64)
                iconBmp?.let { b ->
                    iconHash = md5(pack1bpp(b)).takeLast(10)
                    log.saveIcon(iconHash, b)
                    sb.append("--- icon 32x32 (hash $iconHash) ---\n").append(ascii(b, 32))
                }
            }

            log.raw(sb.toString())

            // ---------------- parse ----------------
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

            val j = JSONObject()
            j.put("ts", log.now())
            j.put("event", event)
            j.put("id", sbn.id)
            j.put("ongoing", sbn.isOngoing)
            j.put("channel", n.channelId ?: "")
            j.put("distToNext", title?.toString() ?: "")
            j.put("instruction", text?.toString() ?: "")
            j.put("road", road)
            j.put("roadDesc", roadDesc)
            j.put("subText", sub ?: "")
            j.put("ete", ete)
            j.put("totalDist", totalDist)
            j.put("eta", eta)
            j.put("iconHash", iconHash)
            j.put("template", ex.getString(Notification.EXTRA_TEMPLATE) ?: "")
            log.parsed(j.toString())

            val pretty = StringBuilder()
            pretty.append("event      : $event  (id=${sbn.id}, ongoing=${sbn.isOngoing})\n")
            pretty.append("distToNext : ${title ?: ""}\n")
            pretty.append("road       : $road\n")
            pretty.append("roadDesc   : $roadDesc\n")
            pretty.append("ete        : $ete\n")
            pretty.append("totalDist  : $totalDist\n")
            pretty.append("eta        : $eta\n")
            pretty.append("iconHash   : $iconHash\n")
            pretty.append("channel    : ${n.channelId}\n")
            pretty.append("time       : ${log.now()}")
            NavState.publish(pretty.toString(), sb.toString(), iconBmp, event != "removed",
                title?.toString() ?: "", road, roadDesc, ete, totalDist, eta)
            Log.i(TAG, j.toString())
        } catch (e: Throwable) {
            Log.e(TAG, "handle failed", e)
            log.raw("ERROR $event: $e\n${Log.getStackTraceString(e)}")
        }
    }

    private fun describe(v: Any?): String = when (v) {
        null -> "null"
        is Spanned -> "\"$v\"  [Spanned html=${Html.toHtml(v, Html.TO_HTML_PARAGRAPH_LINES_CONSECUTIVE).trim()}]"
        is CharSequence -> "\"$v\""
        is Icon -> "Icon(type=${v.type})"
        is Bitmap -> "Bitmap(${v.width}x${v.height})"
        is Array<*> -> v.joinToString(prefix = "[", postfix = "]") { describe(it) }
        is Bundle -> v.keySet().joinToString(prefix = "Bundle{", postfix = "}") { "$it=${describe(v.get(it))}" }
        else -> "$v (${v.javaClass.simpleName})"
    }

    private fun dumpRemoteViews(n: Notification, out: StringBuilder) {
        val appCtx = try { createPackageContext(GMAPS, Context.CONTEXT_IGNORE_SECURITY) } catch (e: Throwable) {
            out.append("  cannot create package context: $e\n"); return
        }
        for ((name, rv) in listOf(
            "content" to runCatching { Notification.Builder.recoverBuilder(this, n).createContentView() }.getOrNull(),
            "big" to runCatching { Notification.Builder.recoverBuilder(this, n).createBigContentView() }.getOrNull()
        )) {
            if (rv == null) { out.append("  [$name] null\n"); continue }
            try {
                val inflater = appCtx.getSystemService(Context.LAYOUT_INFLATER_SERVICE) as LayoutInflater
                val vg = inflater.inflate(rv.layoutId, null) as ViewGroup
                rv.reapply(appCtx, vg)
                out.append("  [$name] layoutId=${rv.layoutId}\n")
                walk(vg, appCtx, out, "    ")
            } catch (e: Throwable) {
                out.append("  [$name] inflate failed: $e\n")
            }
        }
    }

    private fun walk(v: View, appCtx: Context, out: StringBuilder, indent: String) {
        val name = try { if (v.id > 0) appCtx.resources.getResourceEntryName(v.id) else "" } catch (_: Throwable) { "" }
        when (v) {
            is TextView -> if (v.text.isNotEmpty())
                out.append("$indent${v.javaClass.simpleName}:$name = \"${v.text}\"${if (v.text is Spanned) " (Spanned)" else ""}\n")
            is ImageView -> out.append("$indent${v.javaClass.simpleName}:$name drawable=${v.drawable?.javaClass?.simpleName} " +
                "${v.drawable?.intrinsicWidth}x${v.drawable?.intrinsicHeight}\n")
        }
        if (v is ViewGroup) for (i in 0 until v.childCount) walk(v.getChildAt(i), appCtx, out, indent)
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

    /** 1 bit/pixel, dựa trên alpha giống Gadgetbridge. */
    private fun pack1bpp(b: Bitmap): ByteArray {
        val w = b.width; val h = b.height
        val out = ByteArray(w * h / 8)
        for (y in 0 until h) for (x in 0 until w) {
            val on = (b.getPixel(x, y) ushr 24) >= 0x80
            if (on) { val i = y * w + x; out[i / 8] = (out[i / 8].toInt() or (0x80 ushr (i % 8))).toByte() }
        }
        return out
    }

    private fun ascii(b: Bitmap, n: Int): String {
        val s = Bitmap.createScaledBitmap(b, n, n, false)
        val sb = StringBuilder()
        for (y in 0 until n) {
            for (x in 0 until n) sb.append(if ((s.getPixel(x, y) ushr 24) >= 0x80) '#' else '.')
            sb.append('\n')
        }
        return sb.toString()
    }

    private fun md5(d: ByteArray): String =
        MessageDigest.getInstance("MD5").digest(d).joinToString("") { "%02x".format(it) }
}
