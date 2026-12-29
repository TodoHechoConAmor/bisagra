package app.bisagra;

import android.content.SharedPreferences;
import android.graphics.Canvas;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.os.Build;
import android.view.DisplayCutout;
import android.view.HapticFeedbackConstants;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import java.util.Arrays;
import java.util.Collections;
import org.json.JSONObject;

/** Los mandos táctiles, y dónde va cada pantalla de la DS: lo uno depende de lo otro. */
final class Mandos extends View {
    // los bits de la DS (ajustes.h) y los propios
    static final int A = 0, B = 1, SELECT = 2, START = 3, DER = 4, IZQ = 5, ARR = 6, ABA = 7, R = 8, L = 9, X = 10, Y = 11, RAPIDO = 12, MENU = 13, NADA = -1, CRUZ = 20, LAPIZ = 21, MUERTO = 22;
    private static final String[] NOMBRE = {"A", "B", "SELECT", "START", "", "", "", "", "R", "L", "X", "Y"};
    private final float dp = getResources().getDisplayMetrics().density;
    private final Paint relleno = new Paint(Paint.ANTI_ALIAS_FLAG), borde = new Paint(Paint.ANTI_ALIAS_FLAG), letra = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final RectF[] pant = {new RectF(), new RectF()};        // la superior y la inferior
    private final RectF[] sitio = new RectF[14];                    // cada botón; null, no está
    private final RectF cruz = new RectF();
    private final int[] hace = new int[32];                         // lo que hace cada dedo
    private int teclas, px, py, disposicion = 2;
    private boolean lapiz, entera, mando, rapido, ver = true;
    private Rect margen = new Rect();

    Mandos(Juego j) {
        super(j);
        Arrays.fill(hace, NADA);
        borde.setStyle(Paint.Style.STROKE);
        borde.setStrokeWidth(1.5f * dp);
        letra.setTextAlign(Paint.Align.CENTER);
        letra.setTypeface(android.graphics.Typeface.create("sans-serif-medium", 0));
        setHapticFeedbackEnabled(true);
    }
    private SharedPreferences aj() { return Ajustes.de(getContext()); }
    void estado(JSONObject o) {
        disposicion = o.optInt("disposicion", 2); entera = o.optBoolean("entera"); mando = o.optBoolean("mando"); rapido = o.optBoolean("rapido");
        coloca();
    }
    @Override public WindowInsets onApplyWindowInsets(WindowInsets w) {
        DisplayCutout c = w.getDisplayCutout();
        margen = c == null ? new Rect() : new Rect(c.getSafeInsetLeft(), c.getSafeInsetTop(), c.getSafeInsetRight(), c.getSafeInsetBottom());
        coloca();
        return super.onApplyWindowInsets(w);
    }
    @Override protected void onSizeChanged(int w, int h, int a, int b) { suelta(); coloca(); }

