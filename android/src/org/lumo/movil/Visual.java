// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.Rect;
import android.graphics.RectF;
import android.graphics.Shader;
import android.view.Choreographer;
import android.view.View;

/** Dibuja la visualización elegida. Solo trabaja mientras está a la vista y hay música. */
class Visual extends View implements Choreographer.FrameCallback {
    interface Fuente { boolean leer(byte[] onda); int frecuencia(); }
    private final MotorVisual m = new MotorVisual();
    private final byte[] captura = new byte[MotorVisual.N];
    private final Paint p = new Paint();
    private final Path c = new Path(), s = new Path(), marco = new Path();
    private final Rect origen = new Rect();
    private final RectF destino = new RectF();
    private Fuente fuente;
    private Bitmap lienzo, columna;
    private int[] puntos;
    private int tipo;
    private boolean suena, corre, completa, sencillo;
    private long antes, quieto;
    private String titulo = "", detalle = "";
    private double desdeRotulo = -100;

    Visual(Context x) { super(x); m.setPiel(Tono.t.acento, Tono.t.acento2); }
    void setFuente(Fuente f) { fuente = f; }
    void setTipo(int t) { tipo = t; m.setTipo(t); setContentDescription("Visualización: " + MotorVisual.NOMBRES[t]); arrancar(); invalidate(); }
    void setSuena(boolean x) { if (x != suena) { suena = x; arrancar(); } }
    /** Versión pequeña, para el reproductor de abajo: solo barras y la mitad de cuadros. */
    void setSencillo() { sencillo = true; }
    void setCompleta(boolean x) { completa = x; desdeRotulo = m.seg; invalidate(); }
    void setPista(String a, String b) { if (!a.equals(titulo) || !b.equals(detalle)) { titulo = a; detalle = b; desdeRotulo = m.seg; } }

    private void arrancar() {
        quieto = 0;
        if (suena && !corre && isShown()) { corre = true; antes = 0; Choreographer.getInstance().postFrameCallback(this); }
    }
    @Override protected void onAttachedToWindow() { super.onAttachedToWindow(); arrancar(); }
    @Override protected void onDetachedFromWindow() { corre = false; Choreographer.getInstance().removeFrameCallback(this); super.onDetachedFromWindow(); }
    @Override protected void onVisibilityChanged(View v, int x) { super.onVisibilityChanged(v, x); if (m != null && x == VISIBLE) arrancar(); }
    @Override protected void onSizeChanged(int w, int h, int ow, int oh) { m.setTamano(w, h); columna = null; lienzo = null; }

    @Override public void doFrame(long ahora) {
        if (!corre) return;
        if (!isShown()) { corre = false; return; }
        Choreographer.getInstance().postFrameCallback(this);
        // Sesenta cuadros por segundo bastan, aunque la pantalla admita más.
        if (antes != 0 && ahora - antes < (sencillo ? 30000000L : 14000000L)) return;
        double dt = antes == 0 ? 0.016 : Math.min(0.1, (ahora - antes) / 1e9);
        antes = ahora;
        paso(dt);
        // Al pausar, el dibujo se apaga suavemente y luego se detiene.
        if (suena) quieto = 0; else if (quieto == 0) quieto = ahora; else if (ahora - quieto > 2500000000L) corre = false;
        invalidate();
    }
    void paso(double dt) {
        boolean hay = suena && fuente != null && fuente.leer(captura);
        m.analizar(hay ? captura : null, fuente == null ? 48000 : Math.max(8000, fuente.frecuencia()), dt);
        if (MotorVisual.fluido(tipo)) m.avanzar(dt);
    }

    @Override protected void onDraw(Canvas k) {
        float w = getWidth(), h = getHeight(), d = getResources().getDisplayMetrics().density;
        if (w <= 0 || h <= 0) return;
        k.save();
        if (!completa) { Vidrio.contorno(marco, 0, 0, w, h, (sencillo ? 5 : 12) * d, Tono.t.silueta); k.clipPath(marco); }
        p.reset(); p.setColor(Tono.t.ledFondo); k.drawRect(0, 0, w, h, p);
        if (tipo == MotorVisual.BARRAS) barras(k, (int) w, (int) h, d); else if (tipo == MotorVisual.ONDA) onda(k, w, h, d); else if (MotorVisual.fluido(tipo)) fluido(k, w, h); else resplandor(k, w, h);
        if (completa) rotulo(k, w, h, d);
        k.restore();
        if (!completa) { p.reset(); p.setAntiAlias(true); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(1.5f * d); p.setColor(Tono.t.borde); k.drawPath(marco, p); }
    }

