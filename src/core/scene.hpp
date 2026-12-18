#pragma once

#include <string>
#include <vector>

#include "material.hpp"
#include "vec3.hpp"

namespace pt {

enum class PrimitiveType { Sphere, Box, Quad };

struct Object {
    std::string name;
    bool editable = false;  // Show in the GUI material list

    PrimitiveType primitive = PrimitiveType::Sphere;

    // Sphere
    Vec3 center{0.0f, 0.0f, 0.0f};
    float radius = 1.0f;

    // Axis-aligned box
    Vec3 boxMin{-0.5f, -0.5f, -0.5f};
    Vec3 boxMax{0.5f, 0.5f, 0.5f};

    // Parallelogram / rectangle: origin + u * su + v * sv, su,sv in [0,1]
    Vec3 quadOrigin{0.0f, 0.0f, 0.0f};
    Vec3 quadU{1.0f, 0.0f, 0.0f};
    Vec3 quadV{0.0f, 0.0f, 1.0f};

    Material material;
};

struct PointLight {
    std::string name = "Light";
    Vec3 position{0.0f, 2.8f, 0.0f};
    Vec3 color{1.0f, 1.0f, 1.0f};
    float intensity = 35.0f;
    bool enabled = true;
    // A tiny visible glowing bulb is drawn at the point-light position so that
    // the source can be seen directly and in mirror/glass reflections. It does
    // not take part in shadow rays; illumination is computed analytically as a
    // point light with inverse-square falloff.
    float bulbRadius = 0.16f;
};

struct Scene {
    std::vector<Object> objects;
    std::vector<PointLight> lights;
    Vec3 background{0.0f, 0.0f, 0.0f};
    int maxDepth = 12;
};

enum class ProjectionType { Perspective = 0, Orthographic = 1 };

struct Camera {
    Vec3 position{0.0f, 1.55f, 4.6f};
    Vec3 target{0.0f, 1.25f, -0.3f};
    Vec3 up{0.0f, 1.0f, 0.0f};
    float fovDegrees = 42.0f;
    float orthoHeight = 3.6f;
    ProjectionType projection = ProjectionType::Perspective;
};

}  // namespace pt
