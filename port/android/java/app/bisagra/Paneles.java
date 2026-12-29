package app.bisagra;

import android.content.Context;
import android.content.res.ColorStateList;
import android.graphics.Rect;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.graphics.drawable.RippleDrawable;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowInsets;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;
import org.json.JSONArray;
import org.json.JSONObject;

/** Los menús y todo lo que tapa el juego: bienvenida, preparación, ajustes, actualizaciones e intercambio. */
final class Paneles extends FrameLayout {
    static final int FONDO = 0xFF151B2C, CAJA = 0xFF222B45, TEXTO = 0xFFEEF2FA, GRIS = 0xFFA9B4CC, AMBAR = 0xFFFFB03A, OSCURO = 0xFF1C243A, AZUL = 0xFF8CBDF2;
    private final Juego j;
    final float dp = getResources().getDisplayMetrics().density;
    final Cambio cambio;
    private JSONObject est = new JSONObject();
    private String cual = "";                       // el panel abierto
    private boolean tapa;                           // delante del juego antes de que empiece: no se cierra con «atrás»
    private ProgressBar barra;
    private TextView queda;
    private Runnable salir;

    Paneles(Juego j) {
        super(j);
        this.j = j;
        cambio = new Cambio(this);
        setClickable(true);                         // (lo de debajo no recibe toques)
        setBackgroundColor(FONDO);
        espera("Bisagra");
    }
    int px(double v) { return (int)Math.round(v * dp); }

