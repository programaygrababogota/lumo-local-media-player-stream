// SPDX-License-Identifier: GPL-3.0-or-later
import org.lumo.movil.Ecualizacion;

/** El ecualizador del celular debe sonar igual que el del computador. */
public class PruebaEcualizacion {
    static int bien, mal;
    static void ok(boolean c, String q) { if (c) bien++; else mal++; System.out.println((c ? "  bien " : "✗ FALLA ") + q); }
    public static void main(String[] x) {
        Ecualizacion e = new Ecualizacion(); e.usar(1);
        double[] ref = {20, 2.1639, 45, 4.6718, 125, 3.1718, 700, -1.1162, 3000, 2.6161, 9000, 4.1786, 15000, 4.2663, 20000, 0.7517}; // «Rock», calculado por codigo/senal.h
        double peor = 0; for (int i = 0; i < ref.length; i += 2) peor = Math.max(peor, Math.abs(e.respuesta(ref[i]) - ref[i + 1]));
        ok(peor < 0.05, "misma curva que en el computador, diferencia máxima " + peor + " decibelios");
        // Con cortes finos, la ganancia de cada franja se parece a la curva
        double error = 0; for (int i = 0; i < Ecualizacion.FRANJAS; i++) { double a = i == 0 ? 20 : Ecualizacion.corte(i - 1), b = Ecualizacion.corte(i); for (double f = a; f < b; f *= 1.03) if (f < 16000) error = Math.max(error, Math.abs(e.respuesta(f) - e.respuesta(Ecualizacion.centro(i)))); }
        ok(error < 1.2 && Math.abs(Ecualizacion.corte(Ecualizacion.FRANJAS - 1) - 20000) < 1, "las franjas siguen la curva, error máximo " + error + " decibelios");
        Ecualizacion g = new Ecualizacion(); g.cargar(e.guardar()); ok(g.activo && g.preajuste() == 1 && g.general == -4, "se guarda y se recupera");
        g.bandas[3] = 7.5f; ok(g.preajuste() == -1, "una mezcla propia se llama «Personalizado»"); g.cargar("1;NaN;99;x"); g.cargar("1;NaN;99;0;0;0;0;0;0;0;0;0"); ok(g.general == 0 && g.bandas[0] == 0, "ajustes dañados no pasan al sonido");
        ok(Ecualizacion.NOMBRES.length == Ecualizacion.PREAJUSTES.length, "todos los preajustes tienen nombre"); for (float[] p : Ecualizacion.PREAJUSTES) if (p.length != 11) ok(false, "preajuste incompleto");
        System.out.println(bien + " correctas, " + mal + " fallas"); System.exit(mal == 0 ? 0 : 1);
    }
}