    private void barras(Canvas k, int w, int h, float d) {
        Tono t = Tono.t;
        int n = sencillo ? 12 : Math.max(12, Math.min(MotorVisual.NB, (int) (w / (11 * d)))), base = sencillo ? h - (int) (3 * d) : (int) (h * 0.78f), paso = Math.max(3, (int) ((w - (sencillo ? 6 : 16) * d) / n)), an = Math.max(2, paso - Math.max(1, paso / 6)), x0 = (w - paso * n) / 2;
        float libre = sencillo ? 4 * d : 12 * d; int seg = Math.max(3, (int) ((base - libre) / (sencillo ? 9 : 34))), niveles = Math.max(1, (int) ((base - libre) / seg)), alto = seg * niveles, hueco = Math.max(1, seg / 5);
        if (columna == null) { // columna encendida, dibujada una vez y recortada en cada cuadro
            columna = Bitmap.createBitmap(an, alto, Bitmap.Config.ARGB_8888); Canvas q = new Canvas(columna);
            for (int i = 0; i < niveles; i++) {
                float f = (float) i / niveles; int cl = f < 0.5f ? Tono.mezcla(t.acento, t.acento2, f * 2) : Tono.mezcla(t.acento2, 0xffffffff, (f - 0.5f) * 1.5f);
                p.reset(); p.setShader(new LinearGradient(0, 0, an, 0, new int[]{Tono.mezcla(cl, 0xffffffff, 0.35f), cl, Tono.mezcla(cl, 0xff000000, 0.35f)}, null, Shader.TileMode.CLAMP)); q.drawRect(0, alto - (i + 1) * seg, an, alto - i * seg - hueco, p);
            }
        }
        int pico = Tono.mezcla(t.led, 0xffffffff, 0.4f);
        for (int i = 0; i < n; i++) {
            float v = 0, u = 0; int j1 = Math.max(i * MotorVisual.NB / n + 1, (i + 1) * MotorVisual.NB / n);
            for (int j = i * MotorVisual.NB / n; j < j1; j++) { v = Math.max(v, m.barra[j]); u = Math.max(u, m.pico[j]); }
            int al = Math.min(niveles, (int) Math.ceil(v * niveles)) * seg, x = x0 + i * paso;
            p.reset();
            if (al > 0) {
                origen.set(0, alto - al, an, alto); destino.set(x, base - al, x + an, base); k.drawBitmap(columna, origen, destino, p);
                int r = Math.min(al * 3 / 10, (int) (h - base - 5 * d)); // reflejo sobre el piso
                if (r > 0 && !sencillo) { p.setAlpha(56); origen.set(0, alto - r, an, alto); destino.set(x, base + 3 * d, x + an, base + 3 * d + r); k.drawBitmap(columna, origen, destino, p); }
            }
            p.reset(); p.setColor(pico); float y = base - u * alto - (sencillo ? 1.5f : 3) * d; k.drawRect(x, y, x + an, y + 1.6f * d, p);
        }
    }

