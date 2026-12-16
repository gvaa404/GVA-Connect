package org.gvaconnect.companion

import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import org.gvaconnect.glp.Session
import java.math.BigInteger
import java.net.Socket
import java.security.KeyPairGenerator
import java.security.KeyStore
import java.security.MessageDigest
import java.security.Principal
import java.security.PrivateKey
import java.security.SecureRandom
import java.security.cert.X509Certificate
import java.security.spec.ECGenParameterSpec
import java.util.Date
import javax.net.ssl.SSLEngine
import javax.net.ssl.X509ExtendedKeyManager
import javax.security.auth.x500.X500Principal

private const val ALIAS = "gva-connect-client-1"

class Identity private constructor(
    private val privateKey: PrivateKey,
    private val leaf: X509Certificate
) : X509ExtendedKeyManager() {
    val fingerprint: String = Session.hex(MessageDigest.getInstance("SHA-256").digest(leaf.encoded))

    override fun getCertificateChain(alias: String?) = if (alias == ALIAS) arrayOf(leaf) else null
    override fun getPrivateKey(alias: String?) = if (alias == ALIAS) privateKey else null
    override fun getClientAliases(type: String?, issuers: Array<out Principal>?) =
        if (type == "EC") arrayOf(ALIAS) else null
    override fun chooseClientAlias(types: Array<out String>?, issuers: Array<out Principal>?, socket: Socket?) =
        ALIAS.takeIf { types?.contains("EC") == true }
    override fun chooseEngineClientAlias(types: Array<out String>?, issuers: Array<out Principal>?, engine: SSLEngine?) =
        chooseClientAlias(types, issuers, null)
    override fun getServerAliases(type: String?, issuers: Array<out Principal>?): Array<String>? = null
    override fun chooseServerAlias(type: String?, issuers: Array<out Principal>?, socket: Socket?): String? = null

    companion object {
        fun load(): Identity {
            val keys = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
            if (!keys.containsAlias(ALIAS)) {
                val now = System.currentTimeMillis()
                val params = KeyGenParameterSpec.Builder(
                    ALIAS, KeyProperties.PURPOSE_SIGN or KeyProperties.PURPOSE_VERIFY
                )
                    .setAlgorithmParameterSpec(ECGenParameterSpec("secp256r1"))
                    .setDigests(KeyProperties.DIGEST_SHA256, KeyProperties.DIGEST_NONE)
                    .setCertificateSubject(X500Principal("CN=gva-connect.local"))
                    .setCertificateSerialNumber(BigInteger(120, SecureRandom()).setBit(0))
                    .setCertificateNotBefore(Date(now - 300_000L))
                    .setCertificateNotAfter(Date(now + 5L * 365 * 86_400_000))
                    .build()
                KeyPairGenerator.getInstance("EC", "AndroidKeyStore").apply {
                    initialize(params)
                    generateKeyPair()
                }
            }
            val certificate = keys.getCertificate(ALIAS) as X509Certificate
            certificate.checkValidity()
            certificate.verify(certificate.publicKey)
            return Identity(keys.getKey(ALIAS, null) as PrivateKey, certificate)
        }
    }
}
