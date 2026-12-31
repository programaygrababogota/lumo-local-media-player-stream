// SPDX-License-Identifier: GPL-3.0-or-later
// Procesamiento de señal: ecualizador, limitador, expansión a 7.1 y espectro.
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

constexpr int BANDAS = 10;
constexpr std::array<float, BANDAS> FRECUENCIAS{31.25f, 62.5f, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
constexpr int MAX_CANALES = 8;

struct Bicuadratico {
    float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    static Bicuadratico campana(double fs, double f, double q, double db) {
        Bicuadratico c;
        if (std::abs(db) < 0.01 || f >= fs * 0.49) return c;
        const double A = std::pow(10.0, db / 40), w = 2 * M_PI * f / fs, al = std::sin(w) / (2 * q), co = std::cos(w);
        const double a0 = 1 + al / A;
        c.b0 = float((1 + al * A) / a0); c.b1 = float(-2 * co / a0); c.b2 = float((1 - al * A) / a0);
        c.a1 = c.b1; c.a2 = float((1 - al / A) / a0);
        return c;
    }
    static Bicuadratico pasa(double fs, double f, bool bajos) {
        Bicuadratico c;
        const double w = 2 * M_PI * f / fs, al = std::sin(w) / (2 * M_SQRT1_2), co = std::cos(w), a0 = 1 + al;
        const double k = bajos ? 1 - co : 1 + co;
        c.b0 = c.b2 = float(k / 2 / a0); c.b1 = float((bajos ? k : -k) / a0);
        c.a1 = float(-2 * co / a0); c.a2 = float((1 - al) / a0);
        return c;
    }
    bool neutro() const { return b0 == 1 && b1 == 0 && b2 == 0 && a1 == 0 && a2 == 0; }
    double respuestaDb(double fs, double f) const {
        const std::complex<double> z = std::polar(1.0, -2 * M_PI * f / fs);
        const auto h = (double(b0) + double(b1) * z + double(b2) * z * z) / (1.0 + double(a1) * z + double(a2) * z * z);
        return 20 * std::log10(std::max(1e-9, std::abs(h)));
    }
};

struct EstadoFiltro {
    float z1 = 0, z2 = 0;
    inline float pasar(const Bicuadratico &c, float x) {
        const float y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void sanear() {
        if (!std::isfinite(z1) || std::abs(z1) < 1e-20f) z1 = 0;
        if (!std::isfinite(z2) || std::abs(z2) < 1e-20f) z2 = 0;
    }
};

struct AjusteEcualizador {
    bool activo = false;
    float preamplificacion = 0; // decibelios
    std::array<float, BANDAS> ganancia{};
    bool operator==(const AjusteEcualizador &) const = default;
};

class Ecualizador {
public:
    void configurar(const AjusteEcualizador &a, int fs) {
        m_activo = a.activo;
        m_pre = a.activo ? std::pow(10.f, a.preamplificacion / 20) : 1.f;
        for (int b = 0; b < BANDAS; ++b) m_c[b] = Bicuadratico::campana(fs, FRECUENCIAS[b], 1.41, a.ganancia[b]);
    }
    bool activo() const { return m_activo; }
    void procesar(float *d, int cuadros, int canales) {
        if (!m_activo) return;
        const int n = cuadros * canales;
        if (m_pre != 1.f) for (int i = 0; i < n; ++i) d[i] *= m_pre;
        for (int b = 0; b < BANDAS; ++b) {
            if (m_c[b].neutro()) { for (auto &e : m_e[b]) e = {}; continue; }
            const Bicuadratico c = m_c[b];
            for (int k = 0; k < canales; ++k) {
                EstadoFiltro e = m_e[b][k];
                for (int i = k; i < n; i += canales) d[i] = e.pasar(c, d[i]);
                e.sanear();
                m_e[b][k] = e;
            }
        }
    }
    static double respuestaDb(const AjusteEcualizador &a, double f, double fs = 48000) {
        double r = a.preamplificacion;
        for (int b = 0; b < BANDAS; ++b) r += Bicuadratico::campana(fs, FRECUENCIAS[b], 1.41, a.ganancia[b]).respuestaDb(fs, f);
        return r;
    }
private:
    bool m_activo = false;
    float m_pre = 1;
    std::array<Bicuadratico, BANDAS> m_c{};
    std::array<std::array<EstadoFiltro, MAX_CANALES>, BANDAS> m_e{};
};

// Evita la distorsión cuando el ecualizador empuja la señal por encima del máximo.
class Limitador {
public:
    void procesar(float *d, int cuadros, int canales, int fs) {
        const float rec = std::exp(-1.f / (0.08f * fs));
        for (int i = 0; i < cuadros; ++i) {
            float p = 0;
            for (int k = 0; k < canales; ++k) p = std::max(p, std::abs(d[i * canales + k]));
            m_env = std::max(p, m_env * rec);
            if (m_env > TECHO) {
                const float g = TECHO / m_env;
                for (int k = 0; k < canales; ++k) d[i * canales + k] *= g;
            }
        }
        if (!std::isfinite(m_env)) m_env = 0;
    }
private:
    static constexpr float TECHO = 0.985f;
    float m_env = 0;
};

// Reparte una grabación estéreo (o 5.1) entre los ocho parlantes de un sistema 7.1.
// Orden de canales: frontal izq., frontal der., central, subgrave, trasero izq., trasero der., lateral izq., lateral der.
class Envolvente {
public:
    void configurar(int fs) {
        m_bajos = Bicuadratico::pasa(fs, 120, true);
        m_altos = Bicuadratico::pasa(fs, 120, false);
        m_suave = Bicuadratico::pasa(fs, 7000, true);
        m_lat.assign(size_t(fs * 0.010) + 1, {0, 0});
        m_tra.assign(size_t(fs * 0.018) + 1, {0, 0});
        m_il = m_it = 0;
        m_f = {};
    }
    void procesar(float *d, int cuadros, bool lateralesPropios, bool traserosPropios, int canalesFuente) {
        if (canalesFuente >= 7 || m_lat.empty()) return;
        for (int i = 0; i < cuadros; ++i, d += 8) {
            if (canalesFuente > 2) { // 5.1: se completan los parlantes que faltan
                if (lateralesPropios && !traserosPropios) retardar(d[6], d[7], d[4], d[5]);
                else if (traserosPropios && !lateralesPropios) retardar(d[4], d[5], d[6], d[7]);
                continue;
            }
            float I = d[0], D = d[1];
            if (canalesFuente == 1) I = D = d[2] * 0.7071f;
            const float medio = 0.5f * (I + D), dif = 0.5f * (I - D);
            d[0] = I; d[1] = D;
            d[2] = 0.60f * m_f[0].pasar(m_altos, medio);
            d[3] = 0.70f * m_f[1].pasar(m_bajos, medio);
            auto &l = m_lat[m_il];
            d[6] = l[0]; d[7] = l[1];
            l = {0.55f * m_f[2].pasar(m_altos, 0.6f * I + 0.4f * dif), 0.55f * m_f[3].pasar(m_altos, 0.6f * D - 0.4f * dif)};
            if (++m_il >= m_lat.size()) m_il = 0;
            auto &t = m_tra[m_it];
            d[4] = t[0]; d[5] = t[1];
            const float s = 0.80f * m_f[4].pasar(m_suave, dif);
            t = {s, -s};
            if (++m_it >= m_tra.size()) m_it = 0;
        }
        for (auto &e : m_f) e.sanear();
    }
private:
    void retardar(float &a, float &b, float &sa, float &sb) {
        auto &t = m_tra[m_it];
        sa = t[0]; sb = t[1];
        t = {a * 0.7071f, b * 0.7071f};
        a *= 0.7071f; b *= 0.7071f;
        if (++m_it >= m_tra.size()) m_it = 0;
    }
    Bicuadratico m_bajos, m_altos, m_suave;
    std::array<EstadoFiltro, 5> m_f{};
    std::vector<std::array<float, 2>> m_lat, m_tra;
    size_t m_il = 0, m_it = 0;
};

// Transformada rápida de Fourier de tamaño fijo para las visualizaciones.
class Espectro {
public:
    static constexpr int N = 2048;
    Espectro() {
        for (int i = 0; i < N; ++i) m_vent[i] = 0.5f - 0.5f * std::cos(2 * float(M_PI) * i / (N - 1));
        for (int i = 0; i < N / 2; ++i) m_giro[i] = std::polar(1.f, -2 * float(M_PI) * i / N);
    }
    // Devuelve magnitudes 0..1 en escala de decibelios para N/2 frecuencias.
    void calcular(const float *x, float *mag) {
        for (int i = 0, j = 0; i < N; ++i) {
            m_a[j] = x[i] * m_vent[i];
            int m = N >> 1;
            for (; j & m; m >>= 1) j ^= m;
            j |= m;
        }
        for (int l = 2; l <= N; l <<= 1)
            for (int i = 0; i < N; i += l)
                for (int k = 0, p = N / l; k < l / 2; ++k) {
                    const auto t = m_giro[k * p] * m_a[i + k + l / 2];
                    m_a[i + k + l / 2] = m_a[i + k] - t;
                    m_a[i + k] += t;
                }
        for (int i = 0; i < N / 2; ++i) {
            const float db = 20 * std::log10(std::abs(m_a[i]) * 4 / N + 1e-9f);
            mag[i] = std::clamp((db + 72) / 72, 0.f, 1.f);
        }
    }
private:
    std::array<float, N> m_vent;
    std::array<std::complex<float>, N / 2> m_giro;
    std::array<std::complex<float>, N> m_a;
};
