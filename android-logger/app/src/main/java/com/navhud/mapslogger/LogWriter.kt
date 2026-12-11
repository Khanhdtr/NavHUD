package com.navhud.mapslogger

import android.content.Context
import android.graphics.Bitmap
import java.io.File
import java.io.FileOutputStream
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

class LogWriter(ctx: Context) {
    private val root: File = File(ctx.getExternalFilesDir(null), "logs").apply { mkdirs() }
    private val iconDir: File = File(root, "icons").apply { mkdirs() }
    private val day = SimpleDateFormat("yyyyMMdd", Locale.US)
    private val ts = SimpleDateFormat("yyyy-MM-dd HH:mm:ss.SSS", Locale.US)

    val rawFile: File get() = File(root, "raw_${day.format(Date())}.log")
    val parsedFile: File get() = File(root, "parsed_${day.format(Date())}.jsonl")

    fun now(): String = ts.format(Date())

    @Synchronized
    fun raw(block: String) {
        rawFile.appendText("==== ${now()} ====\n$block\n\n")
    }

    @Synchronized
    fun parsed(jsonLine: String) {
        parsedFile.appendText(jsonLine + "\n")
    }

    fun saveIcon(hash: String, bmp: Bitmap): File {
        val f = File(iconDir, "$hash.png")
        if (!f.exists()) FileOutputStream(f).use { bmp.compress(Bitmap.CompressFormat.PNG, 100, it) }
        return f
    }

    fun describe(): String = "Thư mục log:\n${root.absolutePath}\n" +
        "raw: ${rawFile.name} (${rawFile.length() / 1024} KB)\n" +
        "parsed: ${parsedFile.name} (${parsedFile.length() / 1024} KB)\n" +
        "icons: ${iconDir.listFiles()?.size ?: 0} file"
}