    // ---- la colocación ----
    private void pon(int b, float cx, float cy, float w, float h) { sitio[b] = new RectF(cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2); }
    private void rombo(float cx, float cy, float t) {               // X arriba, A a la derecha, B abajo, Y a la izquierda
        float d = 50 * t, o = 52 * t;
        pon(X, cx, cy - d, o, o); pon(A, cx + d, cy, o, o); pon(B, cx, cy + d, o, o); pon(Y, cx - d, cy, o, o);
    }
    private void cruceta(float cx, float cy, float t) { float r = 74 * t; cruz.set(cx - r, cy - r, cx + r, cy + r); }
    private float escala(float w, float h, float sw, float sh) { float s = Math.min(w / sw, h / sh); return entera && s > 1 ? (float)Math.floor(s) : s; }
    void coloca() {
        final int W = getWidth(), H = getHeight();
        if (W == 0 || H == 0) return;
        int modo = aj().getInt("mandos", 0);
        ver = modo == 1 || (modo == 0 && !mando);
        final float t = dp * aj().getInt("tamano", 100) / 100f, m = 10 * dp;
        final float l = margen.left, a = margen.top, r = W - margen.right, b = H - margen.bottom;
        Arrays.fill(sitio, null);
        cruz.setEmpty();
        if (H > W) {                                                // de pie: las pantallas arriba, los mandos debajo
            final float zona = ver ? 236 * t : 56 * dp;
            final float s = escala(r - l, b - a - zona, 256, 384), x = Math.round(l + (r - l - 256 * s) / 2);
            final float libre = b - a - zona - 384 * s, y = Math.round(a + (ver ? Math.min(libre / 3, 24 * dp) : libre / 2));
            pant[0].set(x, y, x + 256 * s, y + 192 * s);
            pant[1].set(x, y + 192 * s, x + 256 * s, y + 384 * s);
            final float z = pant[1].bottom, medio = (l + r) / 2;
            if (ver) {
                final float fila = z + 8 * dp + 20 * t, c = Math.min(b - m - 78 * t, fila + 28 * t + 78 * t + (b - fila - 200 * t) * 0.3f);
                pon(L, l + m + 44 * t, fila, 88 * t, 40 * t); pon(R, r - m - 44 * t, fila, 88 * t, 40 * t);
                pon(MENU, medio - 27 * t, fila, 46 * t, 40 * t); pon(RAPIDO, medio + 27 * t, fila, 46 * t, 40 * t);
                cruceta(l + m + 74 * t, c, t); rombo(r - m - 76 * t, c, t);
                pon(SELECT, medio, c + 22 * t, 70 * t, 30 * t); pon(START, medio, c + 60 * t, 70 * t, 30 * t);
            } else pon(MENU, medio, b - 28 * dp, 46 * dp, 40 * dp);
        } else if (disposicion >= 2) {                              // tumbado, una grande: la otra arriba a la derecha, con los botones debajo
            final float s = escala(r - l, b - a, 768, 384), alto = 384 * s, x = Math.round(r - 768 * s - Math.max(0, (r - l - 768 * s) * 0.12f)), y = Math.round(a + (b - a - alto) / 2);
            RectF g = pant[disposicion == 2 ? 0 : 1], c = pant[disposicion == 2 ? 1 : 0];
            g.set(x, y, x + 512 * s, y + 384 * s);
            c.set(x + 512 * s, y, x + 768 * s, y + 192 * s);
            if (ver) {
                final float zx = c.left, zy = c.bottom, k = Math.min(t, Math.min((b - zy) / (162 * dp), (r - zx) / (250 * dp)) * dp), cy = (zy + b) / 2;
                rombo(r - 6 * dp - 78 * k, cy, k);
                final float col = Math.max(zx + 44 * k, r - 6 * dp - 156 * k - 44 * k);
                pon(R, col, cy - 50 * k, 76 * k, 40 * k); pon(START, col, cy + 4 * k, 70 * k, 30 * k); pon(SELECT, col, cy + 46 * k, 70 * k, 30 * k);
                cruceta(l + m + 74 * t, b - m - 80 * t, t);
                pon(L, l + m + 44 * t, a + m + 20 * t, 88 * t, 40 * t);
                pon(MENU, l + m + 23 * t, a + m + 68 * t, 46 * t, 40 * t); pon(RAPIDO, l + m + 76 * t, a + m + 68 * t, 46 * t, 40 * t);
            } else pon(MENU, l + m + 23 * dp, a + m + 20 * dp, 46 * dp, 40 * dp);
        } else {                                                    // tumbado, iguales: una sobre otra o al lado, en el centro
            final boolean lado = disposicion == 1;
            final float sw = lado ? 512 : 256, sh = lado ? 192 : 384, s = escala(r - l, b - a, sw, sh);
            final float x = Math.round(l + (r - l - sw * s) / 2), y = Math.round(a + (b - a - sh * s) / 2);
            pant[0].set(x, y, x + 256 * s, y + 192 * s);
            pant[1].set(x + (lado ? 256 * s : 0), y + (lado ? 0 : 192 * s), x + (lado ? 512 : 256) * s, y + (lado ? 192 : 384) * s);
            if (ver) {
                cruceta(l + m + 74 * t, b - m - 80 * t, t); rombo(r - m - 78 * t, b - m - 80 * t, t);
                pon(L, l + m + 44 * t, a + m + 20 * t, 88 * t, 40 * t); pon(R, r - m - 44 * t, a + m + 20 * t, 88 * t, 40 * t);
                pon(MENU, l + m + 23 * t, a + m + 68 * t, 46 * t, 40 * t); pon(RAPIDO, l + m + 76 * t, a + m + 68 * t, 46 * t, 40 * t);
                pon(SELECT, r - m - 124 * t, a + m + 66 * t, 70 * t, 30 * t); pon(START, r - m - 42 * t, a + m + 66 * t, 70 * t, 30 * t);
            } else pon(MENU, l + m + 23 * dp, a + m + 20 * dp, 46 * dp, 40 * dp);
        }
        float[] v = new float[8];
        for (int i = 0; i < 2; ++i) { v[4 * i] = pant[i].left; v[4 * i + 1] = pant[i].top; v[4 * i + 2] = pant[i].width(); v[4 * i + 3] = pant[i].height(); }
        Puente.vista(v, W, H);
        if (!cruz.isEmpty()) { Rect q = new Rect(); cruz.roundOut(q); setSystemGestureExclusionRects(Collections.singletonList(q)); }     // (deslizar en la cruceta no es «atrás»)
        else setSystemGestureExclusionRects(Collections.emptyList());
        invalidate();
    }

