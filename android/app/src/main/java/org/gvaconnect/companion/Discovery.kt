package org.gvaconnect.companion

import android.content.Context
import android.net.nsd.NsdManager
import android.net.nsd.NsdServiceInfo
import org.gvaconnect.glp.Endpoint
import java.net.InetAddress
import java.util.concurrent.atomic.AtomicBoolean

// The legacy resolution callback also works on API 29. A result is only an address hint.
@Suppress("DEPRECATION")
class Discovery(context: Context, private val found: (InetAddress, Int) -> Unit,
                private val failed: () -> Unit) : NsdManager.DiscoveryListener {
    private val nsd = context.getSystemService(NsdManager::class.java)
    private val searching = AtomicBoolean(false)
    private val pending = ArrayDeque<NsdServiceInfo>()
    private var resolving = false

    fun start() {
        if (!searching.compareAndSet(false, true)) return
        runCatching { requireNotNull(nsd).discoverServices("_gva-connect._tcp.", NsdManager.PROTOCOL_DNS_SD, this) }
            .onFailure { searching.set(false); failed() }
    }

    @Synchronized fun stop() {
        pending.clear()
        if (searching.getAndSet(false)) runCatching { nsd?.stopServiceDiscovery(this) }
    }

    @Synchronized override fun onServiceFound(info: NsdServiceInfo) {
        if (!searching.get() || pending.size >= 32 || info.serviceType.trim('.') != "_gva-connect._tcp") return
        pending.addLast(info)
        resolve()
    }

    @Synchronized private fun resolve() {
        if (resolving || pending.isEmpty() || !searching.get()) return
        resolving = true
        runCatching {
            requireNotNull(nsd).resolveService(pending.removeFirst(), object : NsdManager.ResolveListener {
                override fun onServiceResolved(info: NsdServiceInfo) {
                    info.host?.let {
                        if (searching.get() && !it.isLoopbackAddress && info.port in 1024..65535 &&
                            runCatching { Endpoint.onLink(it) }.getOrDefault(false)) found(it, info.port)
                    }
                    next()
                }
                override fun onResolveFailed(info: NsdServiceInfo, reason: Int) = next()
            })
        }.onFailure { next() }
    }

    @Synchronized private fun next() {
        resolving = false
        resolve()
    }

    override fun onStartDiscoveryFailed(type: String, reason: Int) { stop(); failed() }
    override fun onStopDiscoveryFailed(type: String, reason: Int) { searching.set(false) }
    override fun onDiscoveryStarted(type: String) = Unit
    override fun onDiscoveryStopped(type: String) = Unit
    override fun onServiceLost(info: NsdServiceInfo) = Unit
}
