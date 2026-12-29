package app.bisagra;

import android.app.Activity;
import android.content.Intent;
import android.content.pm.ActivityInfo;
import android.content.pm.ApplicationInfo;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.InputDevice;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowManager;
import android.widget.RelativeLayout;
import org.libsdl.app.SDLActivity;

/** La única pantalla de la app: el juego (la superficie de SDL), encima los mandos táctiles, y encima los menús. */
public class Juego extends SDLActivity {
    static Juego yo;
    Mandos mandos;
    Paneles paneles;
    private Puente.Elegido elegido;

    private String prueba(String k) {                       // pruebas, solo si la app se compiló para depurar
        return (getApplicationInfo().flags & ApplicationInfo.FLAG_DEBUGGABLE) != 0 ? getIntent().getStringExtra(k) : null;
    }
    @Override protected String[] getLibraries() { return new String[]{"c++_shared", "main"}; }
    @Override protected String[] getArguments() { String a = prueba("args"); return a != null ? a.split(" ") : new String[0]; }
    @Override protected void onCreate(Bundle b) {
        yo = this;
        String e = prueba("env");
        if (e != null) for (String x : e.split(";")) try { android.system.Os.setenv(x.substring(0, x.indexOf('=')), x.substring(x.indexOf('=') + 1), true); } catch (Exception q) {}
        if (Build.VERSION.SDK_INT >= 28) {
            WindowManager.LayoutParams p = getWindow().getAttributes();
            p.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            getWindow().setAttributes(p);
        }
        super.onCreate(b);
        if (mBrokenLibraries || mLayout == null) return;
        Puente.inicia();
        RelativeLayout.LayoutParams todo = new RelativeLayout.LayoutParams(-1, -1);
        mandos = new Mandos(this);
        mandos.setVisibility(View.GONE);
        mLayout.addView(mandos, todo);
        paneles = new Paneles(this);
        mLayout.addView(paneles, new RelativeLayout.LayoutParams(-1, -1));
        setOrientationBis(0, 0, true, "");
    }
    @Override protected void onDestroy() { super.onDestroy(); if (yo == this) yo = null; }

    /** La orientación la decide el ajuste, no SDL. */
    @Override public void setOrientationBis(int w, int h, boolean resizable, String hint) {
        int o = Ajustes.de(this).getInt("orientacion", 0);
        setRequestedOrientation(o == 1 ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_PORTRAIT : o == 2 ? ActivityInfo.SCREEN_ORIENTATION_SENSOR_LANDSCAPE : ActivityInfo.SCREEN_ORIENTATION_FULL_USER);
    }

    private boolean deMando(int src) { return (src & InputDevice.SOURCE_GAMEPAD) == InputDevice.SOURCE_GAMEPAD || (src & InputDevice.SOURCE_JOYSTICK) == InputDevice.SOURCE_JOYSTICK; }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        if (e.getKeyCode() == KeyEvent.KEYCODE_BACK && !deMando(e.getSource())) {
            if (e.getAction() == KeyEvent.ACTION_UP && !e.isCanceled() && paneles != null) paneles.atras();
            return true;
        }
        if (paneles != null && paneles.esperaBoton() && deMando(e.getSource())) return mSurface.dispatchKeyEvent(e);     // es el botón que se está asignando
        return super.dispatchKeyEvent(e);
    }
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if (paneles != null && paneles.esperaBoton() && deMando(e.getSource())) return mSurface.dispatchGenericMotionEvent(e);
        return super.dispatchGenericMotionEvent(e);
    }

    // ---- elegir archivos y permisos: el que lo pide espera su respuesta ----
    void pide(Intent i, Puente.Elegido e) {
        elegido = e;
        try { startActivityForResult(i, 77); } catch (Exception x) { elegido = null; e.con(null); }
    }
    @Override protected void onActivityResult(int que, int res, Intent d) {
        if (que != 77) { super.onActivityResult(que, res, d); return; }
        Puente.Elegido e = elegido;
        elegido = null;
        Uri u = res == Activity.RESULT_OK && d != null ? d.getData() : null;
        if (e != null) e.con(u);
    }
}