    // ---- los dedos ----
    private static boolean rombo(int b) { return b == A || b == B || b == X || b == Y; }
    private int que(float x, float y) {
        if (!cruz.isEmpty() && Math.hypot(x - cruz.centerX(), y - cruz.centerY()) < cruz.width() * 0.62) return CRUZ;
        int mejor = NADA;
        double d = 1e9;
        for (int i = 0; i < sitio.length; ++i) {
            RectF s = sitio[i];
            if (s == null) continue;
            float g = rombo(i) ? 14 * dp : 7 * dp;                   // algo más grandes de lo que se ven
            if (x < s.left - g || x > s.right + g || y < s.top - g || y > s.bottom + g) continue;
            double e = Math.hypot(x - s.centerX(), y - s.centerY());
            if (e < d) { d = e; mejor = i; }
        }
        if (mejor != NADA) return mejor;
        return pant[1].contains(x, y) ? LAPIZ : MUERTO;
    }
    private int direccion(float x, float y) {
        float dx = x - cruz.centerX(), dy = y - cruz.centerY(), z = cruz.width() * 0.12f;
        if (Math.hypot(dx, dy) < z) return 0;
        int oct = (int)Math.round(Math.atan2(dy, dx) / (Math.PI / 4)) & 7;      // 0 derecha, 2 abajo, 4 izquierda, 6 arriba
        final int d = 1 << DER, i = 1 << IZQ, u = 1 << ARR, b = 1 << ABA;
        return new int[]{d, d | b, b, b | i, i, i | u, u, u | d}[oct];
    }
    private void suelta() { Arrays.fill(hace, NADA); teclas = 0; lapiz = false; Puente.mando(0, false, 0, 0); }
    @Override public boolean onTouchEvent(MotionEvent e) {
        final int w = e.getActionMasked(), k = e.getActionIndex();
        if (w == MotionEvent.ACTION_CANCEL) { suelta(); invalidate(); return true; }
        if (w == MotionEvent.ACTION_DOWN || w == MotionEvent.ACTION_POINTER_DOWN) {
            int id = e.getPointerId(k), q = que(e.getX(k), e.getY(k));
            if (id < hace.length) {
                if (q == LAPIZ) for (int h : hace) if (h == LAPIZ) q = MUERTO;     // (solo hay un lápiz)
                if (q == MENU) { suelta(); ((Juego)getContext()).paneles.abre("menu"); return true; }
                hace[id] = q;
            }
        }
        int t = 0;
        boolean p = false;
        for (int i = 0; i < e.getPointerCount(); ++i) {
            int id = e.getPointerId(i);
            if (id >= hace.length) continue;
            if ((w == MotionEvent.ACTION_UP || w == MotionEvent.ACTION_POINTER_UP) && i == k) { hace[id] = NADA; continue; }
            float x = e.getX(i), y = e.getY(i);
            int h = hace[id];
            if (rombo(h)) { int n = que(x, y); if (rombo(n)) hace[id] = h = n; }   // deslizando se pasa de uno a otro
            if (h == CRUZ) t |= direccion(x, y);
            else if (h == LAPIZ) { p = true; px = (int)Math.floor((x - pant[1].left) / pant[1].width() * 256); py = (int)Math.floor((y - pant[1].top) / pant[1].height() * 192); }
            else if (h >= 0 && h <= RAPIDO) t |= 1 << h;
        }
        if ((t & ~teclas) != 0 && aj().getBoolean("vibra", true)) performHapticFeedback(HapticFeedbackConstants.KEYBOARD_TAP);
        boolean cambia = t != teclas;
        teclas = t; lapiz = p;
        Puente.mando(t, p, px, py);
        if (cambia) invalidate();
        return true;
    }

