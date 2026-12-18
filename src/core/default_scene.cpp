#include "default_scene.hpp"

namespace pt {

Object makeSphere(const std::string& name, const Vec3& center, float radius,
                  const Material& material, bool editable) {
    Object o;
    o.name = name;
    o.editable = editable;
    o.primitive = PrimitiveType::Sphere;
    o.center = center;
    o.radius = radius;
    o.material = material;
    return o;
}

Object makeBox(const std::string& name, const Vec3& minCorner, const Vec3& maxCorner,
               const Material& material, bool editable) {
    Object o;
    o.name = name;
    o.editable = editable;
    o.primitive = PrimitiveType::Box;
    o.boxMin = minCorner;
    o.boxMax = maxCorner;
    o.material = material;
    return o;
}

Object makeQuad(const std::string& name, const Vec3& origin, const Vec3& u, const Vec3& v,
                const Material& material, bool editable) {
    Object o;
    o.name = name;
    o.editable = editable;
    o.primitive = PrimitiveType::Quad;
    o.quadOrigin = origin;
    o.quadU = u;
    o.quadV = v;
    o.material = material;
    return o;
}

Scene makeDefaultScene() {
    Scene scene;

    // ---- Cornell box room: x in [-2, 2], y in [0, 3], z in [-2, 2] ----
    // Walls use Blinn-Phong with zero specular strength (matte look).
    const Material floorMat =
        Material::blinnPhong("Пол", {0.82f, 0.82f, 0.80f}, {1.0f, 1.0f, 1.0f}, 0.0f, 16.0f);
    const Material ceilingMat =
        Material::blinnPhong("Потолок", {0.82f, 0.82f, 0.80f}, {1.0f, 1.0f, 1.0f}, 0.0f, 16.0f);
    const Material backMat = Material::blinnPhong("Задняя стена", {0.82f, 0.82f, 0.80f},
                                                  {1.0f, 1.0f, 1.0f}, 0.0f, 16.0f);
    const Material leftMat = Material::blinnPhong("Левая стена", {0.62f, 0.025f, 0.02f},
                                                  {1.0f, 1.0f, 1.0f}, 0.0f, 16.0f);
    const Material rightMat = Material::blinnPhong("Правая стена", {0.025f, 0.53f, 0.06f},
                                                   {1.0f, 1.0f, 1.0f}, 0.0f, 16.0f);

    scene.objects.push_back(
        makeQuad("Пол", {-2.0f, 0.0f, -2.0f}, {4.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 4.0f}, floorMat));
    scene.objects.push_back(makeQuad("Потолок", {-2.0f, 3.0f, -2.0f}, {4.0f, 0.0f, 0.0f},
                                     {0.0f, 0.0f, 4.0f}, ceilingMat));
    scene.objects.push_back(makeQuad("Задняя стена", {-2.0f, 0.0f, -2.0f}, {4.0f, 0.0f, 0.0f},
                                     {0.0f, 3.0f, 0.0f}, backMat));
    scene.objects.push_back(makeQuad("Левая стена", {-2.0f, 0.0f, -2.0f}, {0.0f, 3.0f, 0.0f},
                                     {0.0f, 0.0f, 4.0f}, leftMat));
    scene.objects.push_back(makeQuad("Правая стена", {2.0f, 0.0f, -2.0f}, {0.0f, 3.0f, 0.0f},
                                     {0.0f, 0.0f, 4.0f}, rightMat));

    // ---- Editable test objects, all with Blinn-Phong materials ----

    // Mirror-like look: almost no diffuse, very sharp and strong highlight.
    const Material mirrorMat = Material::blinnPhong(
        "Хром (Blinn-Phong)", {0.025f, 0.028f, 0.035f}, {0.96f, 0.97f, 1.0f}, 1.0f, 900.0f);
    scene.objects.push_back(
        makeSphere("Хромированная сфера", {-0.95f, 0.62f, -0.55f}, 0.62f, mirrorMat, true));

    // Green glass ball: Fresnel reflection/refraction with a green tint
    // (Beer-Lambert absorption inside the sphere).
    const Material greenMat =
        Material::glass("Зелёное стекло", {0.62f, 0.93f, 0.50f}, 1.5f);
    scene.objects.push_back(
        makeSphere("Зелёная стеклянная сфера", {0.05f, 0.54f, 0.55f}, 0.54f, greenMat, true));

    // Warm bronze: colored diffuse plus a softer specular highlight.
    const Material bronzeMat = Material::blinnPhong(
        "Бронза (Blinn-Phong)", {0.55f, 0.38f, 0.19f}, {1.0f, 0.82f, 0.52f}, 0.60f, 96.0f);
    scene.objects.push_back(
        makeSphere("Бронзовая сфера", {1.02f, 0.60f, -0.35f}, 0.60f, bronzeMat, true));

    // Nearly matte cube: tiny highlight, low shininess.
    const Material cubeMat = Material::blinnPhong("Матовый пластик", {0.22f, 0.38f, 0.56f},
                                                  {0.6f, 0.7f, 0.8f}, 0.05f, 12.0f);
    scene.objects.push_back(
        makeBox("Матовый куб", {0.96f, 0.0f, 0.60f}, {1.50f, 0.54f, 1.14f}, cubeMat, true));

    // ---- Point lights ----
    PointLight mainLight;
    mainLight.name = "Основной источник";
    mainLight.position = {0.0f, 2.76f, -0.35f};
    mainLight.color = {1.0f, 0.98f, 0.95f};
    mainLight.intensity = 14.0f;
    mainLight.enabled = true;
    mainLight.bulbRadius = 0.17f;
    scene.lights.push_back(mainLight);

    PointLight secondLight;
    secondLight.name = "Второй источник";
    secondLight.position = {0.0f, 1.75f, 1.45f};
    secondLight.color = {0.55f, 0.72f, 1.0f};
    secondLight.intensity = 6.0f;
    secondLight.enabled = false;
    secondLight.bulbRadius = 0.10f;
    scene.lights.push_back(secondLight);

    scene.background = {0.0f, 0.0f, 0.0f};
    scene.maxDepth = 10;
    return scene;
}

Camera makeDefaultCamera() {
    Camera c;
    c.position = {0.0f, 1.55f, 4.6f};
    c.target = {0.0f, 1.25f, -0.3f};
    c.up = {0.0f, 1.0f, 0.0f};
    c.fovDegrees = 42.0f;
    c.orthoHeight = 3.6f;
    c.projection = ProjectionType::Perspective;
    return c;
}

}  // namespace pt
