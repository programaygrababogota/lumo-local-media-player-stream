// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import android.animation.ValueAnimator;
import android.content.Context;
import android.graphics.Bitmap;
import android.graphics.Canvas;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RadialGradient;
import android.graphics.RectF;
import android.graphics.Shader;
import android.graphics.drawable.Drawable;
import android.graphics.ColorFilter;
import android.graphics.PixelFormat;
import android.view.MotionEvent;
import android.view.View;

/** Botones, pantalla luminosa y superficies de vidrio dibujados a mano. */
final class Vidrio {
    private Vidrio() {}
    /** Con ahorro de batería nada se mueve por su cuenta. */
    static boolean quieto;
    static final int PLAY = 0, PAUSA = 1, ANTERIOR = 2, SIGUIENTE = 3, ALEATORIO = 4, REPETIR = 5, REPETIR_UNA = 6, BAJAR = 7, LISTA = 8, ERROR = 9, ESPERA = 10, MENU = 11, ATRAS = 12, COLA = 13, BUSCAR = 14, DISCO = 15, CERRAR = 16, ADELANTE = 17, AMPLIAR = 18, DETENER = 19, VOLUMEN = 20, MUDO = 21, ECUALIZADOR = 22, AJUSTES = 23, CABLE = 24, RED = 25, EQUIPO = 26, PINCEL = 27, BATERIA = 28, SINCRONIZAR = 29, CARPETA = 30, BASURA = 31, TEXTO = 32, NOTA = 33, APAGADO = 34, MANO = 35;
    /** Otros dibujos de las marcas de una fila, además de los estados de descarga. */
    static final int MARCA_MAS = -2, MARCA_VACIA = -3, MARCA_PUESTA = -4;

