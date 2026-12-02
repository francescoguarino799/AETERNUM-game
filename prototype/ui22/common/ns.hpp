#pragma once
// The game's libraries live in namespace aeternum: short names for the prototypes.

namespace aeternum {
namespace render {}
namespace map {}
namespace geo {}
namespace world {}
namespace gl {}
namespace heraldry {}
}  // namespace aeternum

namespace ui22 {
namespace render = aeternum::render;
namespace map = aeternum::map;
namespace geo = aeternum::geo;
namespace world = aeternum::world;
namespace gl = aeternum::gl;
namespace heraldry = aeternum::heraldry;
}  // namespace ui22
