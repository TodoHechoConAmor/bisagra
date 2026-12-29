package app.bisagra;

import android.content.Context;
import android.content.SharedPreferences;

/** Los ajustes que solo existen en el móvil (los demás los guarda el juego, en ajustes.txt). */
final class Ajustes {
    static SharedPreferences de(Context c) { return c.getSharedPreferences("movil", 0); }
}