    private void onda(Canvas k, float w, float h, float d) {
        Tono t = Tono.t; float suave = 0; final int n = 150;
        int ini = 0; for (int i = 1; i < 240; i++) if (m.onda[i - 1] <= 0 && m.onda[i] > 0) { ini = i; break; } // cruce por cero: la onda no tiembla
        for (int l = 0; l < 2; l++) {
            float cy = h * (l == 0 ? 0.34f : 0.68f), am = h * 0.24f, ax = 0, ay = 0; c.reset(); suave = m.onda[ini];
            for (int i = 0; i < n; i++) {
                float v = m.onda[ini + i * 5]; if (l == 1) { suave += (v - suave) * 0.35f; v = suave; } // la segunda línea sigue los graves
                float x = w * i / (n - 1), y = cy - Math.max(-1, Math.min(1, v * 1.15f)) * am * (float) Math.sqrt(Math.sin(Math.PI * i / (n - 1)));
                if (i == 0) c.moveTo(x, y); else c.quadTo(ax, ay, (ax + x) / 2, (ay + y) / 2);
                ax = x; ay = y;
            }
            c.lineTo(ax, ay);
            s.reset(); s.addPath(c); s.lineTo(w, cy + am); s.lineTo(0, cy + am); s.close();
            int cl = l == 0 ? Tono.mezcla(t.acento, 0xffffffff, 0.25f) : t.acento2;
            p.reset(); p.setAntiAlias(true); p.setShader(new LinearGradient(0, cy - am * 0.6f, 0, cy + am, Tono.alfa(cl, 107), Tono.alfa(cl, 0), Shader.TileMode.CLAMP)); k.drawPath(s, p);
            p.reset(); p.setAntiAlias(true); p.setStyle(Paint.Style.STROKE); p.setStrokeJoin(Paint.Join.ROUND); p.setStrokeCap(Paint.Cap.ROUND);
            p.setColor(Tono.alfa(cl, 56)); p.setStrokeWidth(7 * d); k.drawPath(c, p); p.setColor(Tono.mezcla(cl, 0xffffffff, 0.45f)); p.setStrokeWidth(2 * d); k.drawPath(c, p);
        }
    }

    /** Detrás de la carátula, un resplandor que late con la música. */
    private void resplandor(Canvas k, float w, float h) {
        Tono t = Tono.t; float f = 0.35f + 0.4f * Math.min(1, m.nivel * 2 + m.golpe * 0.25f);
        p.reset(); p.setShader(new android.graphics.RadialGradient(w / 2, h * 0.45f, Math.max(w, h) * 0.6f, Tono.mezcla(t.ledFondo, t.acento, f), t.ledFondo, Shader.TileMode.CLAMP)); k.drawRect(0, 0, w, h, p);
    }

    private void fluido(Canvas k, float w, float h) {
        if (m.ancho == 0) return;
        if (lienzo == null || lienzo.getWidth() != m.ancho || lienzo.getHeight() != m.alto) { lienzo = Bitmap.createBitmap(m.ancho, m.alto, Bitmap.Config.ARGB_8888); puntos = new int[m.ancho * m.alto]; }
        m.colorear(puntos); lienzo.setPixels(puntos, 0, m.ancho, 0, 0, m.ancho, m.alto);
        p.reset(); p.setFilterBitmap(true); destino.set(0, 0, w, h); k.drawBitmap(lienzo, null, destino, p);
    }

    private void rotulo(Canvas k, float w, float h, float d) {
        double t = m.seg - desdeRotulo;
        if (titulo.isEmpty() || t < 0 || t > 5.5) return;
        int a = (int) (255 * Math.max(0, Math.min(1, t < 0.5 ? t * 2 : t > 4.5 ? 5.5 - t : 1)));
        p.reset(); p.setAntiAlias(true); p.setTextAlign(Paint.Align.CENTER); p.setTypeface(android.graphics.Typeface.DEFAULT_BOLD); p.setTextSize(22 * d);
        k.translate(t < 0.5 ? (float) (1 - t * 2) * -40 * d : 0, 0); String x = Vidrio.corta(titulo, p, w - 48 * d); p.setColor(Tono.alfa(0xff000000, a * 3 / 4)); k.drawText(x, w / 2 + d, h - 62 * d + 1.5f * d, p); p.setColor(Tono.alfa(0xffffffff, a)); k.drawText(x, w / 2, h - 62 * d, p);
        p.setTypeface(android.graphics.Typeface.DEFAULT); p.setTextSize(16 * d); x = Vidrio.corta(detalle, p, w - 48 * d); p.setColor(Tono.alfa(0xff000000, a * 3 / 4)); k.drawText(x, w / 2 + d, h - 36 * d + 1.5f * d, p); p.setColor(Tono.alfa(Tono.mezcla(Tono.t.acento2, 0xffffffff, 0.4f), a)); k.drawText(x, w / 2, h - 36 * d, p);
    }
}