    // ---- el dibujo ----
    private void color(boolean on, int alfa) {
        relleno.setColor(on ? 0xFFFFB03A : 0xFF232B42); relleno.setAlpha(Math.min(255, on ? alfa * 2 : alfa * 5 / 4));
        borde.setColor(0xFFEEF2FA); borde.setAlpha(alfa);
        letra.setColor(on ? 0xFF1C243A : 0xFFEEF2FA); letra.setAlpha(Math.min(255, alfa * 2 + 40));
    }
    @Override protected void onDraw(Canvas c) {
        final int alfa = 255 * aj().getInt("opacidad", 45) / 100;
        if (!cruz.isEmpty()) {
            final float x = cruz.centerX(), y = cruz.centerY(), r = cruz.width() / 2, g = r * 0.34f, q = 8 * dp;
            Path p = new Path(), h = new Path();
            p.addRoundRect(x - r, y - g, x + r, y + g, q, q, Path.Direction.CW);
            h.addRoundRect(x - g, y - r, x + g, y + r, q, q, Path.Direction.CW);
            p.op(h, Path.Op.UNION);
            color(false, alfa);
            c.drawPath(p, relleno); c.drawPath(p, borde);
            for (int i = 0; i < 4; ++i) {                           // una flecha en cada brazo, encendida al pulsarla
                final int dx = i == 0 ? 1 : i == 1 ? -1 : 0, dy = i == 2 ? -1 : i == 3 ? 1 : 0;
                color((teclas >> (DER + i) & 1) != 0, alfa);
                if ((teclas >> (DER + i) & 1) == 0) { relleno.setColor(0xFFEEF2FA); relleno.setAlpha(Math.min(255, alfa * 2)); }
                final float bx = x + dx * r * 0.66f, by = y + dy * r * 0.66f, f = r * 0.14f;
                Path t = new Path();
                t.moveTo(bx + dx * f, by + dy * f); t.lineTo(bx - dx * f + dy * f * 1.2f, by - dy * f + dx * f * 1.2f); t.lineTo(bx - dx * f - dy * f * 1.2f, by - dy * f - dx * f * 1.2f); t.close();
                c.drawPath(t, relleno);
            }
        }
        for (int i = 0; i < sitio.length; ++i) {
            RectF s = sitio[i];
            if (s == null) continue;
            boolean on = i == RAPIDO ? rapido || (teclas >> i & 1) != 0 : i < RAPIDO && (teclas >> i & 1) != 0;
            color(on, alfa);
            final float q = rombo(i) ? s.width() / 2 : i == L || i == R ? 12 * dp : s.height() / 2, x = s.centerX(), y = s.centerY(), u = s.height();
            c.drawRoundRect(s, q, q, relleno); c.drawRoundRect(s, q, q, borde);
            if (i == MENU) { for (int n = -1; n <= 1; ++n) c.drawRoundRect(x - u * 0.2f, y + n * u * 0.16f - dp, x + u * 0.2f, y + n * u * 0.16f + dp, dp, dp, letra); }
            else if (i == RAPIDO) {
                for (int n = 0; n < 2; ++n) { Path t = new Path(); float o = x - u * 0.2f + n * u * 0.2f; t.moveTo(o, y - u * 0.17f); t.lineTo(o + u * 0.22f, y); t.lineTo(o, y + u * 0.17f); t.close(); c.drawPath(t, letra); }
            } else {
                letra.setTextSize(rombo(i) ? u * 0.42f : i == L || i == R ? u * 0.45f : u * 0.4f);
                c.drawText(NOMBRE[i], x, y - (letra.ascent() + letra.descent()) / 2, letra);
            }
        }
    }
}
