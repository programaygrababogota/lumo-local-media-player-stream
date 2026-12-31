// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import java.util.Random;

/** Las visualizaciones del programa de escritorio: análisis del sonido y efectos fluidos. No depende de Android. */
final class MotorVisual {
    static final int BARRAS = 0, ONDA = 1, VORTICE = 2, CALEIDOSCOPIO = 3, CHISPAS = 4, CARATULA = 5, CUANTOS = 6;
    static final String[] NOMBRES = {"Barras y picos", "Onda líquida", "Vórtice", "Caleidoscopio", "Chispas", "Carátula"};
    static final int N = 1024, NB = 48;

    final float[] onda = new float[N], barra = new float[NB], pico = new float[NB];
    float nivel, golpe;
    double seg;
    int ancho, alto;
    private final float[] mag = new float[N / 2], caida = new float[NB], ventana = new float[N], re = new float[N], im = new float[N], cos = new float[N / 2], sen = new float[N / 2];
    private float grave, graveMedio;
    private double ultimoGolpe, proximoMapa, proximoColor;
    private byte[] a = new byte[0], b = a;
    private int[] mapa = new int[0];
    private final int[] color = new int[256], meta = new int[256];
    private int[][] juegos;
    private int tipo, cualMapa;
    private float e = 1;
    private float[] chispas = new float[900 * 5]; // x, y, velocidad x, velocidad y, vida
    private int nChispas;
    private final Random azar = new Random(2004);

    MotorVisual() {
        for (int i = 0; i < N; i++) ventana[i] = 0.5f - 0.5f * (float) Math.cos(2 * Math.PI * i / (N - 1));
        for (int i = 0; i < N / 2; i++) { cos[i] = (float) Math.cos(2 * Math.PI * i / N); sen[i] = (float) -Math.sin(2 * Math.PI * i / N); }
    }

    static boolean fluido(int t) { return t == VORTICE || t == CALEIDOSCOPIO || t == CHISPAS; }
    void setTipo(int t) { tipo = t; java.util.Arrays.fill(a, (byte) 0); nChispas = 0; if (mapa.length > 0) crearMapa(); }

    /** El lienzo interno conserva la proporción de la vista, con unos noventa mil puntos. */
    void setTamano(int w, int h) {
        if (w <= 0 || h <= 0) return;
        double k = Math.sqrt(90000.0 / ((double) w * h));
        int x = Math.max(64, (int) Math.round(w * k)), y = Math.max(64, (int) Math.round(h * k));
        if (x == ancho && y == alto) return;
        ancho = x; alto = y; e = Math.min(x, y) / 225f;
        a = new byte[x * y]; b = new byte[x * y]; mapa = new int[x * y]; nChispas = 0;
        crearMapa();
    }

    // ------------------------------------------------------------ análisis

