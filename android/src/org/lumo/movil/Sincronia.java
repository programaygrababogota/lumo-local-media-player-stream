// SPDX-License-Identifier: GPL-3.0-or-later
package org.lumo.movil;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import org.json.JSONArray;
import org.json.JSONObject;

/** Repite en el celular lo que se borró en el computador. No depende de Android, así se puede probar por separado. */
public class Sincronia {
    public interface Almacen {
        /** La canción guardada o en espera con ese número; nulo si no está. */
        Cancion guardada(long id);
        boolean descargada(long id);
        /** Está sonando o bajando en este momento: se borra después. */
        boolean ocupada(long id);
        /** Borra el archivo y comprueba que ya no esté. Devuelve una de las constantes de abajo. */
        int borrar(Cancion c);
    }
    public static final int BORRADA = 0, NO_ESTABA = 1, SIN_PERMISO = 2, FALLO = 3;
    public static class Resultado {
        public final List<Cancion> borradas = new ArrayList<>();
        public long hasta;                                              // hasta dónde se puede dar por atendido
        public long aplazada;                                           // la que espera por estar en uso
        public final Map<Long, Cancion> cambios = new HashMap<>();      // borrada → la que se conservó, o nulo
        public final List<Cancion> externas = new ArrayList<>();        // Android exige permiso para borrarlas: las copió el usuario o son de otra instalación
        public final List<Cancion> reemplazos = new ArrayList<>();      // conservadas en el computador que aquí faltan
    }

    /** «segura»: el celular ya había visto esta misma biblioteca, así que basta el número de la canción. */
    public static void aplicar(JSONArray borradas, boolean segura, Almacen a, Resultado r) {
        for (int i = 0; borradas != null && i < borradas.length(); i++) {
            JSONObject o = borradas.optJSONObject(i);
            if (o == null) continue;
            long id = o.optLong("id"), n = o.optLong("n");
            JSONObject x = o.optJSONObject("reemplazo");
            Cancion queda = x == null ? null : Cancion.de(x), c = id > 0 ? a.guardada(id) : null;
            if (c != null && !segura && !(c.titulo.equals(o.optString("titulo")) && c.artista.equals(o.optString("artista")))) c = null;
            if (c != null && a.ocupada(id)) { if (r.aplazada == 0) r.aplazada = id; continue; }
            r.cambios.put(id, queda);
            if (c != null) {
                boolean estaba = a.descargada(id);
                int b = c.externa ? SIN_PERMISO : a.borrar(c);
                if (b == SIN_PERMISO || b == FALLO) r.externas.add(c); else if (b == BORRADA && estaba) r.borradas.add(c);
                if (queda != null && a.guardada(queda.id) == null) r.reemplazos.add(queda);
            }
            if (r.aplazada == 0) r.hasta = Math.max(r.hasta, n);
        }
        // Una copia conservada pudo borrarse después, en la misma tanda.
        for (int i = r.reemplazos.size() - 1; i >= 0; i--) if (r.cambios.containsKey(r.reemplazos.get(i).id)) r.reemplazos.remove(i);
    }
}
