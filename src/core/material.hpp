#pragma once

#include <string>

#include "vec3.hpp"

namespace pt {

enum class MaterialType { BlinnPhong = 0, Glass = 1 };

// Non-glass surfaces use the Blinn-Phong model:
//   diffuse  +  specular * (normalized Blinn-Phong lobe)
// Glass surfaces are dielectric: Fresnel reflection / refraction with
// Beer-Lambert absorption inside the medium, where `color` is the glass tint.
struct Material {
    std::string name = "Blinn-Phong";
    MaterialType type = MaterialType::BlinnPhong;

    Vec3 color{0.8f, 0.8f, 0.8f};          // diffuse albedo (or glass tint)
    Vec3 specularColor{1.0f, 1.0f, 1.0f};  // color of the specular highlight
    float specularStrength = 0.35f;        // 0 = purely matte, 1 = strong highlight
    float shininess = 48.0f;               // Blinn-Phong exponent n
    float ior = 1.5f;                      // index of refraction for glass

    static Material blinnPhong(const std::string& name, const Vec3& diffuse,
                               const Vec3& specular, float strength, float shininess) {
        Material m;
        m.type = MaterialType::BlinnPhong;
        m.name = name;
        m.color = diffuse;
        m.specularColor = specular;
        m.specularStrength = strength;
        m.shininess = shininess;
        return m;
    }

    static Material glass(const std::string& name, const Vec3& tint, float iorValue = 1.5f) {
        Material m;
        m.type = MaterialType::Glass;
        m.name = name;
        m.color = tint;
        m.specularColor = {1.0f, 1.0f, 1.0f};
        m.specularStrength = 0.0f;
        m.shininess = 1.0f;
        m.ior = iorValue;
        return m;
    }
};

}  // namespace pt
