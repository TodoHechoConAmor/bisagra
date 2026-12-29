package app.bisagra;

import android.app.AlertDialog;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.ContentValues;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageInstaller;
import android.graphics.Bitmap;
import android.graphics.drawable.BitmapDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.StatFs;
import android.provider.DocumentsContract;
import android.provider.MediaStore;
import android.provider.Settings;
import android.util.Log;
import android.view.WindowManager;
import android.widget.Toast;
import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.ByteBuffer;
import java.security.KeyFactory;
import java.security.MessageDigest;
import java.security.Signature;
import java.security.spec.X509EncodedKeySpec;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import javax.crypto.Cipher;
import javax.crypto.spec.IvParameterSpec;
import javax.crypto.spec.SecretKeySpec;

/** Lo que el juego (C++, android/sistema.cpp y ui.cpp) y la interfaz se dicen. */
final class Puente {
    interface Elegido { void con(Uri u); }
    static final Handler ui = new Handler(Looper.getMainLooper());
    private static final ExecutorService hilos = Executors.newCachedThreadPool();

    // ---- de Java al juego ----
    static native void inicia();
    static native void orden(String que, String dato);
    static native void dicho(int id, int valor, String texto);
    static native void vista(float[] r, int w, int h);
    static native void mando(int teclas, boolean lapiz, int x, int y);
    private static native void cabeza(int id, int estado);
    private static native boolean llega(int id, byte[] trozo, long total);
    private static native void fin(int id, int estado, byte[] cuerpo, String fecha);
    static void orden(String que) { orden(que, ""); }
    static void orden(String que, int n) { orden(que, Integer.toString(n)); }

    // ---- del juego a Java, en el hilo del juego ----
    private interface Con { void la(Juego j) throws Exception; }
    private static void en(Con c) {
        ui.post(() -> { Juego j = Juego.yo; if (j == null || j.paneles == null) return; try { c.la(j); } catch (Exception e) { Log.e("bisagra", "interfaz", e); } });
    }
    static void juego() { en(j -> { j.paneles.fuera(); j.mandos.setVisibility(android.view.View.VISIBLE); j.mandos.requestLayout(); }); }
    static void estado(String s) { en(j -> { org.json.JSONObject o = new org.json.JSONObject(s); j.mandos.estado(o); j.paneles.estado(o); }); }
    static void abre(String que) { en(j -> j.paneles.abre(que)); }
    static void inter_abre() { en(j -> { j.paneles.cambio.nuevo(); j.paneles.cambio(true); }); }
    static void inter_cierra() { en(j -> j.paneles.cambio(false)); }
    static void inter(String s) { en(j -> j.paneles.cambio.pinta(new org.json.JSONObject(s))); }
    static void inter_caja(String s) { en(j -> j.paneles.cambio.caja(new org.json.JSONObject(s))); }
    static void progreso(String s) { en(j -> { org.json.JSONObject o = new org.json.JSONObject(s); j.paneles.progreso(o.getInt("hecho"), o.getInt("quedan")); Trabajo.progreso(j, o.getInt("hecho")); }); }
    static void trabajo(String on) {
        en(j -> {
            boolean si = on.equals("1");
            if (si) {
                j.paneles.prepara();
                j.getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
                if (Build.VERSION.SDK_INT >= 33 && j.checkSelfPermission("android.permission.POST_NOTIFICATIONS") != 0 && !Ajustes.de(j).getBoolean("avisos", false)) {
                    Ajustes.de(j).edit().putBoolean("avisos", true).apply();
                    j.requestPermissions(new String[]{"android.permission.POST_NOTIFICATIONS"}, 78);
                }
            }
            Trabajo.pon(j, si);
        });
    }
    static String biblios() { return app().getApplicationInfo().nativeLibraryDir; }
    static String temporal() { return app().getCacheDir().getPath(); }
    static String nivel() { return Integer.toString(Build.VERSION.SDK_INT); }
    private static Context app() { return org.libsdl.app.SDLActivity.getContext().getApplicationContext(); }

