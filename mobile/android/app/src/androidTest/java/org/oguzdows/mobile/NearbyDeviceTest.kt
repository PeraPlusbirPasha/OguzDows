package org.oguzdows.mobile

import android.content.Intent
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.SystemClock
import androidx.lifecycle.Lifecycle
import androidx.test.core.app.ActivityScenario
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.test.platform.app.InstrumentationRegistry
import androidx.test.uiautomator.By
import androidx.test.uiautomator.Direction
import androidx.test.uiautomator.UiDevice
import org.json.JSONObject
import org.junit.Assert.*
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import java.io.File
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import java.util.concurrent.atomic.AtomicReference

/** Real API35 sockets/MediaStore/foreground-service/UI. No physical-device or Wi-Fi claim. */
@RunWith(AndroidJUnit4::class)
class NearbyDeviceTest {
    private val instrumentation = InstrumentationRegistry.getInstrumentation()
    private val context = instrumentation.targetContext
    private val device = UiDevice.getInstance(instrumentation)
    @Before fun emulatorOnly() {
        assertTrue(Build.HARDWARE.contains("ranchu") || Build.HARDWARE.contains("goldfish"))
        context.stopService(Intent(context, NearbyService::class.java))
        waitFor("previous nearby service stops") { NearbyService.current == null }
        device.wakeUp(); device.pressMenu()
    }
    private fun waitFor(label: String, timeout: Long = 30000, condition: () -> Boolean) {
        val end = SystemClock.elapsedRealtime() + timeout
        do { if (condition()) return; SystemClock.sleep(100) } while (SystemClock.elapsedRealtime() < end)
        throw AssertionError("Timed out: $label")
    }
    private fun identity(name: String) = NearbyIdentity(BridgeRules.token(16), name, "OğuzDows 2.1 · test peer", "android")
    private fun peer(host: NearbyHost) = NearbyPeer(host.device, "127.0.0.1", host.server.port, host.server.pin, SystemClock.elapsedRealtime())
    private fun wire(host: NearbyHost) = JSONObject().put("service", "oguzkopru").put("protocol", 2).put("kind", "hello")
        .put("device", host.device.json()).put("port", host.server.port).put("pin", host.server.pin)
    private fun meta(file: File) = BridgeItem(BridgeRules.token(16), file.name, file.length(), BridgeRules.sha(file.readBytes()))
    private fun saved(row: NearbyIncoming): ByteArray = requireNotNull(context.contentResolver.openInputStream(Uri.parse(row.savedUri))).use { it.readBytes() }
    private fun clear(row: NearbyIncoming) { if (row.savedUri.isNotEmpty()) context.contentResolver.delete(Uri.parse(row.savedUri), null, null) }
    @Test fun nativeTransfer() {
        val host = NearbyHost(context, identity("Salon telefonu")).start()
        val source = File(context.cacheDir, "nearby-native-${BridgeRules.token(16)}.txt").apply { writeText("actual native protocol2 TLS\n") }
        var savedRow: NearbyIncoming? = null
        val discoveryPort = DatagramSocket(0).use { it.localPort }
        val discovery = NearbyDiscovery(context, host.device, host.server.port, host.server.pin, discoveryPort).start()
        try {
            val other = identity("Çalışma Pi")
            val announcement = wire(host).put("device", other.json()).toString().toByteArray()
            DatagramSocket().use { socket -> socket.send(DatagramPacket(announcement, announcement.size, InetAddress.getByName("127.0.0.1"), discoveryPort)) }
            waitFor("actual UDP beacon is received") { discovery.snapshot().any { it.device.id == other.id } }
            assertEquals(other.name, discovery.snapshot().first { it.device.id == other.id }.device.name)
            assertEquals(other.os, discovery.snapshot().first { it.device.id == other.id }.device.os)
            for (bad in listOf(announcement + ByteArray(1201), "{\"x\":1,\"x\":2}".toByteArray(), wire(host).put("protocol", 1).toString().toByteArray())) {
                try { discovery.ingest(bad, "127.0.0.1"); fail("malformed discovery accepted") } catch (_: Exception) { }
            }
            NearbyClient(peer(host).copy(pin = "0".repeat(64))).use { wrong ->
                try { wrong.send(other, meta(source), source); fail("wrong pin") } catch (_: Exception) { }
            }
            assertTrue(host.snapshot().isEmpty())
            // Exercise actual authorization/integrity gates without granting a reusable pair.
            val gates = NearbyHost(context, identity("İzin kapısı")).start()
            try {
                val transport = BridgeClient(BridgeInvitation("127.0.0.1", gates.server.port, gates.server.pin, ""))
                try {
                    fun offer(hash: String = meta(source).sha256): JSONObject = NearbyRules.decode(transport.request("POST", "/v2/transfers",
                        JSONObject().put("sender", other.json()).put("file", NearbyRules.fileJson(meta(source).copy(sha256 = hash)))))
                    val first = offer(); transport.bearer = first.getString("token")
                    try { transport.request("PUT", "/v2/transfers/${first.getString("id")}", source = source); fail("unconsented write") } catch (denied: BridgeDenied) { assertEquals(403, denied.status) }
                    assertTrue(gates.root.listFiles()!!.isEmpty())
                    gates.approve(first.getString("id"), false)
                    assertEquals("rejected", gates.snapshot().single().status)
                    transport.bearer = null
                    val bad = offer("0".repeat(64)); gates.approve(bad.getString("id"), true)
                    transport.bearer = first.getString("token")
                    try { transport.request("GET", "/v2/transfers/${bad.getString("id")}"); fail("capability crossed transfers") } catch (denied: BridgeDenied) { assertEquals(403, denied.status) }
                    transport.bearer = bad.getString("token")
                    try { transport.request("PUT", "/v2/transfers/${bad.getString("id")}", source = source); fail("wrong content hash published") } catch (denied: BridgeDenied) { assertEquals(400, denied.status) }
                    assertTrue(gates.snapshot().all { it.savedUri.isEmpty() }); assertTrue(gates.root.listFiles()!!.isEmpty())
                    transport.bearer = null
                    val cancelled = offer(); gates.approve(cancelled.getString("id"), true); gates.cancel(cancelled.getString("id"))
                    transport.bearer = cancelled.getString("token")
                    try { transport.request("PUT", "/v2/transfers/${cancelled.getString("id")}", source = source); fail("cancelled upload") } catch (denied: BridgeDenied) { assertEquals(403, denied.status) }
                    assertTrue(gates.snapshot().all { it.savedUri.isEmpty() }); assertTrue(gates.root.listFiles()!!.isEmpty())
                } finally { transport.forget() }
            } finally { gates.close() }
            val error = AtomicReference<Throwable?>()
            val result = AtomicReference<JSONObject?>()
            val thread = Thread { try { NearbyClient(peer(host)).use { result.set(it.send(other, meta(source), source)) } } catch (failure: Throwable) { error.set(failure) } }.apply { start() }
            waitFor("one receiver consent request") { host.snapshot().isNotEmpty() }
            val row = host.snapshot().single(); assertEquals("pending", row.status)
            assertFalse(File(host.root, row.id).exists())
            host.approve(row.id, true)
            thread.join(15000); assertFalse(thread.isAlive); assertNull(error.get())
            assertEquals("completed", result.get()?.getString("status"))
            savedRow = host.snapshot().single(); assertArrayEquals(source.readBytes(), saved(requireNotNull(savedRow)))
            assertEquals("completed", savedRow?.status)
            host.close(); assertArrayEquals(source.readBytes(), saved(requireNotNull(savedRow)))
            instrumentation.sendStatus(0, Bundle().apply { putString("stream", "\nNEARBY_NATIVE_EVIDENCE " + JSONObject().put("protocol", 2)
                .put("real_udp_discovery", true).put("device_name_and_os", true).put("pinned_tls", true).put("wrong_pin_rejected_before_metadata", true)
                .put("one_recipient_accept", true).put("automatic_upload_and_persistent_save", true).put("physical_devices", false).toString() + "\n") })
        } finally { savedRow?.let(::clear); discovery.close(); host.close(); source.delete() }
    }
    @Test fun pcArmInterop() {
        val folder = requireNotNull(context.getExternalFilesDir(null))
        val native = File(folder, "nearby-native.json"); val desktop = File(folder, "nearby-desktop.json")
        val complete = File(folder, "nearby-complete"); val verified = File(folder, "nearby-python-verified")
        val host = NearbyHost(context, identity("Native telefon test")).start()
        val source = File(context.cacheDir, "nearby-native-to-python.txt").apply { writeText("native protocol2 to Python\n") }
        var received: NearbyIncoming? = null
        try {
            native.writeText(wire(host).toString()) // Public endpoint metadata, no password or transfer capability.
            waitFor("Python offers one real file", 90000) { host.snapshot().isNotEmpty() }
            val request = host.snapshot().single(); assertEquals("nearby-python-to-native.txt", request.item.name)
            host.approve(request.id, true)
            waitFor("native verified and permanently saved Python bytes") { host.snapshot().single().status == "completed" }
            received = host.snapshot().single()
            assertEquals("Python protocol2 to native\n", saved(requireNotNull(received)).toString(Charsets.UTF_8))
            waitFor("Python public endpoint", 60000) { desktop.isFile }
            val remote = NearbyRules.decode(desktop.readBytes())
            val remoteDevice = NearbyIdentity.parse(remote.getJSONObject("device"))
            val target = NearbyPeer(remoteDevice, "10.0.2.2", remote.getInt("port"), remote.getString("pin"), SystemClock.elapsedRealtime())
            NearbyClient(target).use { client -> assertEquals("completed", client.send(host.device, meta(source), source).getString("status")) }
            waitFor("Python independently hashes persisted native bytes") { verified.isFile }
            val hashes = JSONObject().put("nearby-python-to-native.txt", BridgeRules.sha(saved(requireNotNull(received))))
                .put("nearby-native-to-python.txt", BridgeRules.sha(source.readBytes()))
            complete.writeText("protocol2 bidirectional persistent hashes verified")
            instrumentation.sendStatus(0, Bundle().apply { putString("stream", "\nNEARBY_INTEROP_EVIDENCE " + JSONObject().put("protocol", 2)
                .put("python_to_native", true).put("native_to_python", true).put("one_recipient_accept", true)
                .put("automatic_upload_and_persistent_save", true).put("pinned_tls", true).put("sha256_verified", true)
                .put("file_sha256", hashes).put("files_verified", 2).put("physical_devices", false).toString() + "\n") })
        } finally { received?.let(::clear); host.close(); source.delete(); native.delete(); desktop.delete() }
    }
    @Test fun oneAcceptAndBackground() {
        val scenario = ActivityScenario.launch<NearbyActivity>(Intent(context, NearbyActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
        val error = AtomicReference<Throwable?>(); val firstChunk = CountDownLatch(1); val continueSend = CountDownLatch(1)
        val source = File(context.cacheDir, "nearby-background-${BridgeRules.token(16)}.txt").apply { writeBytes(ByteArray(150000) { (it % 251).toByte() }) }
        var received: NearbyIncoming? = null
        var thread: Thread? = null
        try {
            waitFor("foreground service owns a live receiver") { NearbyService.current?.host != null }
            val service = requireNotNull(NearbyService.current); val host = requireNotNull(service.host)
            thread = Thread {
                try { NearbyClient(peer(host)).use { client -> client.send(identity("Gerçek test göndericisi"), meta(source), source,
                    update = { status, _, _ -> if (status == "Gönderiliyor" && firstChunk.count > 0) { firstChunk.countDown(); check(continueSend.await(20, TimeUnit.SECONDS)) } }) } }
                catch (failure: Throwable) { error.set(failure) }
            }.apply { start() }
            waitFor("pending real UI recipient request") { host.snapshot().isNotEmpty() }
            val id = host.snapshot().single().id
            var clicked = false
            repeat(18) {
                if (!clicked) {
                    val button = device.findObject(By.res("nearby-accept-$id"))
                    if (button != null) { button.click(); clicked = true }
                    else { device.findObject(By.res("nearby-scroll"))?.scroll(Direction.DOWN, .5f); SystemClock.sleep(250) }
                }
            }
            assertTrue("single actual Accept UI button", clicked)
            assertTrue(firstChunk.await(15, TimeUnit.SECONDS))
            val screenshots = File(context.getExternalFilesDir(null), "evidence").apply { mkdirs() }
            device.takeScreenshot(File(screenshots, "nearby-modern-ui.png"))
            scenario.moveToState(Lifecycle.State.CREATED) // Real Activity.onStop, NOT a mocked lifecycle.
            assertSame(service, NearbyService.current); assertFalse(host.closed)
            assertTrue(context.getSystemService(android.app.NotificationManager::class.java).activeNotifications.any { it.id == 709 })
            continueSend.countDown()
            thread.join(15000); assertFalse(thread.isAlive); assertNull(error.get())
            received = host.snapshot().single(); assertEquals("completed", received?.status)
            val notice = context.getSystemService(android.app.NotificationManager::class.java).activeNotifications.single { it.id == 709 }
            notice.notification.actions.single().actionIntent.send()
            waitFor("actual notification Stop action ends visible service") { NearbyService.current == null }
            assertArrayEquals(source.readBytes(), saved(requireNotNull(received)))
            instrumentation.sendStatus(0, Bundle().apply { putString("stream", "\nNEARBY_BACKGROUND_EVIDENCE " + JSONObject().put("protocol", 2)
                .put("real_accept_button", true).put("real_activity_stop", true).put("foreground_notification", true)
                .put("transfer_continues_in_background", true).put("explicit_stop_tested", true).put("permanent_file_survives_stop", true)
                .put("physical_devices", false).toString() + "\n") })
        } finally { continueSend.countDown(); thread?.join(20000); received?.let(::clear); context.stopService(Intent(context, NearbyService::class.java)); scenario.close(); source.delete() }
    }
}
