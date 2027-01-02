// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

/** Los dos modos: sin conexión, que es el de siempre, y conectado a un computador. Solo desde el hilo principal. */
class Enlace {
    static final int SIN = 0, BUSCANDO = 1, CONECTADO = 2;
    private final Aplicacion app;
    private int estado, turno; private boolean revisando, calladito; private long ultima;
    private String via = "";
    /** El usuario se desconectó a propósito: el cable no vuelve a conectar solo hasta que lo desenchufe. */
    boolean manual;
    Enlace(Aplicacion a) { app = a; }

    int estado() { return estado; }
    boolean enLinea() { return estado == CONECTADO; }
    /** «por cable», «por la red» o «por la red privada». */
    String via() { return via; }

    interface Fin { void fin(boolean bien, String error, boolean sinPermiso); }
    /** «callado»: un intento automático, que no cambia nada en la pantalla si no resulta. */
    void conectar(final boolean soloCable, final boolean callado, final Fin f) {
        if (estado == CONECTADO || estado == BUSCANDO || calladito && callado || !app.cliente.emparejado()) return;
        final int mio = ++turno; calladito = callado;
        if (!callado) { estado = BUSCANDO; app.avisar(3, null); }
        app.cliente.permitir(true);
        app.ejecutar(new Aplicacion.Tarea<String>() {
            @Override public String hacer() throws Exception { Cliente.Direccion d = app.cliente.conectar(soloCable); return d.cable() ? "por cable" : d.remota ? "por la red privada" : "por la red"; }
            @Override public void listo(String v) {
                if (mio != turno) return;
                calladito = false; estado = CONECTADO; via = v; manual = false; ultima = android.os.SystemClock.elapsedRealtime();
                app.guardarPerfil(); app.avisar(3, null); app.trasConectar();
                if (f != null) f.fin(true, null, false);
            }
            @Override public void fallo(Throwable e) {
                if (mio != turno) return;
                calladito = false; app.cliente.permitir(false); estado = SIN;
                if (!callado) app.avisar(3, null);
                if (f != null) f.fin(false, Errores.explicar(e), e instanceof ErrorRed && ((ErrorRed) e).codigo == 401);
            }
        });
    }
    /** Se acaba de emparejar: la conexión ya está abierta. */
    void emparejado() { turno++; calladito = false; estado = BUSCANDO; final int mio = turno; app.ejecutar(new Aplicacion.Tarea<String>() {
        @Override public String hacer() throws Exception { Cliente.Direccion d = app.cliente.conectar(); return d.cable() ? "por cable" : d.remota ? "por la red privada" : "por la red"; }
        @Override public void listo(String v) { if (mio != turno) return; estado = CONECTADO; via = v; manual = false; ultima = android.os.SystemClock.elapsedRealtime(); app.avisar(3, null); app.trasConectar(); }
        @Override public void fallo(Throwable e) { if (mio == turno) desconectar(Errores.explicar(e)); }
    }); }
    void desconectar(String motivo) {
        if (estado == SIN && !calladito) return;
        turno++; calladito = false; estado = SIN; via = "";
        app.cliente.permitir(false); Descargas.parar();
        if (motivo != null) app.avisar(2, motivo);
        app.avisar(3, null);
    }
    /** Confirma de vez en cuando que el computador sigue ahí; si no, se vuelve al modo sin conexión. */
    void vigilar(boolean ya) {
        long t = android.os.SystemClock.elapsedRealtime();
        if (estado != CONECTADO || revisando || !ya && t - ultima < 12000) return;
        revisando = true; ultima = t; final int mio = turno;
        app.ejecutar(new Aplicacion.Tarea<String>() {
            @Override public String hacer() throws Exception {
                if (app.cliente.vive()) return null;
                Thread.sleep(1200); app.cliente.olvidarConexion();
                Cliente.Direccion d = app.cliente.conectar(); // por otro camino, si lo hay
                return d.cable() ? "por cable" : d.remota ? "por la red privada" : "por la red";
            }
            @Override public void listo(String v) { revisando = false; if (mio == turno && v != null && !v.equals(via)) { via = v; app.avisar(3, null); } }
            @Override public void fallo(Throwable e) { revisando = false; if (mio == turno) desconectar("Se perdió la conexión con «" + app.cliente.nombre() + "». Sigues con la música de este celular"); }
        });
    }
}
