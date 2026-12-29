package app.bisagra;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.IBinder;
import android.os.PowerManager;

/** Mantiene viva la app mientras se prepara el juego, aunque se cambie a otra o se apague la pantalla. */
public class Trabajo extends Service {
    private static final String CANAL = "preparar";
    private static int dicho = -1;
    private PowerManager.WakeLock despierto;

    static void pon(Context c, boolean on) {
        Intent i = new Intent(c, Trabajo.class);
        dicho = -1;
        try { if (on) c.startForegroundService(i); else c.stopService(i); } catch (Exception e) { android.util.Log.w("bisagra", "servicio", e); }
    }
    private static Notification nota(Context c, int mil) {
        return new Notification.Builder(c, CANAL).setSmallIcon(R.drawable.nota).setContentTitle("Preparando el juego").setProgress(1000, mil, mil == 0)
            .setContentText("Solo se hace la primera vez.").setOngoing(true).setOnlyAlertOnce(true)
            .setContentIntent(PendingIntent.getActivity(c, 0, new Intent(c, Juego.class).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP), PendingIntent.FLAG_IMMUTABLE)).build();
    }
    static void progreso(Context c, int mil) {
        if (mil / 10 == dicho) return;
        dicho = mil / 10;
        c.getSystemService(NotificationManager.class).notify(1, nota(c, mil));
    }
    @Override public int onStartCommand(Intent i, int f, int id) {
        getSystemService(NotificationManager.class).createNotificationChannel(new NotificationChannel(CANAL, "Preparación del juego", NotificationManager.IMPORTANCE_LOW));
        try {
            startForeground(1, nota(this, 0), ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
        } catch (Exception e) { stopSelf(); return START_NOT_STICKY; }
        if (despierto == null) {
            despierto = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "bisagra:preparar");
            despierto.acquire(3 * 3600 * 1000L);
        }
        return START_NOT_STICKY;
    }
    public void onTimeout(int id, int tipo) { stopSelf(); }  // (Android 15: seis horas al día)
    @Override public void onDestroy() { if (despierto != null && despierto.isHeld()) despierto.release(); despierto = null; super.onDestroy(); }
    @Override public IBinder onBind(Intent i) { return null; }
}
