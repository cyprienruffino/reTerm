#include "Qtfb.h"

#include <cstdlib>

namespace rmlib::qtfb {

bool
isQtfbApp() {
#ifdef EMULATE
  return false;
#else
  return getenv("QTFB_KEY") != nullptr;
#endif
}

Rotation
fromAppLoadRotation(int rotation) {
  // AppLoad turns the framebuffer to counter xochitl's own rotation: on
  // R90 the screen's top is the framebuffer's left edge, on L90 its right.
  switch (rotation) {
    case proto::rotation_l90:
      return Rotation::Clockwise;
    case proto::rotation_r90:
      return Rotation::CounterClockwise;
    case proto::rotation_180:
      return Rotation::Inverted;
    default:
      return Rotation::None;
  }
}

} // namespace rmlib::qtfb
