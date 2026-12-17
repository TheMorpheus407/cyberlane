// LuaVm::viewDecoder() (vm.h): the view reader for the schema of schema.h. In a file of its own, so that only programs
// that call it need schema.cpp's body.
#include "script/schema.h"
#include "script/vm.h"

namespace cl::script {

double LuaVm::viewDecoder() {
  return viewDecoderFor(VIEW(), EVENTS());
}

}  // namespace cl::script