    /** Recibe la onda en ocho bits sin signo, como la entrega Android. */
    void analizar(byte[] w, int fs, double dt) {
        seg += dt;
        double suma = 0;
        for (int i = 0; i < N; i++) { onda[i] = w == null ? 0 : ((w[i] & 255) - 128) / 128f; suma += onda[i] * onda[i]; }
        espectro();
        for (int k = 0; k < NB; k++) {
            double f0 = 40 * Math.pow(400, (double) k / NB), f1 = 40 * Math.pow(400, (k + 1.0) / NB), k0 = f0 * N / fs, k1 = Math.max(k0 + 1, f1 * N / fs);
            float v = 0;
            if (k1 - k0 < 2) { int i = Math.min((int) k0, N / 2 - 1); float q = (float) (k0 - i); v = mag[i] * (1 - q) + mag[Math.min(i + 1, N / 2 - 1)] * q; }
            else for (int i = (int) k0; i < Math.min((int) k1, N / 2); i++) v = Math.max(v, mag[i]);
            v = limitar(v * (0.86f + 0.34f * k / NB));
            barra[k] = v > barra[k] ? barra[k] + (v - barra[k]) * (float) Math.min(1, dt * 38) : Math.max(v, barra[k] - (float) (dt * 1.5));
            if (barra[k] >= pico[k]) { pico[k] = barra[k]; caida[k] = -0.25f; }
            else { caida[k] += (float) (dt * 1.6); if (caida[k] > 0) pico[k] = Math.max(barra[k], pico[k] - caida[k] * (float) dt); }
        }
        grave = (barra[2] + barra[4] + barra[6] + barra[8]) / 4;
        graveMedio += (grave - graveMedio) * (float) Math.min(1, dt * 1.6);
        nivel += ((float) Math.sqrt(suma / N) - nivel) * (float) Math.min(1, dt * 12);
        golpe = Math.max(0, golpe - (float) (dt * 3));
        if (grave > graveMedio * 1.16f + 0.03f && seg - ultimoGolpe > 0.22) { golpe = 1; ultimoGolpe = seg; }
    }
    private static float limitar(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

    private void espectro() {
        for (int i = 0, j = 0; i < N; i++) {
            re[j] = onda[i] * ventana[i]; im[j] = 0;
            int m = N >> 1;
            for (; (j & m) != 0; m >>= 1) j ^= m;
            j |= m;
        }
        for (int l = 2; l <= N; l <<= 1)
            for (int i = 0; i < N; i += l)
                for (int k = 0, p = N / l; k < l / 2; k++) {
                    int u = i + k, v = u + l / 2; float c = cos[k * p], s = sen[k * p], x = c * re[v] - s * im[v], y = c * im[v] + s * re[v];
                    re[v] = re[u] - x; im[v] = im[u] - y; re[u] += x; im[u] += y;
                }
        for (int i = 0; i < N / 2; i++) mag[i] = limitar((float) (20 * Math.log10(Math.hypot(re[i], im[i]) * 4 / N + 1e-9) + 66) / 66);
    }

    // ------------------------------------------------------------ colores

    void setPiel(int acento, int acento2) {
        juegos = new int[][]{{0xff000000, mezcla(acento, 0xff000000, 0.72f), acento, acento2, 0xffffffff}, {0xff000000, 0xff2b0a5e, 0xffc02a8c, 0xffff9d3c, 0xfffff6cf},
            {0xff000000, 0xff052f3a, 0xff0b8f7a, 0xff9bea4c, 0xfffbffe0}, {0xff000000, 0xff10195e, 0xff3f6cff, 0xffd989ff, 0xffffffff}};
        elegirColores(0);
        System.arraycopy(meta, 0, color, 0, 256);
        proximoColor = seg + 16;
    }
    private void elegirColores(int cual) {
        int[] j = juegos[cual];
        for (int i = 0; i < 256; i++) { double t = Math.pow(i / 255.0, 0.85) * (j.length - 1); int k = Math.min((int) t, j.length - 2); meta[i] = mezcla(j[k], j[k + 1], (float) (t - k)); }
    }
    private static int mezcla(int x, int y, float f) { int r = 0; for (int i = 0; i < 32; i += 8) { int p = x >>> i & 255, q = y >>> i & 255; r |= Math.round(p + (q - p) * f) << i; } return r; }
    private static int acercar(int x, int y) {
        int r = 0xff000000;
        for (int i = 0; i < 24; i += 8) { int p = x >>> i & 255, q = y >>> i & 255; if (p != q) p += (q > p ? 1 : -1) * Math.max(1, Math.abs(q - p) / 40); r |= p << i; }
        return r;
    }

    // ------------------------------------------------------------ efectos fluidos

    private void crearMapa() {
        int c = tipo == CHISPAS ? 5 : tipo == CALEIDOSCOPIO ? (cualMapa % 2 != 0 ? 0 : 3) : cualMapa % 5;
        cualMapa++;
        double giro = (azar.nextBoolean() ? 1 : -1) * (0.02 + azar.nextInt(100) / 3500.0), cx = ancho / 2.0 - 0.5, cy = alto / 2.0 - 0.5, radio = Math.min(ancho, alto) / 2.0;
        for (int y = 0; y < alto; y++) for (int x = 0; x < ancho; x++) {
            double dx = x - cx, dy = y - cy, r = Math.hypot(dx, dy) / radio, z = 0.972, g = giro, ox = 0, oy = 0;
            switch (c) {
                case 0: z = 0.975 - 0.012 * r; g = giro * 0.8; break;                                       // túnel
                case 1: z = 0.985; g = giro * 1.7 / (0.35 + r); break;                                         // remolino
                case 2: z = 0.98 + 0.014 * Math.sin(r * 9); g = giro * Math.cos(r * 4); break;                  // ondas de agua
                case 3: z = 0.965 + 0.02 * Math.cos(Math.atan2(dy, dx) * 4); g = giro * 0.6; break;             // flor
                case 4: z = 0.99; g = 0; ox = 1.6 * Math.sin(y * 0.045); oy = 1.2 * Math.sin(x * 0.035); break;  // marea
                default: z = 0.996; g = 0; oy = -0.55;                                                          // chispas que ascienden
            }
            double s = Math.sin(g), q = Math.cos(g), sx = Math.max(0, Math.min(ancho - 1.01, cx + (dx * q - dy * s) * z + ox)), sy = Math.max(0, Math.min(alto - 1.01, cy + (dx * s + dy * q) * z + oy));
            int ix = (int) sx, iy = (int) sy;
            mapa[y * ancho + x] = iy * ancho + ix << 10 | (int) ((sx - ix) * 31.99) << 5 | (int) ((sy - iy) * 31.99);
        }
        proximoMapa = seg + 9 + azar.nextInt(8);
    }

    void avanzar(double dt) {
        if (mapa.length == 0 || juegos == null) return;
        if (seg > proximoMapa || golpe == 1 && azar.nextInt(26) == 0) crearMapa();
        if (seg > proximoColor) { elegirColores(azar.nextInt(juegos.length)); proximoColor = seg + 14 + azar.nextInt(10); }
        for (int i = 0; i < 256; i++) color[i] = acercar(color[i], meta[i]);
        // Cada punto toma el valor del lugar de donde «viene», con interpolación entre cuatro vecinos.
        final byte[] o = a, d = b; final int w = ancho, apaga = tipo == CHISPAS ? 243 : 248;
        for (int i = 0; i < mapa.length; i++) {
            int m = mapa[i], fx = m >> 5 & 31, fy = m & 31, s = m >> 10;
            int v = ((o[s] & 255) * (32 - fx) + (o[s + 1] & 255) * fx) * (32 - fy) + ((o[s + w] & 255) * (32 - fx) + (o[s + w + 1] & 255) * fx) * fy;
            d[i] = (byte) (v * apaga >> 18);
        }
        a = d; b = o;
        if (tipo == CHISPAS) { chispas(dt); return; }
        if (nivel < 0.0008f) return;
        double cx = ancho / 2.0, cy = alto / 2.0; float fuerza = (float) Math.min(1, 0.35 + nivel * 1.6 + golpe * 0.4);
        if (tipo == VORTICE) vortice(cx, cy, fuerza); else caleidoscopio(cx, cy, fuerza);
    }

    private void vortice(double cx, double cy, float fuerza) {
        int modo = (int) (seg / 11) % 3; final int n = 220; double px = 0, py = 0;
        if (modo == 2) for (int lado = 0; lado < 2; lado++) for (int i = 0; i < n; i++) { // dos ondas que cruzan el lienzo
            double x = (double) i / (n - 1) * ancho, y = cy + ((lado == 0 ? -26 : 26) + onda[i * 2 + lado * 560] * 75) * e;
            if (i > 0) linea(px, py, x, y, 1.8f * e, fuerza);
            px = x; py = y;
        } else for (int i = 0; i <= n; i++) {
            double t = (double) (i % n) / n, mez = Math.min(1, Math.min(t, 1 - t) * 8), r = (34 + 12 * golpe + onda[i % n * 4] * 60 * mez) * e, g = t * 2 * Math.PI + seg * 0.4, k = modo == 1 ? 1 + 0.35 * Math.sin(3 * g) : 1;
            double x = cx + r * k * Math.cos(g), y = cy + r * k * Math.sin(g);
            if (i > 0) linea(px, py, x, y, 2.2f * e, fuerza);
            px = x; py = y;
        }
        if (golpe > 0.9f) for (int k = 0; k < 3; k++) circulo(cx + 62 * e * Math.cos(seg * 2.3 + k * 2.09), cy + 62 * e * Math.sin(seg * 2.3 + k * 2.09), 5 * e, 0.9f);
    }

    private void caleidoscopio(double cx, double cy, float fuerza) {
        for (int s = 0; s < 12; s++) {
            double g = Math.toRadians(s / 2 * 60 + seg * 14), c = Math.cos(g) * e, q = Math.sin(g) * e, px = 0, py = 0; int signo = s % 2 == 0 ? 1 : -1;
            for (int i = 0; i < 48; i++) {
                double x = 6 + i * 2.1, y = (3 + i * 0.32 + Math.abs(onda[i * 18]) * 50 * i / 48) * signo, X = cx + x * c - y * q, Y = cy + x * q + y * c;
                if (i > 0) linea(px, py, X, Y, 1.5f * e, fuerza * 0.9f);
                px = X; py = Y;
            }
            for (int k = 4; k < NB; k += 9) if (barra[k] > 0.35f) { double x = 18 + k * 1.9, y = (8 + barra[k] * 9) * signo; circulo(cx + x * c - y * q, cy + x * q + y * c, barra[k] * 3.4f * e, barra[k]); }
        }
    }

    private void lanzar(double x, double y, double vx, double vy, double vida) {
        if (nChispas >= 900) return;
        int i = nChispas++ * 5; chispas[i] = (float) x; chispas[i + 1] = (float) y; chispas[i + 2] = (float) vx; chispas[i + 3] = (float) vy; chispas[i + 4] = (float) vida;
    }
    private void chispas(double dt) {
        if (nivel >= 0.0008f) {
            if (golpe == 1) { double x = ancho * (0.15 + 0.7 * azar.nextDouble()), y = alto * (0.15 + 0.45 * azar.nextDouble()); for (int i = 0; i < 70; i++) { double g = azar.nextDouble() * 2 * Math.PI, v = 95 * e * (0.3 + azar.nextDouble() * 0.77); lanzar(x, y, Math.cos(g) * v, Math.sin(g) * v, 0.7 + azar.nextDouble() * 0.9); } }
            for (int k = 0; k < NB; k++) if (barra[k] > 0.55f && azar.nextInt(9) == 0) lanzar((k + 0.5) * ancho / NB, alto - 4, azar.nextInt(20) - 10, -(60 + 130 * barra[k]) * alto / 225, 0.9);
        }
        int n = 0;
        for (int i = 0; i < nChispas * 5; i += 5) {
            float x = chispas[i] + chispas[i + 2] * (float) dt, y = chispas[i + 1] + chispas[i + 3] * (float) dt, vy = chispas[i + 3] + 70 * e * (float) dt, vida = chispas[i + 4] - (float) (dt * 0.85);
            if (vida <= 0 || y > alto + 5) continue;
            circulo(x, y, (0.7f + vida) * e, 0.45f + vida * 0.6f);
            int j = n++ * 5; chispas[j] = x; chispas[j + 1] = y; chispas[j + 2] = chispas[i + 2]; chispas[j + 3] = vy; chispas[j + 4] = vida;
        }
        nChispas = n;
    }

    /** Convierte el lienzo en colores listos para mostrar. */
    void colorear(int[] salida) { for (int i = 0; i < a.length; i++) salida[i] = color[a[i] & 255]; }

    // ------------------------------------------------------------ trazos suavizados sobre el lienzo

    private void punto(int i, float cubre, float tono) { if (cubre <= 0) return; int v = a[i] & 255; a[i] = (byte) (int) (v + (255 * limitar(tono) - v) * Math.min(1, cubre)); }
    private void linea(double x0, double y0, double x1, double y1, float g, float tono) {
        double r = g / 2 + 0.5, dx = x1 - x0, dy = y1 - y0, l = dx * dx + dy * dy;
        int ax = Math.max(0, (int) Math.floor(Math.min(x0, x1) - r)), bx = Math.min(ancho - 1, (int) Math.ceil(Math.max(x0, x1) + r)), ay = Math.max(0, (int) Math.floor(Math.min(y0, y1) - r)), by = Math.min(alto - 1, (int) Math.ceil(Math.max(y0, y1) + r));
        for (int y = ay; y <= by; y++) for (int x = ax; x <= bx; x++) {
            double t = l == 0 ? 0 : Math.max(0, Math.min(1, ((x - x0) * dx + (y - y0) * dy) / l)), qx = x - x0 - t * dx, qy = y - y0 - t * dy, d2 = qx * qx + qy * qy;
            if (d2 < r * r) punto(y * ancho + x, (float) (r - Math.sqrt(d2)), tono);
        }
    }
    private void circulo(double cx, double cy, float g, float tono) {
        double r = g + 0.5;
        int ax = Math.max(0, (int) Math.floor(cx - r)), bx = Math.min(ancho - 1, (int) Math.ceil(cx + r)), ay = Math.max(0, (int) Math.floor(cy - r)), by = Math.min(alto - 1, (int) Math.ceil(cy + r));
        for (int y = ay; y <= by; y++) for (int x = ax; x <= bx; x++) { double d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy); if (d2 < r * r) punto(y * ancho + x, (float) (r - Math.sqrt(d2)), tono); }
    }
}
