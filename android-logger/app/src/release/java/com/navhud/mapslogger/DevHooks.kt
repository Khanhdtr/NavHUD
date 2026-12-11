package com.navhud.mapslogger

/** Bản release không có công cụ thử nghiệm. Xem src/debug để biết bản đầy đủ. */
object DevHooks {
    const val DEBUG = false

    @Suppress("UNUSED_PARAMETER")
    fun transport(kind: String, cb: HudTransport.Callbacks): HudTransport? = null

    @Suppress("UNUSED_PARAMETER")
    fun log(tag: String, s: String) {}
}