    static void aviso(int id, String titulo, String texto, String[] botones, byte[] icono) {
        ui.post(() -> {
            Juego j = Juego.yo;
            if (j == null || j.isFinishing()) { dicho(id, -1, ""); return; }
            AlertDialog.Builder b = new AlertDialog.Builder(j).setTitle(titulo).setMessage(texto);
            if (icono != null) b.setIcon(new BitmapDrawable(j.getResources(), Bitmap.createScaledBitmap(icono(icono), 192, 192, false)));
            boolean[] ya = {false};
            b.setPositiveButton(botones[0], (d, n) -> { ya[0] = true; dicho(id, 0, ""); });
            if (botones.length > 1) b.setNegativeButton(botones[1], (d, n) -> { ya[0] = true; dicho(id, 1, ""); });
            b.setOnDismissListener(d -> { if (!ya[0]) dicho(id, -1, ""); });
            AlertDialog d = b.create();
            d.setCanceledOnTouchOutside(false);
            d.show();
        });
    }
    static Bitmap icono(byte[] rgba) {
        Bitmap b = Bitmap.createBitmap(32, 32, Bitmap.Config.ARGB_8888);
        int[] p = new int[1024];
        for (int i = 0; i < 1024; ++i) p[i] = (rgba[4 * i + 3] & 255) << 24 | (rgba[4 * i] & 255) << 16 | (rgba[4 * i + 1] & 255) << 8 | rgba[4 * i + 2] & 255;
        b.setPixels(p, 0, 32, 0, 0, 32, 32);
        return b;
    }
    static void renace() {
        Context c = app();
        c.startActivity(new Intent(c, Renace.class).putExtra("pid", android.os.Process.myPid()).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK));
    }

    // ---- archivos ----
    private static void copia(InputStream a, OutputStream b) throws IOException { byte[] t = new byte[1 << 18]; for (int n; (n = a.read(t)) > 0;) b.write(t, 0, n); }
    static void desempaqueta(int id, String a) {
        hilos.execute(() -> {
            File d = new File(a);
            try (ZipInputStream z = new ZipInputStream(app().getAssets().open("traductor.zip"))) {
                for (ZipEntry e; (e = z.getNextEntry()) != null;) {
                    File f = new File(d, e.getName());
                    if (!f.getCanonicalPath().startsWith(d.getCanonicalPath() + "/")) throw new IOException(e.getName());
                    if (e.isDirectory()) { f.mkdirs(); continue; }
                    f.getParentFile().mkdirs();
                    try (OutputStream o = new FileOutputStream(f)) { copia(z, o); }
                }
                new FileOutputStream(new File(d, "listo")).close();
                dicho(id, 0, "ok");
            } catch (Exception e) { Log.e("bisagra", "traductor", e); dicho(id, 0, "mal"); }
        });
    }
    private static Intent documento(String accion, String tipo) {   // (empieza en Descargas: «Recientes» suele estar vacío)
        return new Intent(accion).addCategory(Intent.CATEGORY_OPENABLE).setType(tipo)
            .putExtra(DocumentsContract.EXTRA_INITIAL_URI, DocumentsContract.buildDocumentUri("com.android.externalstorage.documents", "primary:Download"));
    }
    static void elige_partida(int id, String s) {
        ui.post(() -> { if (Juego.yo == null) { dicho(id, 0, ""); return; } Juego.yo.pide(documento(Intent.ACTION_OPEN_DOCUMENT, "*/*"), u -> hilos.execute(() -> {
            File f = new File(temporal(), "elegida.sav");
            if (u == null) { dicho(id, 0, ""); return; }
            try (InputStream i = app().getContentResolver().openInputStream(u); OutputStream o = new FileOutputStream(f)) {
                byte[] t = new byte[65536];
                int total = 0;
                for (int n; total <= 1 << 21 && (n = i.read(t)) > 0; total += n) o.write(t, 0, n);     // (más grande, no es una partida)
            } catch (Exception e) { Log.w("bisagra", "partida", e); f.delete(); }
            dicho(id, 0, f.getPath());
        })); });
    }
    static void exporta(int id, String de) {
        ui.post(() -> { if (Juego.yo == null) { dicho(id, 0, ""); return; } Juego.yo.pide(documento(Intent.ACTION_CREATE_DOCUMENT, "application/octet-stream").putExtra(Intent.EXTRA_TITLE, "Bisagra.sav"), u -> hilos.execute(() -> {
            if (u == null) { dicho(id, 0, ""); return; }
            try (InputStream i = new FileInputStream(de); OutputStream o = app().getContentResolver().openOutputStream(u, "wt")) { copia(i, o); }
            catch (Exception e) { Log.w("bisagra", "exporta", e); dicho(id, 0, "mal"); return; }
            dicho(id, 0, "ok");
        })); });
    }
    static void captura(String de) {
        hilos.execute(() -> {
            File f = new File(de);
            ContentValues v = new ContentValues();
            v.put(MediaStore.Images.Media.DISPLAY_NAME, "Bisagra " + f.getName());
            v.put(MediaStore.Images.Media.MIME_TYPE, "image/png");
            v.put(MediaStore.Images.Media.RELATIVE_PATH, "Pictures/Bisagra");
            String dice = "Captura guardada en Imágenes › Bisagra";
            try {
                Uri u = app().getContentResolver().insert(MediaStore.Images.Media.EXTERNAL_CONTENT_URI, v);
                try (InputStream i = new FileInputStream(f); OutputStream o = app().getContentResolver().openOutputStream(u)) { copia(i, o); }
            } catch (Exception e) { Log.w("bisagra", "captura", e); dice = "No se ha podido guardar la captura"; }
            f.delete();
            String t = dice;
            ui.post(() -> Toast.makeText(app(), t, Toast.LENGTH_SHORT).show());
        });
    }

    // ---- el juego de cada persona ----
    private static final long OCTETOS = 536870912;
    private static final String SHA1 = "26648dbdbb3cb40d551d75674ac6f9f60ab852c2";      // de esta ROM sale el código traducido: solo vale ella
    static void elige_juego(int id, String why) {
        en(j -> j.paneles.bienvenida(why, () -> j.pide(documento(Intent.ACTION_OPEN_DOCUMENT, "*/*"), u -> {
            if (u == null) { dicho(id, 0, why.isEmpty() ? " " : why); return; }
            j.paneles.copiando(0);
            hilos.execute(() -> { String r; try { r = guarda(u); } catch (Exception e) { Log.w("bisagra", "juego", e); r = "No se ha podido leer el archivo."; } dicho(id, 0, r); });
        }), () -> dicho(id, 0, "salir")));
    }
    /** Lo copia a la carpeta de la app mientras lo comprueba; nunca queda a medias con el nombre bueno. */
    private static String guarda(Uri u) throws Exception {
        File bueno = new File(app().getFilesDir(), "juego.nds"), parte = new File(app().getFilesDir(), "juego.nds.part");
        parte.delete();
        if (new StatFs(app().getFilesDir().getPath()).getAvailableBytes() < OCTETOS + (1 << 24)) return "Hacen falta unos 540 MB libres para guardar el juego.";
        try (InputStream crudo = new BufferedInputStream(app().getContentResolver().openInputStream(u), 1 << 18)) {
            InputStream i = crudo;
            crudo.mark(8);
            int a = crudo.read(), b = crudo.read();
            crudo.reset();
            if (a == 'P' && b == 'K') {                     // un .zip: el .nds que lleve dentro
                ZipInputStream z = new ZipInputStream(crudo);
                ZipEntry e;
                while ((e = z.getNextEntry()) != null && !e.getName().toLowerCase().endsWith(".nds")) {}
                if (e == null) return "Dentro de ese .zip no hay ningún archivo .nds.";
                i = z;
            }
            MessageDigest h = MessageDigest.getInstance("SHA-1");
            byte[] t = new byte[1 << 20];
            long total = 0;
            try (FileOutputStream o = new FileOutputStream(parte)) {
                for (;;) {
                    int n = 0;
                    while (n < t.length) { int k = i.read(t, n, t.length - n); if (k < 0) break; n += k; }
                    if (total == 0) {
                        if (n < 0x200 || (t[0x15C] & 255) != 0x56 || (t[0x15D] & 255) != 0xCF) return "Ese archivo no es un juego de Nintendo DS (.nds). Si está comprimido en .7z o .rar, descomprímelo antes.";
                        if (!new String(t, 12, 4, "ISO-8859-1").equals("IMWE")) return "Es un juego de Nintendo DS, pero no es Boundless Black 2.";
                    }
                    if (n == 0) break;
                    h.update(t, 0, n);
                    o.write(t, 0, n);
                    total += n;
                    if (total > OCTETOS) break;
                    int mil = (int)(total * 1000 / OCTETOS);
                    if ((total >> 20) % 8 == 0) en(j -> j.paneles.copiando(mil));
                }
                o.getFD().sync();
            } catch (IOException e) { return new StatFs(app().getFilesDir().getPath()).getAvailableBytes() < 1 << 24 ? "No queda espacio en el móvil: hacen falta unos 540 MB." : "No se ha podido leer el archivo entero. Si está en la nube, descárgalo antes."; }
            if (total != OCTETOS) return "Es Boundless Black 2, pero de otra versión o está incompleto.";
            StringBuilder s = new StringBuilder();
            for (byte x : h.digest()) s.append(String.format("%02x", x));
            if (!s.toString().equals(SHA1)) return "Es Boundless Black 2, pero de otra versión o está dañado. Hace falta la misma versión con la que se hizo esta aplicación.";
            return parte.renameTo(bueno) ? "ok" : "No se ha podido guardar el juego.";
        } finally { parte.delete(); }
    }

    // ---- la actualización ----
    static void instala(int id, String apk) {
        en(j -> {
            if (!j.getPackageManager().canRequestPackageInstalls()) {
                Toast.makeText(j, "Permite que Bisagra instale aplicaciones, y vuelve atrás", Toast.LENGTH_LONG).show();
                j.pide(new Intent(Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES, Uri.parse("package:" + j.getPackageName())), u -> {
                    if (j.getPackageManager().canRequestPackageInstalls()) instala(j, id, apk);
                    else dicho(id, 0, "Sin ese permiso no se puede actualizar desde aquí. También puedes descargar el .apk de la página del proyecto.");
                });
            } else instala(j, id, apk);
        });
    }
    private static void instala(Juego j, int id, String apk) {
        hilos.execute(() -> {
            try {
                PackageInstaller p = j.getPackageManager().getPackageInstaller();
                PackageInstaller.SessionParams q = new PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL);
                q.setAppPackageName(j.getPackageName());
                int n = p.createSession(q);
                try (PackageInstaller.Session s = p.openSession(n)) {
                    try (InputStream i = new FileInputStream(apk); OutputStream o = s.openWrite("bisagra", 0, new File(apk).length())) { copia(i, o); s.fsync(o); }
                    String accion = j.getPackageName() + ".INSTALADO";
                    BroadcastReceiver r = new BroadcastReceiver() {
                        @Override public void onReceive(Context c, Intent i) {
                            int st = i.getIntExtra(PackageInstaller.EXTRA_STATUS, -99);
                            if (st == PackageInstaller.STATUS_PENDING_USER_ACTION) { Intent k = i.getParcelableExtra(Intent.EXTRA_INTENT); if (k != null) j.startActivity(k); return; }
                            j.unregisterReceiver(this);
                            dicho(id, 0, st == PackageInstaller.STATUS_FAILURE_ABORTED ? "" : st == PackageInstaller.STATUS_FAILURE_CONFLICT || st == PackageInstaller.STATUS_FAILURE_INCOMPATIBLE
                                ? "Android no la acepta: no lleva la misma firma que la que tienes." : st == PackageInstaller.STATUS_FAILURE_STORAGE ? "No queda espacio en el móvil." : "Android no ha podido instalarla.");
                        }
                    };
                    IntentFilter f = new IntentFilter(accion);
                    if (Build.VERSION.SDK_INT >= 33) j.registerReceiver(r, f, Context.RECEIVER_NOT_EXPORTED); else j.registerReceiver(r, f);
                    int m = Build.VERSION.SDK_INT >= 31 ? PendingIntent.FLAG_MUTABLE : 0;
                    s.commit(PendingIntent.getBroadcast(j, n, new Intent(accion).setPackage(j.getPackageName()), m | PendingIntent.FLAG_UPDATE_CURRENT).getIntentSender());
                }
            } catch (Exception e) { Log.w("bisagra", "instala", e); dicho(id, 0, "No se ha podido instalar. ¿Queda espacio en el móvil?"); }
        });
    }

    // ---- red ----
    static void http(int id, String metodo, String url, byte[] cuerpo, String[] cab, int segundos, long tope, String archivo, boolean trozos) {
        hilos.execute(() -> {
            int st = 0;
            String fecha = "";
            ByteArrayOutputStream b = new ByteArrayOutputStream();
            HttpURLConnection c = null;
            try {
                c = (HttpURLConnection)new URL(url).openConnection();
                c.setConnectTimeout(15000);
                c.setReadTimeout(segundos * 1000);
                c.setUseCaches(false);
                c.setRequestMethod(metodo);
                c.setRequestProperty("User-Agent", "Bisagra/1");
                c.setRequestProperty("Accept-Encoding", "identity");
                for (int i = 0; i + 1 < cab.length; i += 2) c.setRequestProperty(cab[i], cab[i + 1]);
                if (cuerpo != null) { c.setDoOutput(true); c.setFixedLengthStreamingMode(cuerpo.length); try (OutputStream o = c.getOutputStream()) { o.write(cuerpo); } }
                int r = c.getResponseCode();
                fecha = Long.toString(c.getDate() / 1000);
                if (trozos) cabeza(id, r);
                long total = 0, dice = c.getContentLengthLong();
                boolean bien = true;
                if (r == 200) {
                    OutputStream o = b;
                    if (!archivo.isEmpty()) try { o = new FileOutputStream(archivo); } catch (IOException e) { fin(id, -1, null, fecha); return; }
                    byte[] t = new byte[65536];
                    try (InputStream i = c.getInputStream()) {
                        for (int n; (n = i.read(t)) > 0;) {
                            total += n;
                            if (!trozos) { if (total > tope) { bien = false; break; } try { o.write(t, 0, n); } catch (IOException e) { fin(id, -1, null, fecha); return; } }
                            if (!llega(id, trozos ? java.util.Arrays.copyOf(t, n) : null, total)) { bien = false; break; }
                        }
                    } finally { o.close(); }
                    if (!trozos && dice >= 0 && dice != total) bien = false;
                }
                if (bien) st = r;
            } catch (Exception e) { Log.i("bisagra", "red: " + e.getClass().getSimpleName()); st = 0; }
            finally { if (c != null) c.disconnect(); }
            fin(id, st, b.toByteArray(), fecha);
        });
    }

    // ---- cifrado ----
    static byte[] aes(byte[] k, byte[] iv, byte[] d) throws Exception {
        Cipher c = Cipher.getInstance("AES/CTR/NoPadding");
        c.init(Cipher.ENCRYPT_MODE, new SecretKeySpec(k, "AES"), new IvParameterSpec(iv));
        return c.doFinal(d);
    }
    private static final byte[] P256 = {0x30, 0x59, 0x30, 0x13, 0x06, 0x07, 0x2a, (byte)0x86, 0x48, (byte)0xce, 0x3d, 0x02, 0x01, 0x06, 0x08, 0x2a, (byte)0x86, 0x48, (byte)0xce, 0x3d, 0x03, 0x01, 0x07, 0x03, 0x42, 0x00};
    static boolean firma(byte[] clave, byte[] d, byte[] f) throws Exception {
        Signature s = Signature.getInstance("SHA256withECDSA");
        s.initVerify(KeyFactory.getInstance("EC").generatePublic(new X509EncodedKeySpec(ByteBuffer.allocate(P256.length + clave.length).put(P256).put(clave).array())));
        s.update(d);
        return s.verify(f);
    }
}
