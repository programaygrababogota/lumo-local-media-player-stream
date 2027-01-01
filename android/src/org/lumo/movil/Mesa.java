// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Shader;
import android.view.MotionEvent;
import android.view.View;

/** Controles de sonido dibujados como los del computador: curva, bandas y cuña de volumen. */
final class Mesa {
    private Mesa() {}
    interface Cambio { void a(float v, boolean fin); }

    static class Curva extends View {
        private final Ecualizacion e; private final Paint p = new Paint(); private final Path c = new Path(), m = new Path();
        Curva(Context x, Ecualizacion e) { super(x); this.e = e; setContentDescription("Curva del ecualizador"); }
        @Override protected void onDraw(Canvas k) {
            Tono t = Tono.t; float d = getResources().getDisplayMetrics().density, w = getWidth(), h = getHeight(), q = 8 * d, a = w - 2 * q, b = h - 2 * q;
            p.reset(); p.setAntiAlias(true); p.setColor(t.borde); Vidrio.contorno(m, 0, 0, w, h, 8 * d, t.silueta); k.drawPath(m, p);
            p.setColor(t.ledFondo); Vidrio.contorno(m, d, d, w - d, h - d, 8 * d, t.silueta); k.drawPath(m, p);
            p.setColor(Tono.alfa(t.led, 40)); p.setStrokeWidth(Math.max(1, d * 0.7f));
            for (int i = 0; i <= 4; i++) k.drawLine(q, q + b * i / 4, q + a, q + b * i / 4, p);
            for (float f : Ecualizacion.FRECUENCIAS) { float x = q + a * (float) (Math.log(f / 20) / Math.log(1000)); k.drawLine(x, q, x, q + b, p); }
            c.reset();
            for (float x = 0; x <= a; x += 3 * d) {
                double v = e.activo ? Math.max(-18, Math.min(18, e.general + e.respuesta(20 * Math.pow(1000, x / a)))) : 0; float y = q + b / 2 - (float) v / 18 * b / 2;
                if (x == 0) c.moveTo(q, y); else c.lineTo(q + x, y);
            }
            p.setStyle(Paint.Style.STROKE); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeJoin(Paint.Join.ROUND); p.setColor(Tono.alfa(t.led, 64)); p.setStrokeWidth(5 * d); k.drawPath(c, p); p.setColor(e.activo ? t.led : t.tenue); p.setStrokeWidth(1.8f * d); k.drawPath(c, p);
        }
    }

    /** Una banda vertical, de -12 a 12 decibelios. Doble toque: cero. */
    static class Banda extends View {
        private float v; private boolean arrastra; private long toque; private float x0, y0; private final Cambio c; private final String nombre; private final Paint p = new Paint();
        Banda(Context x, String corto, String largo, Cambio c) { super(x); this.c = c; nombre = corto; setContentDescription(largo); setFocusable(true); }
        void poner(float n) { if (n != v) { v = n; invalidate(); } }
        private static float redondo(float n) { return Math.max(-12, Math.min(12, Math.round(n * 2) / 2f)); }
        @Override public boolean onTouchEvent(MotionEvent e) {
            float d = getResources().getDisplayMetrics().density, a = 24 * d, b = getHeight() - 30 * d;
            switch (e.getActionMasked()) {
                case MotionEvent.ACTION_DOWN:
                    getParent().requestDisallowInterceptTouchEvent(true); arrastra = true; x0 = e.getX(); y0 = e.getY();
                    if (e.getEventTime() - toque < 300) { arrastra = false; toque = 0; v = 0; c.a(0, true); invalidate(); return true; }
                    toque = e.getEventTime(); invalidate(); return true;
                case MotionEvent.ACTION_MOVE:
                    if (!arrastra || Math.abs(e.getY() - y0) < 4 * d && toque != 0) return true;
                    toque = 0; float n = redondo(12 - 24 * (e.getY() - a) / Math.max(1, b - a)); if (n != v) { v = n; c.a(v, false); invalidate(); } return true;
                case MotionEvent.ACTION_UP: case MotionEvent.ACTION_CANCEL: if (arrastra) { arrastra = false; c.a(v, true); } invalidate(); return true;
            }
            return true;
        }
        @Override protected void onDraw(Canvas k) {
            Tono t = Tono.t; float d = getResources().getDisplayMetrics().density, cx = getWidth() / 2f, a = 24 * d, b = getHeight() - 30 * d, y = a + (12 - v) / 24 * (b - a), cero = (a + b) / 2;
            p.reset(); p.setAntiAlias(true); p.setColor(t.borde); k.drawRoundRect(cx - 4 * d, a - 4 * d, cx + 4 * d, b + 4 * d, 4 * d, 4 * d, p); p.setColor(t.ledFondo); k.drawRoundRect(cx - 3 * d, a - 3 * d, cx + 3 * d, b + 3 * d, 3 * d, 3 * d, p);
            p.setColor(t.acento2); k.drawRect(cx - 2 * d, Math.min(y, cero), cx + 2 * d, Math.max(y, cero), p);
            p.setColor(Tono.alfa(t.rotulo, 110)); k.drawRect(cx - 8 * d, cero - d / 2, cx - 5 * d, cero + d / 2, p); k.drawRect(cx + 5 * d, cero - d / 2, cx + 8 * d, cero + d / 2, p);
            Vidrio.esfera(k, cx, y, 9.5f * d, t.acento, arrastra ? 1 : 0, p);
            p.reset(); p.setAntiAlias(true); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(10.5f * d); p.setColor(t.rotulo); k.drawText(nombre, cx, getHeight() - 8 * d, p);
            if (v != 0 || arrastra) k.drawText((v > 0 ? "+" : "") + (v == Math.round(v) ? String.valueOf(Math.round(v)) : String.valueOf(v).replace('.', ',')), cx, 12 * d, p);
        }
    }

