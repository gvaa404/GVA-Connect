package org.gvaconnect.companion

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.IBinder
import java.lang.ref.WeakReference

/** Keep an explicitly connected device session runnable while the phone is locked.
 * No stored credentials, automatic restart or automatic reconnect. Main thread only.
 */
class ConnectionService : Service() {
    companion object {
        private const val CHANNEL = "device-session"
        private const val STOP = "org.gvaconnect.companion.DISCONNECT"
        private var owner = WeakReference<ConnectModel>(null)
        private var generation = 0

        fun start(context: Context, model: ConnectModel) {
            owner = WeakReference(model)
            generation++
            try {
                context.startForegroundService(Intent(context, ConnectionService::class.java))
            } catch (e: RuntimeException) {
                owner.clear()
                model.serviceUnavailable()
            }
        }

        fun stop(context: Context, model: ConnectModel) {
            if (owner.get() !== model) return
            owner.clear()
            context.stopService(Intent(context, ConnectionService::class.java))
        }
    }

    private var serving = -1

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        val model = owner.get()
        if (model == null) {
            stopSelf(startId)
            return START_NOT_STICKY
        }
        if (intent?.action == STOP && intent.getIntExtra("generation", -1) == generation) {
            model.disconnect()
            return START_NOT_STICKY
        }
        serving = generation
        try {
            val manager = requireNotNull(getSystemService(NotificationManager::class.java))
            manager.createNotificationChannel(NotificationChannel(
                CHANNEL, "Connected desktop", NotificationManager.IMPORTANCE_LOW))
            val open = PendingIntent.getActivity(this, 0,
                Intent(this, MainActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),
                PendingIntent.FLAG_IMMUTABLE)
            val stop = PendingIntent.getService(this, generation, Intent(this, ConnectionService::class.java)
                .setAction(STOP).putExtra("generation", generation), PendingIntent.FLAG_IMMUTABLE)
            val notification = Notification.Builder(this, CHANNEL)
                .setSmallIcon(R.drawable.ic_connection)
                .setContentTitle("GVA CONNECT is connected")
                .setContentText("Tap to manage sharing and playback")
                .setContentIntent(open)
                .setOngoing(true)
                .setOnlyAlertOnce(true)
                .setVisibility(Notification.VISIBILITY_PRIVATE)
                .addAction(Notification.Action.Builder(null, "Disconnect", stop).build())
                .build()
            startForeground(1, notification, ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        } catch (e: RuntimeException) {
            owner.clear()
            model.serviceUnavailable()
            stopSelf(startId)
        }
        return START_NOT_STICKY
    }

    override fun onDestroy() {
        if (serving == generation) {
            val model = owner.get()
            owner.clear()
            model?.disconnect("Device service stopped. Reconnect to continue.")
        }
        super.onDestroy()
    }
}
