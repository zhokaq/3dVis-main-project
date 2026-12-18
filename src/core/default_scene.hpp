#pragma once

#include "scene.hpp"

namespace pt {

// Cornell-box-like room with four editable test objects (mirror sphere,
// colored glass sphere, glossy bronze sphere and opaque matte cube) and two
// point lights (the second one is disabled by default).
Scene makeDefaultScene();
Camera makeDefaultCamera();

Object makeSphere(const std::string& name, const Vec3& center, float radius,
                  const Material& material, bool editable = true);
Object makeBox(const std::string& name, const Vec3& minCorner, const Vec3& maxCorner,
               const Material& material, bool editable = true);
Object makeQuad(const std::string& name, const Vec3& origin, const Vec3& u, const Vec3& v,
                const Material& material, bool editable = false);

}  // namespace pt