    /** Cuña de volumen. */
    static class Volumen extends View {
        private float f; private boolean arrastra; private final Cambio c; private final Paint p = new Paint(); private final Path a = new Path();
        Volumen(Context x, Cambio c, String nombre) { super(x); this.c = c; setContentDescription(nombre); setFocusable(true); }
        void poner(float n) { if (!arrastra && n != f) { f = n; invalidate(); } }
        @Override public boolean onTouchEvent(MotionEvent e) {
            float m = 12 * getResources().getDisplayMetrics().density; int q = e.getActionMasked();
            if (q == MotionEvent.ACTION_DOWN) { arrastra = true; getParent().requestDisallowInterceptTouchEvent(true); }
            boolean fin = q == MotionEvent.ACTION_UP || q == MotionEvent.ACTION_CANCEL;
            f = Math.max(0, Math.min(1, (e.getX() - m) / Math.max(1, getWidth() - 2 * m))); if (fin) arrastra = false; c.a(f, fin); invalidate(); return true;
        }
        private void cuna(float x0, float x1, float w, float cy, float d) { float h0 = 2 * d + 12 * d * (x0 - 12 * d) / w, h1 = 2 * d + 12 * d * (x1 - 12 * d) / w; a.reset(); a.moveTo(x0, cy + 7 * d); a.lineTo(x0, cy + 7 * d - h0); a.lineTo(x1, cy + 7 * d - h1); a.lineTo(x1, cy + 7 * d); a.close(); }
        @Override protected void onDraw(Canvas k) {
            Tono t = Tono.t; float d = getResources().getDisplayMetrics().density, m = 12 * d, w = getWidth() - 2 * m, cy = getHeight() / 2f, x = m + f * w;
            p.reset(); p.setAntiAlias(true); cuna(m, m + w, w, cy, d); p.setColor(t.ledFondo); k.drawPath(a, p); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(d); p.setColor(Tono.alfa(t.borde, 200)); k.drawPath(a, p); p.setStyle(Paint.Style.FILL);
            if (f > 0) { cuna(m, x, w, cy, d); p.setShader(new LinearGradient(0, cy - 7 * d, 0, cy + 7 * d, Tono.mezcla(t.acento2, 0xffffffff, 0.4f), t.acento, Shader.TileMode.CLAMP)); k.drawPath(a, p); p.setShader(null); }
            Vidrio.esfera(k, x, cy, 9 * d, t.acento, arrastra ? 1 : 0, p);
        }
    }
}
