// TagLib solo permite callar sus mensajes internos desde C++. Algunas distribuciones la compilan con ellos activos.
#include <tdebuglistener.h>
namespace {
class Callado : public TagLib::DebugListener {
  void printMessage(const TagLib::String &) override {}
} callado;
}
extern "C" void silenciar_taglib(void) { TagLib::setDebugListener(&callado); }
