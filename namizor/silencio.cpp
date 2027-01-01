// Lo poco que TagLib solo ofrece desde C++.
#include <asffile.h>
#include <asftag.h>
#include <tdebuglistener.h>
namespace {
// Algunas distribuciones compilan TagLib con sus mensajes internos activos.
class Callado : public TagLib::DebugListener {
  void printMessage(const TagLib::String &) override {}
} callado;
}
extern "C" void silenciar_taglib(void) { TagLib::setDebugListener(&callado); }

// Algunos programas repiten el titulo, el autor y la descripcion de un WMA en un segundo bloque, que TagLib
// no actualiza y otros reproductores si leen. Aqui se dejan iguales. Devuelve falso si no se pudo guardar.
extern "C" bool igualar_wma(const char *ruta) {
  TagLib::ASF::File f(ruta, false);
  if (!f.isValid() || !f.tag()) return false;
  TagLib::ASF::Tag *t = f.tag();
  bool cambio = false;
  const TagLib::ASF::AttributeListMap copia = t->attributeListMap();
  for (const auto &[clave, valores] : copia) {
    const TagLib::String k = clave.upper();
    TagLib::String v;
    if (k == "TITLE") v = t->title();
    else if (k == "AUTHOR" || k == "ARTIST") v = t->artist();
    else if (k == "DESCRIPTION" || k == "COMMENT") v = t->comment();
    else continue;
    if (valores.size() == 1 && valores.front().toString() == v) continue;
    if (v.isEmpty()) t->removeItem(clave); else t->setAttribute(clave, TagLib::ASF::Attribute(v));
    cambio = true;
  }
  return !cambio || f.save();
}
