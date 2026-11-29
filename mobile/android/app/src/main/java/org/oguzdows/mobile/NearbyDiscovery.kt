package org.oguzdows.mobile

import android.content.Context
import android.net.wifi.WifiManager
import android.os.SystemClock
import org.json.JSONObject
import java.net.DatagramPacket
import java.net.Inet4Address
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.MulticastSocket
import java.net.NetworkInterface
import java.net.SocketTimeoutException

/** LAN-only UDP multicast + directed broadcast. No scanning, WAN resolver or secret beacon. */
class NearbyDiscovery(context: Context, @Volatile var device: NearbyIdentity, private val port: Int, private val pin: String,
                      private val discoveryPort: Int = NearbyRules.PORT) : AutoCloseable {
    private val wifi = context.applicationContext.getSystemService(WifiManager::class.java)
    private var multicastLock: WifiManager.MulticastLock? = null
    private var socket: MulticastSocket? = null
    private var thread: Thread? = null
    private val guard = Any()
    private val peers = linkedMapOf<String, NearbyPeer>()
    @Volatile private var closed = false
    @Volatile var message: String = ""; private set
    private val group = InetAddress.getByName(NearbyRules.GROUP)
    private fun interfaces() = try { NetworkInterface.getNetworkInterfaces().toList().filter { it.isUp && !it.isLoopback }.take(16) } catch (_: Exception) { emptyList() }
    fun start(): NearbyDiscovery {
        try {
            multicastLock = wifi?.createMulticastLock("oguzkopru-visible")?.apply { setReferenceCounted(false); acquire() }
            val opened = MulticastSocket(null)
            socket = opened
            opened.apply {
                reuseAddress = true; broadcast = true; timeToLive = 1; soTimeout = 500
                bind(InetSocketAddress("0.0.0.0", discoveryPort))
                var joined = false
                for (iface in interfaces()) {
                    try { joinGroup(InetSocketAddress(group, discoveryPort), iface); joined = true } catch (_: Exception) { }
                }
                if (!joined) {
                    @Suppress("DEPRECATION")
                    try { joinGroup(group) } catch (_: Exception) { message = "Çoklu yayın engelli; yerel yayın deneniyor." }
                }
            }
            thread = Thread(::listen, "oguzkopru-nearby").apply { isDaemon = true; start() }
            return this
        } catch (error: Exception) { close(); throw error }
    }
    private fun packet(event: String) = JSONObject().put("service", "oguzkopru").put("protocol", 2).put("kind", event)
        .put("device", device.json()).put("port", port).put("pin", pin).toString().toByteArray(Charsets.UTF_8).also { require(it.size <= NearbyRules.MAX_BEACON) }
    fun announce(event: String = "hello", destination: InetAddress? = null) {
        val s = socket ?: return
        val data = packet(event)
        synchronized(s) {
            fun send(address: InetAddress) { try { s.send(DatagramPacket(data, data.size, address, discoveryPort)) } catch (_: Exception) { } }
            if (destination != null) { send(destination); return }
            send(group)
            for (iface in interfaces()) {
                try { s.networkInterface = iface; send(group) } catch (_: Exception) { }
                iface.interfaceAddresses.mapNotNull { it.broadcast }.filterIsInstance<Inet4Address>().forEach(::send)
            }
        }
    }
    private fun expire() {
        val now = SystemClock.elapsedRealtime()
        peers.entries.removeAll { now - it.value.seen > NearbyRules.STALE }
    }
    fun snapshot(): List<NearbyPeer> = synchronized(guard) { expire(); peers.values.sortedWith(compareBy({ it.device.name.lowercase(java.util.Locale.ROOT) }, { it.device.id })) }
    /** Also used by actual emulator protocol tests; source is the received datagram's numeric IP. */
    fun ingest(raw: ByteArray, source: String): Boolean {
        require(BridgeRules.localAddress(source))
        val value = NearbyRules.decode(raw, NearbyRules.MAX_BEACON)
        NearbyRules.keys(value, setOf("service", "protocol", "kind", "device", "port", "pin"))
        require(value.getString("service") == "oguzkopru" && NearbyRules.integer(value, "protocol") == 2L)
        val event = value.getString("kind"); require(event in setOf("hello", "bye"))
        val remote = NearbyIdentity.parse(value.getJSONObject("device")); val remotePort = NearbyRules.integer(value, "port")
        val remotePin = value.getString("pin"); require(remotePort in 1024..65535 && BridgeRules.hash(remotePin))
        if (remote.id == device.id) return false
        return synchronized(guard) {
            expire(); val old = peers[remote.id]
            if (event == "bye") {
                if (old?.host == source && old.pin == remotePin) peers.remove(remote.id)
                false
            } else if (old != null && (old.host != source || old.pin != remotePin)) false
            else if (old == null && peers.size >= 64) false
            else { peers[remote.id] = NearbyPeer(remote, source, remotePort.toInt(), remotePin, SystemClock.elapsedRealtime()); old == null }
        }
    }
    private fun listen() {
        var nextHello = 0L; val received = ArrayDeque<Long>()
        while (!closed) {
            val now = SystemClock.elapsedRealtime()
            if (now >= nextHello) { announce(); nextHello = now + 3000 }
            try {
                val bytes = ByteArray(NearbyRules.MAX_BEACON + 1); val packet = DatagramPacket(bytes, bytes.size)
                socket?.receive(packet) ?: break
                val at = SystemClock.elapsedRealtime()
                while (received.isNotEmpty() && at - received.first() > 1000) received.removeFirst()
                if (received.size >= 50) continue
                received.addLast(at)
                if (ingest(bytes.copyOf(packet.length), packet.address.hostAddress ?: "")) announce(destination = packet.address)
            } catch (_: SocketTimeoutException) { synchronized(guard) { expire() } }
            catch (_: java.io.IOException) { if (!closed) message = "Yerel keşif bağlantısı kesildi. Görünürlüğü yeniden aç."; break }
            catch (_: Exception) { /* Reject bounded malformed or incompatible beacons without logging their contents. */ }
        }
    }
    override fun close() {
        if (closed) return
        announce("bye"); closed = true; socket?.close(); socket = null
        if (Thread.currentThread() !== thread) thread?.join(2000)
        synchronized(guard) { peers.clear() }
        try { if (multicastLock?.isHeld == true) multicastLock?.release() } catch (_: Exception) { }
    }
}