    static void icono(Canvas k, int i, RectF r, int color, Paint p) {
        k.save(); k.translate(r.left, r.top); k.scale(r.width() / 24, r.height() / 24);
        p.reset(); p.setAntiAlias(true); p.setColor(color); p.setStrokeWidth(2.2f); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeJoin(Paint.Join.ROUND);
        Path a = new Path();
        switch (i) {
            case PLAY: poli(a, 7, 4, 20, 12, 7, 20); k.drawPath(a, p); break;
            case PAUSA: k.drawRoundRect(6, 4, 10.5f, 20, 1, 1, p); k.drawRoundRect(13.5f, 4, 18, 20, 1, 1, p); break;
            case ANTERIOR: k.drawRect(4, 6, 6.6f, 18, p); poli(a, 13, 6, 7, 12, 13, 18); poli(a, 20, 6, 14, 12, 20, 18); k.drawPath(a, p); break;
            case SIGUIENTE: k.drawRect(17.4f, 6, 20, 18, p); poli(a, 11, 6, 17, 12, 11, 18); poli(a, 4, 6, 10, 12, 4, 18); k.drawPath(a, p); break;
            case ALEATORIO: p.setStyle(Paint.Style.STROKE); linea(a, 3, 7, 8, 7, 15, 17, 20, 17); linea(a, 3, 17, 8, 17, 10, 14.2f); linea(a, 12.8f, 10, 15, 7, 20, 7); linea(a, 17.5f, 4.5f, 20, 7, 17.5f, 9.5f); linea(a, 17.5f, 14.5f, 20, 17, 17.5f, 19.5f); k.drawPath(a, p); break;
            case REPETIR: case REPETIR_UNA: p.setStyle(Paint.Style.STROKE); a.moveTo(4, 12); a.quadTo(4, 7, 9, 7); a.lineTo(19, 7); a.moveTo(20, 12); a.quadTo(20, 17, 15, 17); a.lineTo(5, 17); linea(a, 16.5f, 4.5f, 19, 7, 16.5f, 9.5f); linea(a, 7.5f, 14.5f, 5, 17, 7.5f, 19.5f); if (i == REPETIR_UNA) linea(a, 11, 11, 12.5f, 10, 12.5f, 14.2f); k.drawPath(a, p); break;
            case BAJAR: p.setStyle(Paint.Style.STROKE); linea(a, 12, 4, 12, 15); linea(a, 7, 10.5f, 12, 15.5f, 17, 10.5f); linea(a, 5, 20, 19, 20); k.drawPath(a, p); break;
            case LISTA: p.setStyle(Paint.Style.STROKE); linea(a, 5, 12.5f, 10, 17.5f, 19, 7); k.drawPath(a, p); break;
            case ERROR: p.setStyle(Paint.Style.STROKE); linea(a, 12, 5, 12, 13.5f); k.drawPath(a, p); p.setStyle(Paint.Style.FILL); k.drawCircle(12, 18.5f, 1.6f, p); break;
            case ESPERA: p.setStyle(Paint.Style.STROKE); k.drawCircle(12, 12, 8, p); linea(a, 12, 7.5f, 12, 12, 15, 14); k.drawPath(a, p); break;
            case MENU: k.drawCircle(12, 5, 2, p); k.drawCircle(12, 12, 2, p); k.drawCircle(12, 19, 2, p); break;
            case ATRAS: p.setStyle(Paint.Style.STROKE); linea(a, 15, 5, 8, 12, 15, 19); k.drawPath(a, p); break;
            case ADELANTE: p.setStyle(Paint.Style.STROKE); linea(a, 9, 5, 16, 12, 9, 19); k.drawPath(a, p); break;
            case AMPLIAR: p.setStyle(Paint.Style.STROKE); linea(a, 9, 4, 4, 4, 4, 9); linea(a, 15, 4, 20, 4, 20, 9); linea(a, 9, 20, 4, 20, 4, 15); linea(a, 15, 20, 20, 20, 20, 15); k.drawPath(a, p); break;
            case COLA: p.setStyle(Paint.Style.STROKE); linea(a, 4, 7, 20, 7); linea(a, 4, 12, 20, 12); linea(a, 4, 17, 12, 17); k.drawPath(a, p); break;
            case BUSCAR: p.setStyle(Paint.Style.STROKE); k.drawCircle(10.5f, 10.5f, 6, p); linea(a, 15, 15, 20, 20); k.drawPath(a, p); break;
            case DISCO: p.setStyle(Paint.Style.STROKE); k.drawCircle(12, 12, 9, p); p.setStyle(Paint.Style.FILL); k.drawCircle(12, 12, 3, p); break;
            case DETENER: k.drawRoundRect(5.5f, 5.5f, 18.5f, 18.5f, 1.5f, 1.5f, p); break;
            case VOLUMEN: case MUDO: poli(a, 3, 9, 7, 9, 12, 4.5f, 12, 19.5f, 7, 15, 3, 15); k.drawPath(a, p); p.setStyle(Paint.Style.STROKE); a.reset(); if (i == MUDO) { linea(a, 15.5f, 9.5f, 20.5f, 14.5f); linea(a, 20.5f, 9.5f, 15.5f, 14.5f); } else { a.moveTo(15, 9); a.quadTo(17.4f, 12, 15, 15); a.moveTo(17.6f, 6.4f); a.quadTo(22, 12, 17.6f, 17.6f); } k.drawPath(a, p); break;
            case ECUALIZADOR: p.setStyle(Paint.Style.STROKE); linea(a, 6, 4, 6, 20); linea(a, 12, 4, 12, 20); linea(a, 18, 4, 18, 20); k.drawPath(a, p); p.setStyle(Paint.Style.FILL); k.drawCircle(6, 14, 2.6f, p); k.drawCircle(12, 8, 2.6f, p); k.drawCircle(18, 12, 2.6f, p); break;
            case AJUSTES: p.setStyle(Paint.Style.STROKE); k.drawCircle(12, 12, 3.4f, p); for (int q = 0; q < 8; q++) { double g = q * Math.PI / 4; linea(a, 12 + 6.2f * (float) Math.cos(g), 12 + 6.2f * (float) Math.sin(g), 12 + 8.8f * (float) Math.cos(g), 12 + 8.8f * (float) Math.sin(g)); } k.drawCircle(12, 12, 6.2f, p); k.drawPath(a, p); break;
            case CABLE: p.setStyle(Paint.Style.STROKE); linea(a, 12, 20, 12, 5); linea(a, 9.5f, 7, 12, 3.8f, 14.5f, 7); linea(a, 12, 16, 7, 13, 7, 10.5f); linea(a, 12, 13.5f, 17, 11, 17, 8.5f); k.drawPath(a, p); p.setStyle(Paint.Style.FILL); k.drawCircle(12, 20, 2.2f, p); k.drawCircle(7, 9.5f, 1.8f, p); k.drawRect(15.4f, 5.8f, 18.6f, 9, p); break;
            case RED: p.setStyle(Paint.Style.STROKE); a.moveTo(3.5f, 10); a.quadTo(12, 2.5f, 20.5f, 10); a.moveTo(6.8f, 13.6f); a.quadTo(12, 9, 17.2f, 13.6f); k.drawPath(a, p); p.setStyle(Paint.Style.FILL); k.drawCircle(12, 18, 2.2f, p); break;
            case EQUIPO: p.setStyle(Paint.Style.STROKE); k.drawRoundRect(3, 4, 21, 16, 1.6f, 1.6f, p); linea(a, 9, 20, 15, 20); linea(a, 12, 16, 12, 20); k.drawPath(a, p); break;
            case PINCEL: p.setStyle(Paint.Style.STROKE); linea(a, 20, 4, 11, 13); k.drawPath(a, p); p.setStyle(Paint.Style.FILL); a.reset(); a.moveTo(10.5f, 12); a.quadTo(13.5f, 14, 11.5f, 17); a.quadTo(9, 21, 3.5f, 19.5f); a.quadTo(6.5f, 18, 6.5f, 15.5f); a.quadTo(7, 12, 10.5f, 12); a.close(); k.drawPath(a, p); break;
            case BATERIA: p.setStyle(Paint.Style.STROKE); k.drawRoundRect(3, 7.5f, 18.5f, 16.5f, 2, 2, p); linea(a, 21, 10.5f, 21, 13.5f); k.drawPath(a, p); p.setStyle(Paint.Style.FILL); k.drawRect(5.5f, 10, 11.5f, 14, p); break;
            case SINCRONIZAR: p.setStyle(Paint.Style.STROKE); a.moveTo(19, 10); a.quadTo(17, 5, 12, 5); a.quadTo(7.5f, 5, 5.5f, 9); a.moveTo(5, 14); a.quadTo(7, 19, 12, 19); a.quadTo(16.5f, 19, 18.5f, 15); linea(a, 19.8f, 5, 19.2f, 10.2f, 14.2f, 9.8f); linea(a, 4.2f, 19, 4.8f, 13.8f, 9.8f, 14.2f); k.drawPath(a, p); break;
            case CARPETA: p.setStyle(Paint.Style.STROKE); poli(a, 3, 19, 3, 5, 9, 5, 11, 8, 21, 8, 21, 19); k.drawPath(a, p); break;
            case BASURA: p.setStyle(Paint.Style.STROKE); linea(a, 4, 7, 20, 7); linea(a, 9, 7, 9.6f, 4, 14.4f, 4, 15, 7); linea(a, 6, 7, 7, 20, 17, 20, 18, 7); linea(a, 10, 11, 10.3f, 16); linea(a, 14, 11, 13.7f, 16); k.drawPath(a, p); break;
            case TEXTO: p.setStyle(Paint.Style.STROKE); k.drawRoundRect(5, 3, 19, 21, 1.6f, 1.6f, p); linea(a, 8.5f, 8, 15.5f, 8); linea(a, 8.5f, 12, 15.5f, 12); linea(a, 8.5f, 16, 13, 16); k.drawPath(a, p); break;
            case NOTA: k.drawOval(4.5f, 15, 11.5f, 20.4f, p); k.drawRect(9.6f, 4.5f, 11.5f, 17.5f, p); a.moveTo(9.6f, 3.6f); a.quadTo(17, 6, 17.5f, 12); a.quadTo(15, 8.5f, 9.6f, 9); a.close(); k.drawPath(a, p); break;
            case APAGADO: p.setStyle(Paint.Style.STROKE); a.moveTo(8, 6.2f); a.quadTo(4, 8.5f, 4, 13); a.quadTo(4, 20.5f, 12, 20.5f); a.quadTo(20, 20.5f, 20, 13); a.quadTo(20, 8.5f, 16, 6.2f); linea(a, 12, 3.5f, 12, 11.5f); k.drawPath(a, p); break;
            case MANO: p.setStyle(Paint.Style.STROKE); k.drawCircle(12, 12, 8.8f, p); linea(a, 12, 11, 12, 16.5f); k.drawPath(a, p); p.setStyle(Paint.Style.FILL); k.drawCircle(12, 7.6f, 1.4f, p); break;
            case CERRAR: p.setStyle(Paint.Style.STROKE); linea(a, 6, 6, 18, 18); linea(a, 18, 6, 6, 18); k.drawPath(a, p); break;
        }
        k.restore();
    }
    /** Contorno de un panel según la silueta de la piel: curva, cápsula o esquinas cortadas. */
    static void contorno(Path a, float x, float y, float x2, float y2, float radio, int silueta) {
        a.reset();
        if (silueta == 2) { float c = radio * 0.95f; a.moveTo(x + c, y); a.lineTo(x2 - c, y); a.lineTo(x2, y + c); a.lineTo(x2, y2 - c); a.lineTo(x2 - c, y2); a.lineTo(x + c, y2); a.lineTo(x, y2 - c); a.lineTo(x, y + c); a.close(); }
        else { float r = silueta == 1 ? radio * 1.9f : radio; a.addRoundRect(new RectF(x, y, x2, y2), r, r, Path.Direction.CW); }
    }
    private static Bitmap cepillado;
    /** Metal cepillado: vetas horizontales, iguales a las del computador. */
    static Bitmap textura() {
        if (cepillado != null) return cepillado;
        int w = 256, h = 128; int[] l = new int[w * h]; java.util.Random g = new java.util.Random(11);
        for (int y = 0; y < h; y++) {
            double v = 0; int tono = g.nextInt(26);
            for (int x = 0; x < w; x++) { v = v * 0.93 + (g.nextInt(100) - 50) * 0.07; int a = Math.max(0, Math.min(40, (int) (tono + v * 1.4))); l[y * w + x] = y % 2 != 0 ? a << 24 | 0xffffff : a / 2 << 24; }
        }
        Bitmap b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); b.setPixels(l, 0, w, 0, 0, w, h);
        return cepillado = b;
    }
    private static void poli(Path a, float... v) { a.moveTo(v[0], v[1]); for (int i = 2; i < v.length; i += 2) a.lineTo(v[i], v[i + 1]); a.close(); }
    private static void linea(Path a, float... v) { a.moveTo(v[0], v[1]); for (int i = 2; i < v.length; i += 2) a.lineTo(v[i], v[i + 1]); }

    static void esfera(Canvas k, float cx, float cy, float r, int base, float brillo, Paint p) {
        Tono t = Tono.t;
        p.reset(); p.setAntiAlias(true);
        if (brillo > 0.01f) { p.setShader(new RadialGradient(cx, cy, r * 1.25f, new int[]{Tono.alfa(t.acento2, (int) (190 * brillo)), Tono.alfa(t.acento2, (int) (190 * brillo)), Tono.alfa(t.acento2, 0)}, new float[]{0, 0.78f, 1}, Shader.TileMode.CLAMP)); k.drawCircle(cx, cy, r * 1.25f, p); }
        p.setShader(new LinearGradient(0, cy - r, 0, cy + r, new int[]{Tono.mezcla(t.filo, 0xffffffff, 0.4f), Tono.mezcla(t.medio, 0xffffffff, 0.25f), Tono.mezcla(t.bajo, 0xff000000, 0.35f)}, null, Shader.TileMode.CLAMP)); k.drawCircle(cx, cy, r, p);
        p.setShader(null); p.setColor(t.borde); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(Math.max(1, r * 0.03f)); k.drawCircle(cx, cy, r, p); p.setStyle(Paint.Style.FILL); p.setColor(0xff000000);
        float q = r * 0.88f;
        p.setShader(new RadialGradient(cx, cy + q * 0.75f, q * 1.7f, new int[]{Tono.mezcla(base, 0xffffffff, 0.45f + 0.2f * brillo), base, Tono.mezcla(base, 0xff000000, 0.45f)}, new float[]{0, 0.45f, 1}, Shader.TileMode.CLAMP)); k.drawCircle(cx, cy, q, p);
        p.setShader(new LinearGradient(0, cy - q * 0.95f, 0, cy + q * 0.07f, 0xe0ffffff, 0x12ffffff, Shader.TileMode.CLAMP)); k.drawOval(cx - q * 0.74f, cy - q * 0.95f, cx + q * 0.74f, cy + q * 0.07f, p);
        p.setShader(null);
    }

    static String corta(String s, Paint p, float w) { return android.text.TextUtils.ellipsize(s, new android.text.TextPaint(p), w, android.text.TextUtils.TruncateAt.END).toString(); }

    static class Boton extends View {
        private int icono; private final boolean esfera; private boolean acento; private float brillo; private final Paint p = new Paint(); private final RectF r = new RectF();
        Boton(Context c, int icono, boolean esfera, String nombre) { super(c); this.icono = icono; this.esfera = esfera; setContentDescription(nombre); setClickable(true); setFocusable(true); }
        void poner(int i, boolean a, String nombre) { if (nombre != null) setContentDescription(nombre); if (i != icono || a != acento) { icono = i; acento = a; invalidate(); } }
        @Override public boolean onTouchEvent(MotionEvent e) {
            if (e.getActionMasked() == MotionEvent.ACTION_DOWN) animar(1); else if (e.getActionMasked() == MotionEvent.ACTION_UP || e.getActionMasked() == MotionEvent.ACTION_CANCEL) animar(0);
            return super.onTouchEvent(e);
        }
        private void animar(float a) { if (quieto) { brillo = a; invalidate(); return; } ValueAnimator v = ValueAnimator.ofFloat(brillo, a); v.setDuration(a > 0 ? 70 : 260); v.addUpdateListener(new ValueAnimator.AnimatorUpdateListener() { @Override public void onAnimationUpdate(ValueAnimator x) { brillo = (Float) x.getAnimatedValue(); invalidate(); } }); v.start(); }
        @Override protected void onDraw(Canvas k) {
            float w = getWidth(), h = getHeight(), l = Math.min(w, h), cx = w / 2, cy = h / 2;
            if (esfera) {
                esfera(k, cx, cy, l * 0.4f, acento ? Tono.t.acento : Tono.mezcla(Tono.t.medio, Tono.t.acento, 0.25f), brillo, p);
                float q = l * 0.18f; r.set(cx - q, cy - q, cx + q, cy + q); icono(k, icono, r, 0xffffffff, p);
            } else {
                if (brillo > 0) { p.reset(); p.setAntiAlias(true); p.setColor(Tono.alfa(Tono.t.acento2, (int) (90 * brillo))); k.drawCircle(cx, cy, l * 0.45f, p); }
                float q = l * 0.25f; r.set(cx - q, cy - q, cx + q, cy + q); icono(k, icono, r, acento ? Tono.t.marca : Tono.t.rotulo, p);
            }
        }
    }

    /** Estado de una canción en las listas: por bajar, en cola, bajando, lista o con error. */
    static class Marca extends View {
        private int estado = -1, por; private final Paint p = new Paint(); private final RectF r = new RectF();
        Marca(Context c) { super(c); setClickable(true); }
        void poner(int e, int porcentaje) { if (e != estado || porcentaje != por) { estado = e; por = porcentaje; setContentDescription(e == MARCA_MAS ? "Opciones" : e == MARCA_VACIA ? "Sin elegir" : e == MARCA_PUESTA ? "Elegido" : e == Base.LISTA ? "Ya está en este celular" : e == Base.PENDIENTE ? "En espera" : e == Base.BAJANDO ? "Descargando" : e == Base.FALLIDA ? "Reintentar la descarga" : "Descargar"); invalidate(); } }
        @Override protected void onDraw(Canvas k) {
            float cx = getWidth() / 2f, cy = getHeight() / 2f, d = getResources().getDisplayMetrics().density, q = 10 * d;
            r.set(cx - q, cy - q, cx + q, cy + q);
            if (estado == Base.BAJANDO) {
                p.reset(); p.setAntiAlias(true); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(2.5f * d); p.setColor(Tono.alfa(Tono.t.tenue, 90)); k.drawOval(r, p); p.setColor(Tono.t.marca); k.drawArc(r, -90, 3.6f * por, false, p);
            } else if (estado == MARCA_VACIA || estado == MARCA_PUESTA) {
                Tono t = Tono.t; r.inset(-d, -d);
                p.reset(); p.setAntiAlias(true); p.setColor(t.tenue); k.drawRoundRect(r, 5 * d, 5 * d, p); r.inset(1.2f * d, 1.2f * d); p.setColor(t.ledFondo); k.drawRoundRect(r, 4 * d, 4 * d, p);
                if (estado == MARCA_PUESTA) { p.setShader(new LinearGradient(0, r.top, 0, r.bottom, Tono.mezcla(t.acento, 0xffffffff, 0.4f), t.acento, Shader.TileMode.CLAMP)); k.drawRoundRect(r, 4 * d, 4 * d, p); r.inset(2.5f * d, 2.5f * d); icono(k, LISTA, r, 0xffffffff, p); }
            } else icono(k, estado == MARCA_MAS ? MENU : estado == Base.LISTA ? LISTA : estado == Base.PENDIENTE ? ESPERA : estado == Base.FALLIDA ? ERROR : BAJAR, r, estado == Base.LISTA ? Tono.t.marca : estado == Base.FALLIDA ? 0xffff7a6b : Tono.t.tenue, p);
        }
    }

    static class Caratula extends View {
        private Bitmap b; private final Paint p = new Paint(); private final RectF r = new RectF(); private final Path c = new Path(); private final boolean reflejo;
        Caratula(Context x, boolean reflejo) { super(x); this.reflejo = reflejo; }
        void poner(Bitmap n) { if (n != b) { b = n; invalidate(); } }
        @Override protected void onDraw(Canvas k) {
            float w = getWidth(), h = getHeight(), l = reflejo ? Math.min(w * 0.92f, h / 1.22f) : Math.min(w, h), x = (w - l) / 2, y = 0, d = l * 0.02f;
            Tono t = Tono.t;
            r.set(x, y, x + l, y + l);
            cuadro(k, l, t, d);
            if (reflejo) {
                int s = k.saveLayer(0, l, w, h, null);
                k.scale(1, -1, 0, l + 2); cuadro(k, l, t, d); k.scale(1, -1, 0, l + 2);
                p.reset(); p.setXfermode(new android.graphics.PorterDuffXfermode(android.graphics.PorterDuff.Mode.DST_IN)); p.setShader(new LinearGradient(0, l, 0, h, 0x55000000, 0, Shader.TileMode.CLAMP)); k.drawRect(0, l, w, h, p);
                k.restoreToCount(s);
            }
        }
        private void cuadro(Canvas k, float l, Tono t, float d) {
            k.save(); c.reset(); c.addRoundRect(r, d, d, Path.Direction.CW); k.clipPath(c);
            p.reset(); p.setAntiAlias(true); p.setFilterBitmap(true);
            if (b != null) k.drawBitmap(b, null, r, p);
            else { p.setShader(new LinearGradient(r.left, r.top, r.right, r.bottom, Tono.mezcla(t.medio, 0xffffffff, 0.25f), Tono.mezcla(t.bajo, 0xff000000, 0.2f), Shader.TileMode.CLAMP)); k.drawRect(r, p); float q = l * 0.25f; icono(k, DISCO, new RectF(r.centerX() - q, r.centerY() - q, r.centerX() + q, r.centerY() + q), 0x88ffffff, p); }
            c.reset(); c.moveTo(r.left, r.top); c.lineTo(r.right, r.top); c.lineTo(r.right, r.top + l * 0.12f); c.quadTo(r.centerX(), r.top + l * 0.35f, r.left, r.top + l * 0.6f); c.close();
            p.reset(); p.setAntiAlias(true); p.setShader(new LinearGradient(0, r.top, 0, r.top + l * 0.6f, 0x50ffffff, 0x08ffffff, Shader.TileMode.CLAMP)); k.drawPath(c, p);
            k.restore();
        }
    }

    /** Barra de avance que se puede arrastrar. */
    static class Avance extends View {
        interface Salto { void a(float f); }
        private float f; private boolean arrastra; private final Paint p = new Paint(); private final Salto s;
        Avance(Context c, Salto s) { super(c); this.s = s; setContentDescription("Posición de la canción"); }
        void poner(float x) { if (!arrastra && x != f) { f = Math.max(0, Math.min(1, x)); invalidate(); } }
        @Override public boolean onTouchEvent(MotionEvent e) {
            float m = 14 * getResources().getDisplayMetrics().density;
            f = Math.max(0, Math.min(1, (e.getX() - m) / Math.max(1, getWidth() - 2 * m)));
            int a = e.getActionMasked();
            if (a == MotionEvent.ACTION_DOWN) { arrastra = true; getParent().requestDisallowInterceptTouchEvent(true); }
            if (a == MotionEvent.ACTION_UP) { arrastra = false; s.a(f); } else if (a == MotionEvent.ACTION_CANCEL) arrastra = false;
            invalidate(); return true;
        }
        @Override protected void onDraw(Canvas k) {
            float d = getResources().getDisplayMetrics().density, m = 14 * d, w = getWidth() - 2 * m, cy = getHeight() / 2f, x = m + f * w; Tono t = Tono.t;
            p.reset(); p.setAntiAlias(true); p.setColor(t.borde); k.drawRoundRect(m - 4 * d, cy - 5 * d, m + w + 4 * d, cy + 5 * d, 5 * d, 5 * d, p); p.setColor(t.ledFondo); k.drawRoundRect(m - 3 * d, cy - 4 * d, m + w + 3 * d, cy + 4 * d, 4 * d, 4 * d, p);
            p.setShader(new LinearGradient(0, cy - 3 * d, 0, cy + 3 * d, Tono.mezcla(t.acento2, 0xffffffff, 0.5f), t.acento, Shader.TileMode.CLAMP)); k.drawRoundRect(m - 3 * d, cy - 3 * d, x, cy + 3 * d, 3 * d, 3 * d, p);
            esfera(k, x, cy, 10 * d, t.acento, arrastra ? 1 : 0, p);
        }
    }

    /** Pantalla luminosa con dígitos de siete segmentos. */
    static class Pantalla extends View {
        private String titulo = "", detalle = "", extra = "", calidad = ""; private long pos, total, desde; private boolean mueve; private final Paint p = new Paint(); private final Path ma = new Path(); private static final int[] SEG = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
        Pantalla(Context c) { super(c); }
        void textos(String a, String b, String e) { if (!a.equals(titulo) || !b.equals(detalle) || !e.equals(extra)) { if (!a.equals(titulo)) desde = android.os.SystemClock.uptimeMillis(); titulo = a; detalle = b; extra = e; setContentDescription(a + ", " + b); invalidate(); } }
        void calidad(String s) { if (!s.equals(calidad)) { calidad = s; invalidate(); } }
        void mover(boolean m) { if (m != mueve) { mueve = m; invalidate(); } }
        void tiempo(long a, long b) { if (a / 1000 != pos / 1000 || b != total) { pos = a; total = b; invalidate(); } }
        /** Texto centrado; si no cabe, se desliza mientras suena la música. */
        private void centrado(Canvas k, String s, float y, float w, float x) {
            float l = p.measureText(s), util = w - 2 * x, d = getResources().getDisplayMetrics().density;
            if (l <= util) { p.setTextAlign(Paint.Align.CENTER); k.drawText(s, w / 2, y, p); p.setTextAlign(Paint.Align.LEFT); return; }
            if (!mueve || quieto) { k.drawText(corta(s, p, util), x, y, p); return; }
            long t = android.os.SystemClock.uptimeMillis() - desde - 1500; // espera antes de empezar a moverse
            float vuelta = l + 40 * d, q = t <= 0 ? 0 : t * 0.03f * d % vuelta;
            k.save(); k.clipRect(x, 0, w - x, getHeight()); k.drawText(s, x - q, y, p); k.drawText(s, x - q + vuelta, y, p); k.restore();
            if (isShown()) postInvalidateDelayed(t <= 0 ? -t + 1 : 25);
        }
        @Override protected void onDraw(Canvas k) {
            Tono t = Tono.t; float d = getResources().getDisplayMetrics().density, w = getWidth(), h = getHeight(), r = 10 * d, x = 14 * d;
            p.reset(); p.setAntiAlias(true); p.setColor(t.borde); contorno(ma, 0, 0, w, h, r, t.silueta); k.drawPath(ma, p); contorno(ma, d, d, w - d, h - d, r, t.silueta);
            p.setShader(new LinearGradient(0, 0, 0, h, Tono.mezcla(t.ledFondo, 0xff000000, 0.35f), Tono.mezcla(t.ledFondo, t.led, 0.14f), Shader.TileMode.CLAMP)); k.drawPath(ma, p); p.setShader(null);
            p.setColor(t.led); p.setTypeface(android.graphics.Typeface.DEFAULT_BOLD); p.setTextSize(16 * d); centrado(k, titulo, 26 * d, w, x);
            p.setTypeface(android.graphics.Typeface.DEFAULT); p.setTextSize(13 * d); p.setColor(Tono.alfa(t.led, 190)); centrado(k, detalle, 45 * d, w, x);
            digitos(k, Cancion.tiempo(pos), x, h - 38 * d, 26 * d, t.led);
            p.reset(); p.setAntiAlias(true); p.setTextSize(12 * d); p.setTextAlign(Paint.Align.RIGHT); p.setColor(Tono.alfa(t.led, 190)); k.drawText(Cancion.tiempo(total), w - x, h - 28 * d, p); k.drawText(extra, w - x, h - 12 * d, p); if (!calidad.isEmpty() && w > 250 * d) { p.setTextSize(11 * d); k.drawText(corta(calidad, p, w * 0.58f), w - x, h - 43 * d, p); }
            Path v = new Path(); v.moveTo(4 * d, 4 * d); v.lineTo(w - 4 * d, 4 * d); v.quadTo(w / 2, h * 0.3f, 4 * d, h * 0.45f); v.close(); p.setColor(0x12ffffff); k.save(); k.clipPath(ma); k.drawPath(v, p); k.restore();
        }
        private void digitos(Canvas k, String s, float x, float y, float h, int c) {
            float w = h * 0.54f, g = h * 0.1f; p.reset(); p.setAntiAlias(true); p.setStrokeCap(Paint.Cap.ROUND); p.setStrokeWidth(g);
            k.save(); k.translate(0, y); k.skew(-0.09f, 0); k.translate(h * 0.09f, 0);
            for (char ch : s.toCharArray()) {
                if (ch == ':') { p.setColor(c); k.drawCircle(x + g, h * 0.3f, g * 0.7f, p); k.drawCircle(x + g, h * 0.7f, g * 0.7f, p); x += g * 3; continue; }
                int m = SEG[ch - '0']; float a = g / 2, b = h / 2, e = h - g / 2, l = x + g / 2, q = x + w - g / 2, o = g * 0.9f;
                float[][] v = {{l + o, a, q - o, a}, {q, a + o, q, b - o}, {q, b + o, q, e - o}, {l + o, e, q - o, e}, {l, b + o, l, e - o}, {l, a + o, l, b - o}, {l + o, b, q - o, b}};
                for (int i = 0; i < 7; i++) { p.setColor((m >> i & 1) != 0 ? c : Tono.alfa(c, 24)); k.drawLine(v[i][0], v[i][1], v[i][2], v[i][3], p); }
                x += w + g * 1.2f;
            }
            k.restore();
        }
    }

    /** Fondo con brillo superior; radio en píxeles. */
    static class Fondo extends Drawable {
        private final int[] c; private final float radio; private final boolean brillo; private final int borde; private final Paint p = new Paint(); private final RectF r = new RectF();
        Fondo(int arriba, int medio, int abajo, int borde, float radio, boolean brillo) { c = new int[]{arriba, medio, abajo}; this.borde = borde; this.radio = radio; this.brillo = brillo; }
        @Override public void draw(Canvas k) {
            r.set(getBounds());
            p.reset(); p.setAntiAlias(true); p.setShader(new LinearGradient(0, r.top, 0, r.bottom, c, null, Shader.TileMode.CLAMP)); k.drawRoundRect(r, radio, radio, p);
            if (brillo) { p.setShader(new LinearGradient(0, r.top, 0, r.centerY(), 0x78ffffff, 0x18ffffff, Shader.TileMode.CLAMP)); k.drawRoundRect(r.left + 2, r.top + 2, r.right - 2, r.centerY(), radio, radio, p); }
            if (borde != 0) { p.reset(); p.setAntiAlias(true); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(2); p.setColor(borde); r.inset(1, 1); k.drawRoundRect(r, radio, radio, p); }
        }
        @Override public void setAlpha(int a) { }
        @Override public void setColorFilter(ColorFilter f) { }
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }

    /** Hueco donde van las listas, con la silueta de la piel. */
    static class Hueco extends Drawable {
        private final float d; private final Paint p = new Paint(); private final Path c = new Path();
        Hueco(float d) { this.d = d; }
        @Override public void draw(Canvas k) {
            Tono t = Tono.t; RectF r = new RectF(getBounds()); float q = 11 * d;
            p.reset(); p.setAntiAlias(true); contorno(c, r.left, r.top, r.right, r.bottom, q, t.silueta); p.setColor(Tono.alfa(0xffffffff, 70)); k.drawPath(c, p);
            contorno(c, r.left, r.top, r.right, r.bottom - d, q, t.silueta); p.setColor(t.borde); k.drawPath(c, p);
            contorno(c, r.left + d, r.top + d, r.right - d, r.bottom - 2 * d, q, t.silueta);
            p.setShader(new LinearGradient(0, r.top, 0, r.bottom, new int[]{Tono.mezcla(t.panel, 0xff000000, t.claro() ? 0.1f : 0.35f), t.panel, t.panelAlto}, new float[]{0, Math.min(0.4f, 24 * d / Math.max(1, r.height())), 1}, Shader.TileMode.CLAMP)); k.drawPath(c, p);
        }
        @Override public void setAlpha(int a) { }
        @Override public void setColorFilter(ColorFilter f) { }
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }

    /** Píldora de vidrio partida por la mitad, como las secciones y los botones del computador. */
    static class Pildora extends Drawable {
        private final int base; private final float d; private final Paint p = new Paint();
        Pildora(int base, float d) { this.base = base; this.d = d; }
        @Override public void draw(Canvas k) {
            RectF r = new RectF(getBounds()); float q = Tono.t.silueta == 2 ? 7 * d : r.height() / 2;
            p.reset(); p.setAntiAlias(true); p.setColor(Tono.t.borde); k.drawRoundRect(r, q, q, p); r.inset(d, d);
            p.setShader(new LinearGradient(0, r.top, 0, r.bottom, new int[]{Tono.mezcla(base, 0xffffffff, 0.55f), Tono.mezcla(base, 0xffffffff, 0.12f), Tono.mezcla(base, 0xff000000, 0.16f), Tono.mezcla(base, 0xffffffff, 0.2f)}, new float[]{0, 0.48f, 0.5f, 1}, Shader.TileMode.CLAMP)); k.drawRoundRect(r, q, q, p);
            p.reset(); p.setAntiAlias(true); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(d); p.setColor(0x5fffffff); r.inset(d / 2, d / 2); k.drawRoundRect(r, q, q, p);
        }
        @Override public void setAlpha(int a) { }
        @Override public void setColorFilter(ColorFilter f) { }
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }

    /** El cuerpo del programa: degradado, metal, brillo del título y la cubierta que sube en curva alrededor del botón de reproducir. */
    static class Cuerpo extends Drawable {
        private final float d, titulo; private float borde, cx, cy, radio, plano, ancho; private final Paint p = new Paint(); private final Path c = new Path();
        Cuerpo(float d, float titulo) { this.d = d; this.titulo = titulo; }
        /** «borde»: dónde empieza la cubierta, desde arriba (cero: no hay). El resto ubica el botón. */
        void cubierta(float borde, float cx, float cy, float radio, float plano, float ancho) { if (borde == this.borde && cx == this.cx && cy == this.cy && radio == this.radio) return; this.borde = borde; this.cx = cx; this.cy = cy; this.radio = radio; this.plano = plano; this.ancho = ancho; invalidateSelf(); }
        @Override public void draw(Canvas k) {
            Tono t = Tono.t; float w = getBounds().width(), h = getBounds().height(); if (w <= 0 || h <= 0) return;
            float q = borde > 0 ? Math.max(0.2f, Math.min(0.95f, borde / h)) : 1, ti = Math.min(q * 0.4f, titulo / h);
            p.reset();
            p.setShader(borde > 0 ? new LinearGradient(0, 0, 0, h, new int[]{t.alto, t.medio, Tono.mezcla(t.medio, t.bajo, 0.45f), Tono.mezcla(t.medio, t.alto, 0.25f), t.medio, t.bajo}, new float[]{0, ti, q * 0.6f, q, q + (1 - q) * 0.35f, 1}, Shader.TileMode.CLAMP)
                : new LinearGradient(0, 0, 0, h, new int[]{t.alto, t.medio, Tono.mezcla(t.medio, t.bajo, 0.45f), t.bajo}, new float[]{0, ti, 0.65f, 1}, Shader.TileMode.CLAMP));
            k.drawRect(0, 0, w, h, p);
            if (t.metal) {
                p.reset(); android.graphics.BitmapShader s = new android.graphics.BitmapShader(textura(), Shader.TileMode.REPEAT, Shader.TileMode.REPEAT);
                p.setShader(s); p.setAlpha(t.claro() ? 230 : 153); k.save(); k.scale(d * 0.75f, d * 0.75f); k.drawRect(0, 0, w / (d * 0.75f), h / (d * 0.75f), p); k.restore();
            }
            // Brillo de la barra de título
            c.reset(); c.moveTo(0, 0); c.lineTo(w, 0); c.lineTo(w, titulo * 0.42f); c.cubicTo(w * 0.7f, titulo * 0.62f, w * 0.3f, titulo * 0.4f, 0, titulo * 0.66f); c.close();
            p.reset(); p.setAntiAlias(true); p.setShader(new LinearGradient(0, 0, 0, titulo * 0.66f, 0x80ffffff, 0x20ffffff, Shader.TileMode.CLAMP)); k.drawPath(c, p);
            if (borde <= 0) return;
            float y = borde + 8 * d, s = ancho - plano; curva(w, y, s);
            c.lineTo(w + 2, h + 2); c.lineTo(-2, h + 2); c.close();
            int z0 = Tono.alfa(Tono.mezcla(t.alto, 0xffffffff, 0.1f), 107), z1 = Tono.alfa(t.bajo, 140);
            p.reset(); p.setAntiAlias(true); p.setShader(new LinearGradient(0, borde, 0, h, new int[]{z0, Tono.mezcla(z0, z1, 0.6f), z1}, new float[]{0, 0.35f, 1}, Shader.TileMode.CLAMP)); k.drawPath(c, p);
            p.reset(); p.setAntiAlias(true); p.setStyle(Paint.Style.STROKE); p.setStrokeWidth(Math.max(1, d)); p.setColor(0x5a000000); curva(w, y, s); k.drawPath(c, p); k.save(); k.translate(0, d); p.setColor(0x5fffffff); k.drawPath(c, p); k.restore();
            // Aro oscuro donde descansa el botón
            if (radio > 0) { p.reset(); p.setAntiAlias(true); p.setShader(new RadialGradient(cx, cy, radio * 1.32f, new int[]{0x6e000000, 0x6e000000, 0}, new float[]{0, 0.7f, 1}, Shader.TileMode.CLAMP)); k.drawCircle(cx, cy + d, radio * 1.32f, p); }
        }
        private void curva(float w, float y, float s) { c.reset(); c.moveTo(-2, y); c.lineTo(cx - ancho, y); c.cubicTo(cx - ancho + s * 0.55f, y, cx - ancho + s * 0.6f, borde, cx - plano, borde); c.lineTo(cx + plano, borde); c.cubicTo(cx + ancho - s * 0.6f, borde, cx + ancho - s * 0.55f, y, cx + ancho, y); c.lineTo(Math.max(w, cx + ancho) + 2, y); }
        @Override public void setAlpha(int a) { }
        @Override public void setColorFilter(ColorFilter f) { }
        @Override public int getOpacity() { return PixelFormat.OPAQUE; }
    }

    /** Muestra de una piel para elegirla viéndola. */
    static class Muestra extends View {
        private final Tono t; private final Paint p = new Paint(); private final Path c = new Path(); private final boolean activa;
        Muestra(Context x, Tono t, boolean activa) { super(x); this.t = t; this.activa = activa; setClickable(true); setFocusable(true); setContentDescription("Piel " + t.nombre + (activa ? ", en uso" : "")); }
        @Override protected void onDraw(Canvas k) {
            float d = getResources().getDisplayMetrics().density, w = getWidth(), h = getHeight(), b = h - 26 * d, m = 5 * d;
            p.reset(); p.setAntiAlias(true); contorno(c, m, m, w - m, b, 10 * d, t.silueta);
            p.setShader(new LinearGradient(0, m, 0, b, new int[]{t.alto, t.medio, t.bajo}, null, Shader.TileMode.CLAMP)); k.drawPath(c, p); p.setShader(null);
            k.save(); k.clipPath(c);
            if (t.metal) { p.setShader(new android.graphics.BitmapShader(textura(), Shader.TileMode.REPEAT, Shader.TileMode.REPEAT)); p.setAlpha(t.claro() ? 230 : 153); k.drawRect(0, 0, w, h, p); p.setShader(null); p.setAlpha(255); }
            p.setColor(t.ledFondo); k.drawRoundRect(m + 10 * d, m + 9 * d, w - m - 10 * d, m + 35 * d, 5 * d, 5 * d, p); p.setColor(t.led);
            int[] v = {6, 12, 9, 17, 7, 13, 5, 10}; float a = (w - 2 * m - 32 * d) / v.length; for (int i = 0; i < v.length; i++) k.drawRect(m + 16 * d + i * a, m + (31 - v[i]) * d, m + 16 * d + i * a + a * 0.7f, m + 31 * d, p);
            p.setShader(new RadialGradient(w / 2, b - 10 * d, 14 * d, Tono.mezcla(t.acento, 0xffffffff, 0.5f), Tono.mezcla(t.acento, 0xff000000, 0.3f), Shader.TileMode.CLAMP)); k.drawCircle(w / 2, b - 15 * d, 10 * d, p); p.setShader(null); k.restore();
            p.setStyle(Paint.Style.STROKE); p.setStrokeWidth((activa ? 3 : 1) * d); p.setColor(activa ? 0xffffffff : t.filo); k.drawPath(c, p); p.setStyle(Paint.Style.FILL);
            p.setColor(0xffffffff); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(13 * d); if (activa) p.setTypeface(android.graphics.Typeface.DEFAULT_BOLD); k.drawText(t.nombre, w / 2, h - 8 * d, p);
        }
    }

    /** Interruptor de vidrio: se desliza y se enciende como una luz. */
    static class Interruptor extends View {
        interface Cambio { void a(boolean si); }
        private boolean si; private float f; private final Cambio c; private final Paint p = new Paint(); private final RectF r = new RectF();
        Interruptor(Context x, boolean si, String nombre, Cambio c) { super(x); this.si = si; f = si ? 1 : 0; this.c = c; setContentDescription(nombre); setClickable(true); setFocusable(true); }
        boolean activo() { return si; }
        void alternar() { poner(!si); if (c != null) c.a(si); }
        void poner(boolean n) {
            if (n == si) return;
            si = n; final float fin = n ? 1 : 0;
            if (quieto || !isShown()) { f = fin; invalidate(); return; }
            ValueAnimator v = ValueAnimator.ofFloat(f, fin); v.setDuration(160); v.addUpdateListener(new ValueAnimator.AnimatorUpdateListener() { @Override public void onAnimationUpdate(ValueAnimator x) { f = (Float) x.getAnimatedValue(); invalidate(); } }); v.start();
        }
        @Override public boolean performClick() { super.performClick(); alternar(); return true; }
        @Override public void onInitializeAccessibilityNodeInfo(android.view.accessibility.AccessibilityNodeInfo n) { super.onInitializeAccessibilityNodeInfo(n); n.setClassName("android.widget.Switch"); n.setCheckable(true); n.setChecked(si); }
        @Override protected void onDraw(Canvas k) {
            Tono t = Tono.t; float d = getResources().getDisplayMetrics().density, w = 50 * d, h = 26 * d, x = (getWidth() - w) / 2, y = (getHeight() - h) / 2, q = t.silueta == 2 ? 6 * d : h / 2;
            p.reset(); p.setAntiAlias(true); r.set(x, y, x + w, y + h); p.setColor(Tono.alfa(0xffffffff, 60)); r.offset(0, d); k.drawRoundRect(r, q, q, p); r.offset(0, -d); p.setColor(t.borde); k.drawRoundRect(r, q, q, p); r.inset(d, d);
            p.setShader(new LinearGradient(0, r.top, 0, r.bottom, Tono.mezcla(Tono.mezcla(t.ledFondo, 0xff000000, 0.3f), Tono.mezcla(t.acento, 0xff000000, 0.35f), f), Tono.mezcla(t.ledFondo, t.acento, f), Shader.TileMode.CLAMP)); k.drawRoundRect(r, q, q, p); p.setShader(null);
            if (f > 0) { p.setColor(Tono.alfa(t.led, (int) (220 * f))); k.drawCircle(x + 13 * d, y + h / 2, 3 * d, p); p.setColor(Tono.alfa(t.led, (int) (70 * f))); k.drawCircle(x + 13 * d, y + h / 2, 6 * d, p); }
            esfera(k, x + h / 2 + f * (w - h), y + h / 2, h / 2 - d, Tono.mezcla(Tono.mezcla(t.medio, 0xff808890, 0.5f), t.acento, f), 0, p);
        }
    }

    /** Varias opciones en una sola píldora partida; la elegida se ilumina. */
    static class Opciones extends View {
        interface Cambio { void a(int i); }
        private final String[] n; private int e; private final Cambio c; private final Paint p = new Paint(); private final RectF r = new RectF();
        Opciones(Context x, String[] n, int e, Cambio c) { super(x); this.n = n; this.e = e; this.c = c; describir(); setClickable(true); setFocusable(true); }
        private void describir() { setContentDescription("Opciones: " + android.text.TextUtils.join(", ", n) + ". Elegida: " + n[e]); }
        @Override public boolean onTouchEvent(MotionEvent v) {
            if (v.getActionMasked() == MotionEvent.ACTION_UP) { elegir(Math.max(0, Math.min(n.length - 1, (int) (v.getX() * n.length / Math.max(1, getWidth()))))); return true; }
            return true;
        }
        void elegir(int i) { if (i != e) { e = i; describir(); invalidate(); c.a(i); } }
        @Override public boolean performClick() { super.performClick(); elegir((e + 1) % n.length); return true; } // con teclado o lector de pantalla
        @Override protected void onDraw(Canvas k) {
            Tono t = Tono.t; float d = getResources().getDisplayMetrics().density, w = getWidth(), h = getHeight(), q = t.silueta == 2 ? 7 * d : h / 2, a = (w - 4 * d) / n.length;
            p.reset(); p.setAntiAlias(true); r.set(0, d, w, h); p.setColor(Tono.alfa(0xffffffff, 60)); k.drawRoundRect(r, q, q, p); r.set(0, 0, w, h - d); p.setColor(t.borde); k.drawRoundRect(r, q, q, p); r.inset(d, d); p.setColor(t.ledFondo); k.drawRoundRect(r, q, q, p);
            Pildora b = new Pildora(t.acento, d); b.setBounds(Math.round(2 * d + e * a), Math.round(2 * d), Math.round(2 * d + (e + 1) * a), Math.round(h - 3 * d)); b.draw(k);
            p.reset(); p.setAntiAlias(true); p.setTextAlign(Paint.Align.CENTER); p.setTextSize(13 * d);
            for (int i = 0; i < n.length; i++) { p.setColor(i == e ? 0xffffffff : Tono.alfa(t.led, 200)); p.setTypeface(i == e ? android.graphics.Typeface.DEFAULT_BOLD : android.graphics.Typeface.DEFAULT); k.drawText(corta(n[i], p, a - 10 * d), 2 * d + (i + 0.5f) * a, h / 2 + 4 * d, p); }
        }
    }

    /** Medallón con el dibujo de cada ajuste. */
    static class Medalla extends View {
        private final int i; private final int color; private final Paint p = new Paint(); private final RectF r = new RectF();
        Medalla(Context c, int i, int color) { super(c); this.i = i; this.color = color; }
        @Override protected void onDraw(Canvas k) { float l = Math.min(getWidth(), getHeight()), cx = getWidth() / 2f, cy = getHeight() / 2f, q = l * 0.24f; esfera(k, cx, cy, l * 0.46f, color, 0, p); r.set(cx - q, cy - q, cx + q, cy + q); icono(k, i, r, 0xffffffff, p); }
    }

    /** Luz de estado: apagada, buscando o encendida. */
    static class Luz extends View {
        private int estado = -1; private final Paint p = new Paint();
        Luz(Context c) { super(c); }
        void poner(int e) { if (e != estado) { estado = e; invalidate(); } }
        @Override protected void onDraw(Canvas k) {
            Tono t = Tono.t; float d = getResources().getDisplayMetrics().density, cx = getWidth() / 2f, cy = getHeight() / 2f, q = 5.5f * d, f = estado == Enlace.CONECTADO ? 1 : estado == Enlace.BUSCANDO ? quieto ? 0.6f : 0.5f + 0.5f * (float) Math.sin(android.os.SystemClock.uptimeMillis() / 160.0) : 0;
            int c = estado == Enlace.BUSCANDO ? 0xffffb300 : t.led;
            p.reset(); p.setAntiAlias(true);
            if (f > 0) { p.setShader(new RadialGradient(cx, cy, q * 2.3f, Tono.alfa(c, (int) (150 * f)), Tono.alfa(c, 0), Shader.TileMode.CLAMP)); k.drawCircle(cx, cy, q * 2.3f, p); p.setShader(null); }
            p.setColor(Tono.mezcla(Tono.mezcla(t.ledFondo, t.led, 0.25f), c, f)); k.drawCircle(cx, cy, q, p); p.setColor(Tono.alfa(0xffffffff, (int) (50 + 120 * f))); k.drawCircle(cx - q * 0.25f, cy - q * 0.35f, q * 0.35f, p);
            if (estado == Enlace.BUSCANDO && !quieto && isShown()) postInvalidateDelayed(40);
        }
    }

    /** Fondo de pantalla luminosa, para poner textos encima. */
    static class FondoLed extends Drawable {
        private final float d; private final Paint p = new Paint(); private final Path c = new Path();
        FondoLed(float d) { this.d = d; }
        @Override public void draw(Canvas k) {
            Tono t = Tono.t; RectF r = new RectF(getBounds()); float q = 9 * d;
            p.reset(); p.setAntiAlias(true); p.setColor(Tono.alfa(0xffffffff, 60)); contorno(c, r.left, r.top + d, r.right, r.bottom, q, t.silueta); k.drawPath(c, p); p.setColor(t.borde); contorno(c, r.left, r.top, r.right, r.bottom - d, q, t.silueta); k.drawPath(c, p);
            contorno(c, r.left + d, r.top + d, r.right - d, r.bottom - 2 * d, q, t.silueta); p.setShader(new LinearGradient(0, r.top, 0, r.bottom, Tono.mezcla(t.ledFondo, 0xff000000, 0.35f), Tono.mezcla(t.ledFondo, t.led, 0.14f), Shader.TileMode.CLAMP)); k.drawPath(c, p); p.setShader(null);
            Path v = new Path(); v.moveTo(r.left, r.top); v.lineTo(r.right, r.top); v.quadTo(r.centerX(), r.top + r.height() * 0.35f, r.left, r.top + r.height() * 0.6f); v.close(); p.setColor(0x14ffffff); k.save(); k.clipPath(c); k.drawPath(v, p); k.restore();
        }
        @Override public void setAlpha(int a) { }
        @Override public void setColorFilter(ColorFilter f) { }
        @Override public int getOpacity() { return PixelFormat.TRANSLUCENT; }
    }
}