    // ---- piezas ----
    TextView texto(String s, float sp, int color, boolean negrita) {
        TextView t = new TextView(getContext());
        t.setText(s); t.setTextSize(sp); t.setTextColor(color); t.setLineSpacing(0, 1.15f);
        if (negrita) t.setTypeface(Typeface.create("sans-serif-medium", 0));
        return t;
    }
    GradientDrawable forma(int color, float r) { GradientDrawable g = new GradientDrawable(); g.setColor(color); g.setCornerRadius(r * dp); return g; }
    TextView boton(String s, boolean fuerte, Runnable r) {
        TextView t = texto(s, 16, fuerte ? OSCURO : TEXTO, true);
        t.setGravity(Gravity.CENTER);
        t.setMinHeight(px(48)); t.setPadding(px(20), px(10), px(20), px(10));
        t.setBackground(new RippleDrawable(ColorStateList.valueOf(0x40FFFFFF), forma(fuerte ? AMBAR : CAJA, 12), null));
        t.setFocusable(true);
        t.setOnClickListener(v -> r.run());
        return t;
    }
    static void activa(View v, boolean on) { v.setEnabled(on); v.setAlpha(on ? 1 : 0.38f); }
    LinearLayout columna() { LinearLayout l = new LinearLayout(getContext()); l.setOrientation(LinearLayout.VERTICAL); return l; }
    LinearLayout.LayoutParams lp(int w, int h, float peso, int arriba) { LinearLayout.LayoutParams p = new LinearLayout.LayoutParams(w, h, peso); p.topMargin = px(arriba); return p; }
    private LinearLayout fila(String t, String sub) {
        LinearLayout f = new LinearLayout(getContext());
        f.setGravity(Gravity.CENTER_VERTICAL);
        f.setMinimumHeight(px(56)); f.setPadding(px(16), px(8), px(16), px(8));
        LinearLayout c = columna();
        c.addView(texto(t, 16, TEXTO, false));
        if (sub != null && !sub.isEmpty()) c.addView(texto(sub, 13, GRIS, false));
        f.addView(c, new LinearLayout.LayoutParams(0, -2, 1));
        return f;
    }
    private View toca(LinearLayout f, Runnable r) {
        f.setBackground(new RippleDrawable(ColorStateList.valueOf(0x30FFFFFF), null, forma(0xFFFFFFFF, 14)));
        f.setFocusable(true);
        f.setOnClickListener(v -> r.run());
        return f;
    }
    private View entra(String t, String sub, Runnable r) { LinearLayout f = fila(t, sub); f.addView(texto("›", 22, GRIS, false)); return toca(f, r); }
    private View interruptor(String t, String sub, boolean on, java.util.function.Consumer<Boolean> r) {
        LinearLayout f = fila(t, sub);
        Switch s = new Switch(getContext());
        s.setChecked(on);
        int[][] st = {{android.R.attr.state_checked}, {}};
        s.setThumbTintList(new ColorStateList(st, new int[]{AMBAR, GRIS})); s.setTrackTintList(new ColorStateList(st, new int[]{0x80FFB03A, 0x60A9B4CC}));
        s.setClickable(false); s.setFocusable(false);
        f.addView(s);
        return toca(f, () -> { s.toggle(); r.accept(s.isChecked()); });
    }
    private View deslizador(String t, int v, int min, int max, String unidad, java.util.function.IntConsumer r) {
        LinearLayout c = columna();
        c.setPadding(px(16), px(10), px(16), px(10));
        LinearLayout f = new LinearLayout(getContext());
        TextView n = texto(v + unidad, 15, GRIS, false);
        f.addView(texto(t, 16, TEXTO, false), new LinearLayout.LayoutParams(0, -2, 1)); f.addView(n);
        c.addView(f);
        SeekBar s = new SeekBar(getContext());
        s.setMax((max - min) / 5); s.setProgress((v - min) / 5);
        s.setProgressTintList(ColorStateList.valueOf(AMBAR)); s.setThumbTintList(ColorStateList.valueOf(AMBAR));
        s.setContentDescription(t);
        s.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override public void onProgressChanged(SeekBar b, int p, boolean yo) { n.setText(min + p * 5 + unidad); if (yo) r.accept(min + p * 5); }
            @Override public void onStartTrackingTouch(SeekBar b) {}
            @Override public void onStopTrackingTouch(SeekBar b) {}
        });
        c.addView(s, lp(-1, -2, 0, 6));
        return c;
    }
    private View eleccion(String t, String[] op, int v, java.util.function.IntConsumer r) {
        LinearLayout f = fila(t, op[Math.max(0, Math.min(v, op.length - 1))]);
        f.addView(texto("›", 22, GRIS, false));
        return toca(f, () -> new android.app.AlertDialog.Builder(j).setTitle(t).setSingleChoiceItems(op, v, (d, n) -> { d.dismiss(); r.accept(n); }).show());
    }
    private void grupo(LinearLayout en, String t, View... v) {
        if (t != null) { TextView h = texto(t, 13, AZUL, true); h.setPadding(px(16), 0, 0, 0); en.addView(h, lp(-1, -2, 0, 20)); }
        LinearLayout c = columna();
        c.setBackground(forma(CAJA, 14));
        for (View x : v) if (x != null) c.addView(x);
        en.addView(c, lp(-1, -2, 0, t == null ? 14 : 8));
    }
    /** Pone un panel: una columna centrada que se desliza, con su título. */
    private LinearLayout pon(String id, String titulo, boolean tapa) {
        View vieja = getChildCount() > 0 && cual.equals(id) ? getChildAt(0) : null;
        final int y = vieja instanceof ScrollView ? vieja.getScrollY() : 0;
        cual = id; this.tapa = tapa;
        removeAllViews();
        setVisibility(VISIBLE);
        ScrollView s = new ScrollView(getContext());
        s.setFillViewport(true); s.setClipToPadding(false);
        LinearLayout fuera = columna(), c = columna();
        fuera.setGravity(Gravity.CENTER_HORIZONTAL | (tapa ? Gravity.CENTER_VERTICAL : Gravity.TOP));
        int ancho = getResources().getDisplayMetrics().widthPixels - margen.left - margen.right - px(32);
        fuera.addView(c, new LinearLayout.LayoutParams(Math.min(ancho, px(560)), -2));
        s.addView(fuera);
        addView(s, new LayoutParams(-1, -1));
        if (!tapa) {
            LinearLayout h = new LinearLayout(getContext());
            h.setGravity(Gravity.CENTER_VERTICAL);
            TextView v = texto(id.equals("menu") ? "✕" : "‹", id.equals("menu") ? 20 : 28, TEXTO, false);
            v.setGravity(Gravity.CENTER); v.setFocusable(true); v.setContentDescription(id.equals("menu") ? "Volver al juego" : "Atrás");
            v.setBackground(new RippleDrawable(ColorStateList.valueOf(0x40FFFFFF), null, forma(-1, 24)));
            v.setOnClickListener(x -> atras());
            h.addView(v, new LinearLayout.LayoutParams(px(48), px(48)));
            TextView t = texto(titulo, 22, TEXTO, true);
            t.setPadding(px(8), 0, 0, 0);
            h.addView(t);
            c.addView(h, lp(-1, -2, 0, 4));
        }
        encaja();
        if (y > 0) s.post(() -> s.scrollTo(0, y));
        return c;
    }
    private Rect margen = new Rect();
    private void encaja() { if (getChildCount() > 0) getChildAt(0).setPadding(margen.left + px(16), margen.top + px(8), margen.right + px(16), margen.bottom + px(24)); }
    @Override public WindowInsets onApplyWindowInsets(WindowInsets w) {
        margen = new Rect(w.getSystemWindowInsetLeft(), w.getSystemWindowInsetTop(), w.getSystemWindowInsetRight(), w.getSystemWindowInsetBottom());
        if (w.getDisplayCutout() != null) margen.set(Math.max(margen.left, w.getDisplayCutout().getSafeInsetLeft()), Math.max(margen.top, w.getDisplayCutout().getSafeInsetTop()), Math.max(margen.right, w.getDisplayCutout().getSafeInsetRight()), Math.max(margen.bottom, w.getDisplayCutout().getSafeInsetBottom()));
        encaja();
        return w;
    }
    @Override protected void onConfigurationChanged(android.content.res.Configuration c) { super.onConfigurationChanged(c); post(() -> { if (!tapa && getVisibility() == VISIBLE) { if (cual.equals("cambio")) cambio.gira(); else abre(cual); } }); }

    // ---- antes del juego ----
    private void espera(String t) { LinearLayout c = pon("espera", "", true); TextView x = texto(t, 26, TEXTO, true); x.setGravity(Gravity.CENTER); c.addView(x); salir = null; }
    void bienvenida(String why, Runnable elige, Runnable sal) {
        boolean mal = !why.trim().isEmpty();
        LinearLayout c = pon("bienvenida", "", true);
        salir = sal;
        c.addView(texto(mal ? "Ese archivo no sirve" : "Elige tu Boundless Black 2", 26, TEXTO, true));
        c.addView(texto(mal ? why : "Bisagra no incluye el juego. Elige tu archivo .nds de Pokémon Boundless Black 2 (o el .zip que lo lleve). Se guarda una copia y no hay que volver a elegirlo, tampoco al actualizar.", 16, GRIS, false), lp(-1, -2, 0, 12));
        if (!mal) c.addView(texto("Después se prepara para este móvil, una sola vez. Ten a mano el cargador: tarda un buen rato y hacen falta unos 1,6 GB libres. Al acabar, la app ocupa unos 900 MB en total.", 16, GRIS, false), lp(-1, -2, 0, 12));
        c.addView(boton("Elegir archivo…", true, elige), lp(-1, -2, 0, 28));
        c.addView(boton("Salir", false, sal), lp(-1, -2, 0, 12));
    }
    private void marcha(String id, String t, String x, int mil) {
        if (!cual.equals(id)) {
            LinearLayout c = pon(id, "", true);
            c.addView(texto(t, 26, TEXTO, true));
            barra = new ProgressBar(getContext(), null, android.R.attr.progressBarStyleHorizontal);
            barra.setMax(1000); barra.setProgressTintList(ColorStateList.valueOf(AMBAR));
            c.addView(barra, lp(-1, px(20), 0, 20));
            queda = texto("", 16, GRIS, false);
            c.addView(queda, lp(-1, -2, 0, 12));
        }
        barra.setProgress(mil);
        queda.setText(x);
    }
    void copiando(int mil) { marcha("copia", "Guardando el juego…", "Se comprueba a la vez que es el bueno.", mil); salir = null; }
    void prepara() {
        cual = "";
        progreso(0, -1);
        LinearLayout c = (LinearLayout)barra.getParent();
        salir = () -> { Puente.orden("salir_preparar"); };
        c.addView(texto("Puedes usar otras aplicaciones o apagar la pantalla mientras tanto. Mejor con el cargador puesto.", 14, GRIS, false), lp(-1, -2, 0, 16));
        c.addView(boton("Salir y seguir luego", false, salir), lp(-1, -2, 0, 28));
    }
    void progreso(int mil, int s) {
        marcha("prepara", "Preparando el juego…", s < 0 ? "Solo se hace la primera vez." : s < 50 ? "Queda menos de un minuto." : "Quedan unos " + (s + 40) / 60 + " min.", mil);
    }

    // ---- con el juego ----
    void fuera() { cual = ""; tapa = false; removeAllViews(); setVisibility(GONE); }
    private void cierra() { fuera(); Puente.orden("panel", 0); j.mandos.coloca(); }
    void atras() {
        if (cual.equals("cambio")) { Puente.orden("inter_cierra"); return; }
        if (tapa) { if (salir != null) salir.run(); return; }
        switch (cual) {
        case "": abre("menu"); break;
        case "menu": cierra(); break;
        case "botones": Puente.orden("boton", -1); abre("ajustes"); break;
        default: abre("menu");
        }
    }
    boolean esperaBoton() { return cual.equals("botones") && est.optInt("espera", -1) >= 0; }
    void estado(JSONObject o) { est = o; if (cual.equals("botones") || cual.equals("actualizar") || cual.equals("copias")) abre(cual); }
    void cambio(boolean si) {
        if (!si) { if (cual.equals("cambio")) { fuera(); Puente.orden("panel", 0); } return; }
        pon("cambio", "Intercambiar Pokémon", false);
        cambio.monta((LinearLayout)((LinearLayout)((ScrollView)getChildAt(0)).getChildAt(0)).getChildAt(0));
    }
    private void haz(String que) { cierra(); Puente.orden(que); }
    void abre(String que) {
        if (tapa || cual.equals("cambio") && !que.equals("cambio")) return;
        if (cual.isEmpty()) Puente.orden("panel", 1);
        JSONObject act = est.optJSONObject("act");
        if (act == null) act = new JSONObject();
        final android.content.SharedPreferences aj = Ajustes.de(j);
        LinearLayout c;
        switch (que) {
        case "menu":
            c = pon(que, "Bisagra", false);
            grupo(c, null, entra("Intercambiar Pokémon", "Con otra persona, por internet", () -> haz("intercambio")));
            grupo(c, null, interruptor("Avance rápido", null, est.optBoolean("rapido"), v -> Puente.orden("rapido", v ? 1 : 0)),
                interruptor("Silenciar", null, est.optBoolean("mudo"), v -> Puente.orden("mudo", v ? 1 : 0)),
                entra("Capturar pantalla", null, () -> haz("foto")));
            grupo(c, "Partida", entra("Importar partida…", "Un archivo .sav de Bisagra, de otro móvil o de un ordenador", () -> Puente.orden("importa")), entra("Exportar partida…", null, () -> Puente.orden("exporta")),
                entra("Copias de seguridad", null, () -> abre("copias")), entra("Reiniciar el juego", null, () -> Puente.orden("reinicia")));
            grupo(c, null, entra("Ajustes", null, () -> abre("ajustes")), entra("Actualizaciones", act.optInt("estado") == 4 ? "Hay una versión nueva" : null, () -> abre("actualizar")),
                entra("Acerca de Bisagra", null, () -> abre("acerca")), entra("Salir", null, () -> haz("cierra")));
            break;
        case "ajustes":
            c = pon(que, "Ajustes", false);
            grupo(c, "Pantalla", eleccion("Orientación", new String[]{"La del móvil", "Vertical", "Horizontal"}, aj.getInt("orientacion", 0), n -> { aj.edit().putInt("orientacion", n).apply(); j.setOrientationBis(0, 0, true, ""); abre("ajustes"); }),
                eleccion("Pantallas en horizontal", new String[]{"Una sobre otra", "Una al lado de otra", "Superior grande", "Inferior grande"}, est.optInt("disposicion"), n -> cambia("disposicion", n)),
                eleccion("Resolución 3D", new String[]{"Según la pantalla", "Original de la DS", "2×", "3×", "4×"}, est.optInt("res3d"), n -> cambia("res3d", n)),
                interruptor("Píxeles iguales", "Amplía solo a múltiplos exactos", est.optBoolean("entera"), v -> cambia("entera", v ? 1 : 0)));
            grupo(c, "Mandos táctiles", eleccion("Mostrar", new String[]{"Si no hay un mando conectado", "Siempre", "Nunca"}, aj.getInt("mandos", 0), n -> { aj.edit().putInt("mandos", n).apply(); abre("ajustes"); }),
                deslizador("Tamaño", aj.getInt("tamano", 100), 70, 130, " %", n -> aj.edit().putInt("tamano", n).apply()),
                deslizador("Opacidad", aj.getInt("opacidad", 45), 10, 100, " %", n -> aj.edit().putInt("opacidad", n).apply()),
                interruptor("Vibrar al pulsar", null, aj.getBoolean("vibra", true), v -> aj.edit().putBoolean("vibra", v).apply()));
            grupo(c, "Mando", entra("Botones del mando", est.optBoolean("mando") ? "Hay un mando conectado" : "No hay ningún mando conectado", () -> abre("botones")));
            grupo(c, "Juego", deslizador("Volumen", est.optInt("volumen", 100), 0, 100, " %", n -> { pon("volumen", n); Puente.orden("volumen", n); }),
                eleccion("Avance rápido", new String[]{"2×", "3×", "4×", "8×", "Sin límite"}, java.util.Arrays.asList(2, 3, 4, 8, 0).indexOf(est.optInt("velocidad", 4)), n -> cambia("velocidad", new int[]{2, 3, 4, 8, 0}[n])));
            break;
        case "botones": {
            c = pon(que, "Botones del mando", false);
            c.addView(texto(est.optInt("espera", -1) >= 0 ? "Pulsa el botón del mando que quieras usar." : est.optBoolean("mando") ? "Toca una acción y pulsa después el botón. Mantenla pulsada para dejarla sin botón." : "Conecta un mando por Bluetooth o USB.", 14, GRIS, false), lp(-1, -2, 0, 8));
            JSONArray l = est.optJSONArray("botones");
            View[] v = new View[l == null ? 0 : l.length()];
            for (int k = 0; k < v.length; ++k) {
                JSONObject o = l.optJSONObject(k);
                final int i = o.optInt("i");
                LinearLayout f = fila(o.optString("nombre"), null);
                f.addView(texto(est.optInt("espera", -1) == i ? "Pulsa…" : o.optString("boton"), 15, est.optInt("espera", -1) == i ? AMBAR : GRIS, false));
                toca(f, () -> Puente.orden("boton", i));
                f.setOnLongClickListener(x -> { Puente.orden("boton_quita", i); return true; });
                v[k] = f;
            }
            grupo(c, null, v);
            c.addView(boton("Restaurar los originales", false, () -> Puente.orden("botones_defecto")), lp(-1, -2, 0, 16));
            break;
        }
        case "copias": {
            c = pon(que, "Copias de seguridad", false);
            JSONArray l = est.optJSONArray("copias");
            c.addView(texto(l == null || l.length() == 0 ? "Todavía no hay copias. Se hace una al abrir la app, si la partida ha cambiado." : "Toca una para volver a ella. La partida actual queda también guardada aquí.", 14, GRIS, false), lp(-1, -2, 0, 8));
            View[] v = new View[l == null ? 0 : l.length()];
            for (int k = 0; k < v.length; ++k) { final int i = k; v[k] = entra(l.optString(k), null, () -> Puente.orden("restaura", i)); }
            if (v.length > 0) grupo(c, null, v);
            break;
        }
        case "actualizar": {
            c = pon(que, "Actualizaciones", false);
            final int st = act.optInt("estado");
            c.addView(texto("Tienes la versión " + act.optString("version") + ".", 16, TEXTO, true), lp(-1, -2, 0, 8));
            if (!act.optString("texto").isEmpty()) c.addView(texto(act.optString("texto"), 15, st == 7 ? AMBAR : GRIS, false), lp(-1, -2, 0, 6));
            if (!act.optString("notas").isEmpty()) { TextView n = texto(act.optString("notas"), 15, TEXTO, false); n.setBackground(forma(CAJA, 14)); n.setPadding(px(16), px(12), px(16), px(12)); c.addView(n, lp(-1, -2, 0, 14)); }
            boolean lia = st == 2 || st == 5 || st == 6;
            TextView b = st == 4 ? boton("Actualizar", true, () -> Puente.orden("act_instala")) : boton("Buscar ahora", true, () -> Puente.orden("act_busca"));
            activa(b, !lia);
            c.addView(b, lp(-1, -2, 0, 16));
            final String enlace = act.optString("enlace");
            grupo(c, null, interruptor("Buscar al abrir el juego", null, act.optBoolean("auto", true), v -> Puente.orden("act_auto", v ? 1 : 0)), entra("Enlace de actualizaciones", enlace, () -> {
                EditText e = new EditText(j);
                e.setText(enlace); e.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
                new android.app.AlertDialog.Builder(j).setTitle("Enlace de actualizaciones").setMessage("Vacío, vuelve al original.").setView(e).setPositiveButton("Guardar", (d, n) -> Puente.orden("act_enlace", e.getText().toString())).setNegativeButton("Cancelar", null).show();
            }));
            break;
        }
        case "acerca":
            c = pon(que, "Acerca de Bisagra", false);
            c.addView(texto("Versión " + act.optString("version"), 16, TEXTO, true), lp(-1, -2, 0, 8));
            c.addView(texto("Programa libre (GPL-3.0). No incluye ningún juego.\nNo tiene relación con Nintendo ni con The Pokémon Company, ni su aprobación.\n\nUsa nds-nx y melonDS (GPL-3.0), ndskit (MIT), libslirp (BSD), SDL (zlib) y Zig (MIT).", 15, GRIS, false), lp(-1, -2, 0, 10));
            c.addView(boton("Ver las licencias", false, () -> abre("licencias")), lp(-1, -2, 0, 20));
            break;
        case "licencias":
            c = pon(que, "Licencias", false);
            try (java.util.Scanner s = new java.util.Scanner(j.getAssets().open("licencias.txt"), "UTF-8")) {
                s.useDelimiter("\n\f\n");
                while (s.hasNext()) c.addView(texto(s.next(), 12, GRIS, false), lp(-1, -2, 0, 16));
            } catch (Exception e) { c.addView(texto("No se pueden leer.", 14, GRIS, false)); }
            break;
        }
    }
    private void pon(String k, Object v) { try { est.put(k, v); } catch (Exception e) {} }
    private void cambia(String k, int n) { pon(k, k.equals("entera") ? (Object)(n != 0) : (Object)n); Puente.orden(k, n); if (!k.equals("entera")) abre("ajustes"); }
}
