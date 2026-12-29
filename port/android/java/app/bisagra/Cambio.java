package app.bisagra;

import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.Intent;
import android.graphics.Bitmap;
import android.graphics.drawable.BitmapDrawable;
import android.text.InputType;
import android.util.Base64;
import android.view.Gravity;
import android.view.View;
import android.widget.EditText;
import android.widget.GridLayout;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.TextView;
import org.json.JSONArray;
import org.json.JSONObject;

/** «Intercambiar Pokémon»: pinta lo que decide android/intercambio.cpp. */
final class Cambio {
    private final Paneles p;
    private JSONObject cajas = new JSONObject(), ultimo;
    private LinearLayout fuera, entrada, sala, cajaVer;
    private TextView nota, codigo, estado, cajaNombre, ofrecer, aceptar, olvidar;
    private LinearLayout copiar;
    private EditText campo;
    private GridLayout rejilla;
    private final Ficha doy = new Ficha(), recibo = new Ficha();
    private int sel = -1;
    private boolean elige;
    private static final class Ficha { ImageView foto; TextView nombre, texto; String icono = ""; }

    Cambio(Paneles p) { this.p = p; }
    private static BitmapDrawable foto(android.content.Context c, String b64) {
        BitmapDrawable d = new BitmapDrawable(c.getResources(), Puente.icono(Base64.decode(b64, 0)));
        d.setFilterBitmap(false);
        return d;
    }
    private View ficha(Ficha f, String t) {
        LinearLayout c = p.columna();
        c.setBackground(p.forma(Paneles.CAJA, 14));
        c.setPadding(p.px(14), p.px(12), p.px(14), p.px(12));
        c.addView(p.texto(t, 12, Paneles.AZUL, true));
        f.foto = new ImageView(p.getContext());
        c.addView(f.foto, p.lp(p.px(64), p.px(64), 0, 4));
        f.nombre = p.texto("", 16, Paneles.TEXTO, true);
        f.texto = p.texto("", 13, Paneles.GRIS, false);
        f.icono = "";
        c.addView(f.nombre); c.addView(f.texto);
        return c;
    }
    void monta(LinearLayout c) {
        fuera = c;
        entrada = p.columna(); sala = p.columna();
        // sin código todavía
        entrada.addView(p.texto("Empieza tú", 19, Paneles.TEXTO, true), p.lp(-1, -2, 0, 12));
        entrada.addView(p.texto("Crea un código y pásaselo a la otra persona.", 15, Paneles.GRIS, false), p.lp(-1, -2, 0, 2));
        entrada.addView(p.boton("Crear un código", true, () -> Puente.orden("inter_crea")), p.lp(-1, -2, 0, 12));
        entrada.addView(p.texto("O únete a alguien", 19, Paneles.TEXTO, true), p.lp(-1, -2, 0, 28));
        entrada.addView(p.texto("Escribe el código que te haya pasado.", 15, Paneles.GRIS, false), p.lp(-1, -2, 0, 2));
        campo = new EditText(p.getContext());
        campo.setHint("XXXXX-XXXXX"); campo.setTextColor(Paneles.TEXTO); campo.setHintTextColor(0x80A9B4CC); campo.setTextSize(20); campo.setTypeface(android.graphics.Typeface.MONOSPACE);
        campo.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS | InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD);
        campo.setSingleLine(true); campo.setBackground(p.forma(Paneles.CAJA, 12)); campo.setPadding(p.px(16), p.px(10), p.px(16), p.px(10));
        entrada.addView(campo, p.lp(-1, p.px(52), 0, 12));
        entrada.addView(p.boton("Unirse", false, () -> { p.getContext().getSystemService(android.view.inputmethod.InputMethodManager.class).hideSoftInputFromWindow(campo.getWindowToken(), 0); Puente.orden("inter_une", campo.getText().toString()); }), p.lp(-1, -2, 0, 12));
        entrada.addView(p.texto("Usa la partida guardada: guarda antes en el juego, porque al terminar se reinicia y se pierde lo que no hayas guardado. Los Pokémon tienen que estar en las cajas del PC. Todos necesitáis la misma versión del juego. Vale igual entre móviles y ordenadores.", 13, Paneles.GRIS, false), p.lp(-1, -2, 0, 24));
        // con código
        LinearLayout f = new LinearLayout(p.getContext());
        f.setGravity(Gravity.CENTER_VERTICAL);
        codigo = p.texto("", 22, Paneles.AMBAR, true);
        codigo.setTypeface(android.graphics.Typeface.create("monospace", 1)); codigo.setTextIsSelectable(true);
        f.addView(codigo, new LinearLayout.LayoutParams(0, -2, 1));
        copiar = new LinearLayout(p.getContext());
        copiar.addView(p.boton("Copiar", false, () -> p.getContext().getSystemService(ClipboardManager.class).setPrimaryClip(ClipData.newPlainText("código", codigo.getText()))));
        LinearLayout.LayoutParams sep = new LinearLayout.LayoutParams(-2, -2); sep.leftMargin = p.px(8);
        copiar.addView(p.boton("Enviar", false, () -> p.getContext().startActivity(Intent.createChooser(new Intent(Intent.ACTION_SEND).setType("text/plain").putExtra(Intent.EXTRA_TEXT, codigo.getText().toString()), "Enviar el código"))), sep);
        f.addView(copiar);
        sala.addView(f, p.lp(-1, p.px(56), 0, 4));
        estado = p.texto("", 15, Paneles.TEXTO, false);
        sala.addView(estado, p.lp(-1, -2, 0, 4));
        LinearLayout dos = new LinearLayout(p.getContext());
        dos.addView(ficha(doy, "TÚ DAS"), new LinearLayout.LayoutParams(0, -1, 1));
        LinearLayout.LayoutParams q = new LinearLayout.LayoutParams(0, -1, 1); q.leftMargin = p.px(10);
        dos.addView(ficha(recibo, "RECIBES"), q);
        sala.addView(dos, p.lp(-1, -2, 0, 12));
        ofrecer = p.boton("Ofrecer este Pokémon", false, () -> Puente.orden("inter_ofrece"));
        sala.addView(ofrecer, p.lp(-1, -2, 0, 12));
        aceptar = p.boton("Aceptar el intercambio", true, () -> Puente.orden("inter_acepta"));
        sala.addView(aceptar, p.lp(-1, -2, 0, 10));
        olvidar = p.boton("Olvidar este intercambio…", false, () -> Puente.orden("inter_olvida"));
        sala.addView(olvidar, p.lp(-1, -2, 0, 10));
        cajaVer = p.columna();
        LinearLayout g = new LinearLayout(p.getContext());
        g.setGravity(Gravity.CENTER_VERTICAL);
        cajaNombre = p.boton("", false, this::otraCaja);
        TextView a = p.boton("‹", false, () -> salta(-1)), b = p.boton("›", false, () -> salta(1));
        a.setContentDescription("Caja anterior"); b.setContentDescription("Caja siguiente");
        LinearLayout.LayoutParams m = new LinearLayout.LayoutParams(0, -2, 1); m.leftMargin = m.rightMargin = p.px(8);
        g.addView(a); g.addView(cajaNombre, m); g.addView(b);
        cajaVer.addView(g, p.lp(-1, -2, 0, 18));
        rejilla = new GridLayout(p.getContext());
        cajaVer.addView(rejilla, p.lp(-1, -2, 0, 10));
        sala.addView(cajaVer);
        nota = p.texto("", 15, Paneles.AMBAR, false);
        c.addView(nota, p.lp(-1, -2, 0, 8));
        c.addView(entrada); c.addView(sala);
        sala.setVisibility(View.GONE);
        nota.setVisibility(View.GONE);
        caja(cajas);
        if (ultimo != null) pinta(ultimo);
    }
    void nuevo() { ultimo = null; cajas = new JSONObject(); sel = -1; }
    void gira() { p.cambio(true); }
    private void salta(int d) { int n = Math.max(1, cajas.optJSONArray("cajas") == null ? 1 : cajas.optJSONArray("cajas").length()); Puente.orden("inter_caja", (cajas.optInt("caja") + d + n) % n); }
    private void otraCaja() {
        JSONArray l = cajas.optJSONArray("cajas");
        if (l == null || !elige) return;
        String[] s = new String[l.length()];
        for (int i = 0; i < s.length; ++i) s[i] = l.optString(i);
        new android.app.AlertDialog.Builder(p.getContext()).setTitle("Caja").setItems(s, (d, n) -> Puente.orden("inter_caja", n)).show();
    }
    void caja(JSONObject o) {
        cajas = o;
        if (rejilla == null) return;
        JSONArray l = o.optJSONArray("cajas"), h = o.optJSONArray("huecos");
        cajaNombre.setText(l == null ? "" : l.optString(o.optInt("caja")));
        rejilla.removeAllViews();
        int ancho = Math.min(p.getWidth() > 0 ? p.getWidth() - p.px(32) : p.px(360), p.px(560)), cols = Math.max(3, ancho / p.px(88)), lado = ancho / cols;
        rejilla.setColumnCount(cols);
        for (int k = 0; h != null && k < h.length(); ++k) {
            JSONObject q = h.optJSONObject(k);
            final int i = q.optInt("i");
            LinearLayout c = p.columna();
            c.setGravity(Gravity.CENTER_HORIZONTAL); c.setPadding(0, p.px(4), 0, p.px(6)); c.setTag(i); c.setFocusable(true);
            ImageView f = new ImageView(p.getContext());
            f.setImageDrawable(foto(p.getContext(), q.optString("icono")));
            f.setScaleType(ImageView.ScaleType.FIT_CENTER);
            c.addView(f, new LinearLayout.LayoutParams(p.px(56), p.px(56)));
            TextView t = p.texto(q.optString("nombre") + (q.optInt("nivel") > 0 ? " " + q.optInt("nivel") : ""), 12, Paneles.TEXTO, false);
            t.setGravity(Gravity.CENTER); t.setSingleLine(true); t.setEllipsize(android.text.TextUtils.TruncateAt.MIDDLE);
            c.addView(t, new LinearLayout.LayoutParams(-1, -2));
            c.setOnClickListener(v -> Puente.orden("inter_elige", i));
            rejilla.addView(c, new android.view.ViewGroup.LayoutParams(lado, -2));
        }
        marca();
    }
    private void marca() {
        for (int k = 0; k < rejilla.getChildCount(); ++k) { View v = rejilla.getChildAt(k); v.setBackground(((Integer)v.getTag()) == sel ? p.forma(0x50FFB03A, 12) : null); v.setSelected(((Integer)v.getTag()) == sel); }
    }
    private void pinta(Ficha f, JSONObject o) {
        String i = o.optString("icono");
        if (!i.equals(f.icono)) { f.icono = i; f.foto.setImageDrawable(i.isEmpty() ? null : foto(p.getContext(), i)); }
        f.nombre.setText(o.optString("nombre")); f.texto.setText(o.optString("texto"));
    }
    void pinta(JSONObject o) {
        ultimo = o;
        if (fuera == null) return;
        boolean s = o.optBoolean("sala");
        entrada.setVisibility(s ? View.GONE : View.VISIBLE); sala.setVisibility(s ? View.VISIBLE : View.GONE);
        nota.setText(o.optString("nota")); nota.setVisibility(o.optString("nota").isEmpty() ? View.GONE : View.VISIBLE);
        if (!s) { for (int i = 0; i < entrada.getChildCount(); ++i) { View v = entrada.getChildAt(i); if (v.isClickable() || v instanceof EditText) Paneles.activa(v, o.optBoolean("puede")); } return; }
        codigo.setText(o.optString("codigo")); copiar.setVisibility(o.optBoolean("copiar") ? View.VISIBLE : View.GONE);
        estado.setText(o.optString("estado"));
        pinta(doy, o.optJSONObject("doy")); pinta(recibo, o.optJSONObject("recibo"));
        elige = o.optBoolean("elige");
        cajaVer.setVisibility(elige ? View.VISIBLE : View.GONE);
        ofrecer.setVisibility(elige ? View.VISIBLE : View.GONE);
        Paneles.activa(ofrecer, o.optBoolean("ofrecer")); Paneles.activa(aceptar, o.optBoolean("aceptar"));
        olvidar.setVisibility(o.optBoolean("olvidar") ? View.VISIBLE : View.GONE);
        sel = o.optInt("sel", -1);
        marca();
    }
}
