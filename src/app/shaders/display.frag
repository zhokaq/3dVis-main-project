#version 330 core

in vec2 vUV;
out vec4 fragColor;

uniform sampler2D uAccum;
uniform int uSamples;
uniform float uExposure;

vec3 acesToneMap(vec3 x) {
    x = max(x, vec3(0.0));
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

float linearToSRGB(float c) {
    c = clamp(c, 0.0, 1.0);
    return c <= 0.0031308 ? 12.92 * c : 1.055 * pow(c, 1.0 / 2.4) - 0.055;
}

void main() {
    if (uSamples <= 0) {
        fragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }

    vec3 color = texture(uAccum, vUV).rgb / float(uSamples);
    color *= uExposure;
    color = acesToneMap(color);
    color = vec3(linearToSRGB(color.r), linearToSRGB(color.g), linearToSRGB(color.b));
    fragColor = vec4(color, 1.0);
}
