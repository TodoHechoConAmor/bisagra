package app.bisagra;

import android.app.Activity;
import android.content.Intent;
import android.os.Bundle;
import android.os.Process;

/** En otro proceso: cierra el del juego y vuelve a abrir la app. */
public class Renace extends Activity {
    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        int p = getIntent().getIntExtra("pid", 0);
        if (p > 0) Process.killProcess(p);
        startActivity(new Intent(this, Juego.class).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TASK));
        finish();
        Process.killProcess(Process.myPid());
    }
}
