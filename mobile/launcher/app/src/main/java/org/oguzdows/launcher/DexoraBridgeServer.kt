package org.oguzdows.launcher

import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.BatteryManager
import android.os.Build
import org.json.JSONArray
import org.json.JSONObject
import java.io.ByteArrayOutputStream
import java.io.OutputStream
import java.net.InetAddress
import java.net.ServerSocket
import java.net.Socket
import java.net.URLDecoder
import java.util.concurrent.Executors

/** Yalnız 127.0.0.1 (adb forward) üzerinden çalışan yerel Dexora köprü servisi. Ek izin gerekmez. */
class DexoraBridgeServer(private val ctx: Context, private val port: Int = 47556) {
    private val pool = Executors.newCachedThreadPool()
    @Volatile private var server: ServerSocket? = null

    fun start() {
        if (server != null) return
        pool.execute {
            runCatching {
                val ss = ServerSocket(port, 8, InetAddress.getByName("127.0.0.1"))
                server = ss
                while (!ss.isClosed) handle(ss.accept())
            }
        }
    }

    fun stop() {
        runCatching { server?.close() }
        server = null
    }

    private fun handle(sock: Socket) {
        pool.execute {
            sock.use {
                val line = it.getInputStream().bufferedReader().readLine() ?: return@use
                val path = line.split(" ").getOrNull(1) ?: "/"
                val parts = path.split("?", limit = 2)
                val route = parts[0]
                val query = parts.getOrNull(1) ?: ""
                val out = it.getOutputStream()
                when (route) {
                    "/info" -> sendJson(out, deviceInfo())
                    "/apps" -> sendJson(out, appsJson())
                    "/icon" -> {
                        val pkg = param(query, "pkg")
                        val png = pkg?.let { p -> iconPng(p) }
                        if (png != null) sendBytes(out, "image/png", png) else sendText(out, 404, "not found")
                    }
                    "/launch" -> {
                        val pkg = param(query, "pkg")
                        val ok = pkg != null && launchApp(pkg)
                        sendJson(out, JSONObject().put("ok", ok).toString())
                    }
                    else -> sendText(out, 404, "not found")
                }
            }
        }
    }

    private fun param(q: String, key: String): String? =
        q.split("&").firstOrNull { it.startsWith("$key=") }?.substringAfter("=")?.let { URLDecoder.decode(it, "UTF-8") }

    private fun deviceInfo(): String {
        val bm = ctx.registerReceiver(null, IntentFilter(Intent.ACTION_BATTERY_CHANGED))
        val level = bm?.getIntExtra(BatteryManager.EXTRA_LEVEL, -1) ?: -1
        return JSONObject()
            .put("model", Build.MODEL ?: "Android")
            .put("manufacturer", Build.MANUFACTURER ?: "")
            .put("android", Build.VERSION.RELEASE ?: "")
            .put("sdk", Build.VERSION.SDK_INT)
            .put("battery", level)
            .toString()
    }

    private fun appsJson(): String {
        val arr = JSONArray()
        for (a in loadInstalledApps(ctx)) {
            arr.put(JSONObject().put("pkg", a.packageName).put("name", a.label).put("category", a.category))
        }
        return JSONObject().put("apps", arr).toString()
    }

    private fun iconPng(pkg: String): ByteArray? = runCatching {
        val d = ctx.packageManager.getApplicationIcon(pkg)
        val bmp = Bitmap.createBitmap(96, 96, Bitmap.Config.ARGB_8888)
        d.setBounds(0, 0, 96, 96); d.draw(Canvas(bmp))
        ByteArrayOutputStream().also { bmp.compress(Bitmap.CompressFormat.PNG, 95, it) }.toByteArray()
    }.getOrNull()

    private fun launchApp(pkg: String): Boolean = runCatching {
        val i = ctx.packageManager.getLaunchIntentForPackage(pkg) ?: return false
        ctx.startActivity(i.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)); true
    }.getOrDefault(false)

    private fun sendJson(out: OutputStream, body: String) = sendBytes(out, "application/json; charset=utf-8", body.toByteArray())
    private fun sendText(out: OutputStream, code: Int, body: String) {
        val b = body.toByteArray()
        out.write("HTTP/1.1 $code OK\r\nContent-Type: text/plain\r\nContent-Length: ${b.size}\r\nConnection: close\r\n\r\n".toByteArray())
        out.write(b)
    }
    private fun sendBytes(out: OutputStream, mime: String, data: ByteArray) {
        out.write("HTTP/1.1 200 OK\r\nContent-Type: $mime\r\nContent-Length: ${data.size}\r\nConnection: close\r\n\r\n".toByteArray())
        out.write(data)
    }
}
