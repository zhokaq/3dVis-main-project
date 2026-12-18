#version 330 core

// GPU path tracer for the Cornell Box scene.
// All surfaces use the Blinn-Phong model (diffuse + normalized specular lobe).
// The shader performs backward Monte-Carlo path tracing with next-event
// estimation for the point lights and progressive accumulation in a float FBO.

in vec2 vUV;
out vec4 fragColor;

#define MAX_OBJECTS 16
#define MAX_LIGHTS 2
#define PI 3.141592653589793
#define EPS 1e-3

uniform sampler2D uPrev;
uniform vec2 uResolution;
uniform int uSampleIndex;
uniform int uSampleCount;
uniform int uMaxDepth;

uniform vec3 uCamPos;
uniform vec3 uCamTarget;
uniform vec3 uCamUp;
uniform float uFovRad;
uniform int uProjection;     // 0 = perspective, 1 = orthographic
uniform float uOrthoHeight;

uniform int uObjectCount;
uniform int uObjType[MAX_OBJECTS];          // 0 sphere, 1 box, 2 quad
uniform vec3 uObjCenter[MAX_OBJECTS];
uniform float uObjRadius[MAX_OBJECTS];
uniform vec3 uObjBoxMin[MAX_OBJECTS];
uniform vec3 uObjBoxMax[MAX_OBJECTS];
uniform vec3 uObjQuadOrigin[MAX_OBJECTS];
uniform vec3 uObjQuadU[MAX_OBJECTS];
uniform vec3 uObjQuadV[MAX_OBJECTS];

uniform int uMatType[MAX_OBJECTS];           // 0 Blinn-Phong, 1 glass
uniform vec3 uMatDiffuse[MAX_OBJECTS];        // diffuse color / glass tint
uniform vec3 uMatSpecular[MAX_OBJECTS];
uniform float uMatSpecStrength[MAX_OBJECTS];
uniform float uMatShininess[MAX_OBJECTS];
uniform float uMatIOR[MAX_OBJECTS];

uniform int uLightCount;
uniform vec3 uLightPos[MAX_LIGHTS];
uniform vec3 uLightColor[MAX_LIGHTS];
uniform float uLightIntensity[MAX_LIGHTS];
uniform int uLightEnabled[MAX_LIGHTS];
uniform float uLightRadius[MAX_LIGHTS];

struct Ray {
    vec3 o;
    vec3 d;
};

struct Hit {
    float t;
    vec3 p;
    vec3 n;
    int id;
    bool front;
};

// ---------------------------------------------------------------------------
// Small PCG-style PRNG
// ---------------------------------------------------------------------------
uint rngState;

uint hashU(uint x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    x ^= x >> 16;
    return x;
}

float rnd() {
    rngState = rngState * 747796405u + 2891336453u;
    uint word = ((rngState >> ((rngState >> 28u) + 4u)) ^ rngState) * 277803737u;
    word = (word >> 22u) ^ word;
    return float(word) * (1.0 / 4294967296.0);
}

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
float luminance(vec3 c) {
    return 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b;
}

void buildBasis(vec3 n, out vec3 t, out vec3 b) {
    float signZ = n.z >= 0.0 ? 1.0 : -1.0;
    float a = -1.0 / (signZ + n.z);
    float bb = n.x * n.y * a;
    t = vec3(1.0 + signZ * n.x * n.x * a, signZ * bb, -signZ * n.x);
    b = vec3(bb, signZ + n.y * n.y * a, -n.y);
}

vec3 sampleCosineHemisphere(vec3 n) {
    float r1 = rnd();
    float r2 = rnd();
    float r = sqrt(r1);
    float phi = 2.0 * PI * r2;
    float x = r * cos(phi);
    float y = r * sin(phi);
    float z = sqrt(max(0.0, 1.0 - r1));
    vec3 t, b;
    buildBasis(n, t, b);
    return normalize(t * x + b * y + n * z);
}

vec3 sampleCosinePower(vec3 n, float exponent) {
    float r1 = rnd();
    float r2 = rnd();
    float cosTheta = pow(r1, 1.0 / (exponent + 1.0));
    float sinTheta = sqrt(max(0.0, 1.0 - cosTheta * cosTheta));
    float phi = 2.0 * PI * r2;
    float x = sinTheta * cos(phi);
    float y = sinTheta * sin(phi);
    vec3 t, b;
    buildBasis(n, t, b);
    return normalize(t * x + b * y + n * cosTheta);
}

// ---------------------------------------------------------------------------
// Camera
// ---------------------------------------------------------------------------
Ray generateCameraRay(vec2 pixel) {
    float aspect = uResolution.x / uResolution.y;
    vec3 forward = normalize(uCamTarget - uCamPos);
    vec3 right = normalize(cross(forward, uCamUp));
    vec3 up = normalize(cross(right, forward));

    float ndcX = 2.0 * pixel.x / uResolution.x - 1.0;
    float ndcY = 2.0 * pixel.y / uResolution.y - 1.0;

    if (uProjection == 0) {
        float tanHalf = tan(uFovRad * 0.5);
        vec3 dir = normalize(forward + right * (ndcX * tanHalf * aspect) +
                             up * (ndcY * tanHalf));
        return Ray(uCamPos, dir);
    }

    float halfH = uOrthoHeight * 0.5;
    float halfW = halfH * aspect;
    vec3 origin = uCamPos + right * (ndcX * halfW) + up * (ndcY * halfH);
    return Ray(origin, forward);
}

// ---------------------------------------------------------------------------
// Intersections
// ---------------------------------------------------------------------------
bool intersectSphere(vec3 ro, vec3 rd, vec3 center, float radius, float tMax,
                     int id, inout Hit h) {
    vec3 oc = ro - center;
    float b = dot(oc, rd);
    float c = dot(oc, oc) - radius * radius;
    float disc = b * b - c;
    if (disc < 0.0) return false;

    float root = sqrt(disc);
    float t = -b - root;
    if (t <= EPS) t = -b + root;
    if (t <= EPS || t >= tMax) return false;

    vec3 p = ro + rd * t;
    vec3 outward = normalize(p - center);
    bool front = dot(outward, rd) < 0.0;

    h.t = t;
    h.p = p;
    h.n = front ? outward : -outward;
    h.id = id;
    h.front = front;
    return true;
}

bool intersectBox(vec3 ro, vec3 rd, vec3 bmin, vec3 bmax, float tMax,
                  int id, inout Hit h) {
    vec3 invD = 1.0 / rd;
    vec3 t0 = (bmin - ro) * invD;
    vec3 t1 = (bmax - ro) * invD;
    vec3 tsmall = min(t0, t1);
    vec3 tbig = max(t0, t1);

    float tNear = max(max(tsmall.x, tsmall.y), tsmall.z);
    float tFar = min(min(tbig.x, tbig.y), tbig.z);
    if (tNear > tFar || tFar < EPS) return false;

    float t = tNear > EPS ? tNear : tFar;
    if (t <= EPS || t >= tMax) return false;

    vec3 outward = vec3(0.0);
    if (t == tNear) {
        if (tNear == tsmall.x) outward = vec3(rd.x > 0.0 ? -1.0 : 1.0, 0.0, 0.0);
        else if (tNear == tsmall.y) outward = vec3(0.0, rd.y > 0.0 ? -1.0 : 1.0, 0.0);
        else outward = vec3(0.0, 0.0, rd.z > 0.0 ? -1.0 : 1.0);
    } else {
        if (tFar == tbig.x) outward = vec3(rd.x > 0.0 ? 1.0 : -1.0, 0.0, 0.0);
        else if (tFar == tbig.y) outward = vec3(0.0, rd.y > 0.0 ? 1.0 : -1.0, 0.0);
        else outward = vec3(0.0, 0.0, rd.z > 0.0 ? 1.0 : -1.0);
    }

    bool front = dot(outward, rd) < 0.0;
    h.t = t;
    h.p = ro + rd * t;
    h.n = front ? outward : -outward;
    h.id = id;
    h.front = front;
    return true;
}

bool intersectQuad(vec3 ro, vec3 rd, vec3 origin, vec3 qu, vec3 qv, float tMax,
                   int id, inout Hit h) {
    vec3 normalRaw = cross(qu, qv);
    float areaLen = length(normalRaw);
    if (areaLen < 1e-8) return false;
    vec3 normal = normalRaw / areaLen;
    float denom = dot(normal, rd);
    if (abs(denom) < 1e-8) return false;

    float t = dot(origin - ro, normal) / denom;
    if (t <= EPS || t >= tMax) return false;

    vec3 p = ro + rd * t;
    vec3 rel = p - origin;
    float u = dot(rel, qu) / dot(qu, qu);
    float v = dot(rel, qv) / dot(qv, qv);
    if (u < 0.0 || u > 1.0 || v < 0.0 || v > 1.0) return false;

    bool front = dot(normal, rd) < 0.0;
    h.t = t;
    h.p = p;
    h.n = front ? normal : -normal;
    h.id = id;
    h.front = front;
    return true;
}

bool intersectObject(int i, vec3 ro, vec3 rd, float tMax, inout Hit h) {
    if (uObjType[i] == 0) {
        return intersectSphere(ro, rd, uObjCenter[i], uObjRadius[i], tMax, i, h);
    }
    if (uObjType[i] == 1) {
        return intersectBox(ro, rd, uObjBoxMin[i], uObjBoxMax[i], tMax, i, h);
    }
    return intersectQuad(ro, rd, uObjQuadOrigin[i], uObjQuadU[i], uObjQuadV[i], tMax, i, h);
}

bool intersectScene(vec3 ro, vec3 rd, float tMax, inout Hit h) {
    bool any = false;
    float closest = tMax;
    for (int i = 0; i < MAX_OBJECTS; ++i) {
        if (i >= uObjectCount) break;
        Hit candidate;
        if (intersectObject(i, ro, rd, closest, candidate)) {
            any = true;
            closest = candidate.t;
            h = candidate;
        }
    }
    return any;
}

bool intersectBulbs(vec3 ro, vec3 rd, float tMax, out int bulbIndex, out float tHit) {
    bool any = false;
    float closest = tMax;
    for (int i = 0; i < MAX_LIGHTS; ++i) {
        if (i >= uLightCount || uLightEnabled[i] == 0) continue;
        float radius = uLightRadius[i];
        if (radius <= 0.0) continue;
        vec3 oc = ro - uLightPos[i];
        float b = dot(oc, rd);
        float c = dot(oc, oc) - radius * radius;
        float disc = b * b - c;
        if (disc < 0.0) continue;
        float root = sqrt(disc);
        float t = -b - root;
        if (t <= EPS) t = -b + root;
        if (t <= EPS || t >= closest) continue;
        closest = t;
        bulbIndex = i;
        tHit = t;
        any = true;
    }
    return any;
}

bool occluded(vec3 ro, vec3 rd, float maxDistance) {
    if (maxDistance <= EPS) return false;
    Hit h;
    return intersectScene(ro, rd, maxDistance, h);
}

// ---------------------------------------------------------------------------
// Blinn-Phong BSDF
// ---------------------------------------------------------------------------
vec3 evalBlinnPhong(int id, vec3 n, vec3 wo, vec3 wi) {
    float cosI = dot(n, wi);
    if (cosI <= 0.0) return vec3(0.0);

    vec3 h = normalize(wo + wi);
    float nh = clamp(dot(n, h), 0.0, 1.0);
    float s = max(uMatShininess[id], 1.0);
    float D = ((s + 2.0) / (2.0 * PI)) * pow(nh, s);

    // 0.25 keeps the Blinn-Phong lobe energy-bounded for importance sampling.
    return uMatDiffuse[id] / PI +
           uMatSpecular[id] * (uMatSpecStrength[id] * 0.25 * D);
}

bool sampleBlinnPhong(int id, vec3 n, vec3 wo, out vec3 wi, out vec3 weight) {
    vec3 diffuse = uMatDiffuse[id];
    vec3 specular = uMatSpecular[id];
    float strength = uMatSpecStrength[id];
    float s = max(uMatShininess[id], 1.0);

    float lumD = luminance(diffuse);
    float lumS = luminance(specular) * strength;
    float pSpec = lumS / (lumD + lumS + 1e-6);
    if (pSpec < 0.02) pSpec = 0.0;
    if (pSpec > 0.98) pSpec = 0.98;

    if (pSpec <= 0.0) {
        wi = sampleCosineHemisphere(n);
        weight = diffuse;
        return dot(n, wi) > 0.0;
    }

    bool specSample = rnd() < pSpec;
    if (specSample) {
        bool found = false;
        for (int attempt = 0; attempt < 16; ++attempt) {
            vec3 h = sampleCosinePower(n, s);
            float woh = dot(wo, h);
            if (woh <= 1e-4) continue;
            vec3 candidate = normalize(2.0 * woh * h - wo);
            if (dot(n, candidate) > 1e-4) {
                wi = candidate;
                found = true;
                break;
            }
        }
        if (!found) return false;
    } else {
        wi = sampleCosineHemisphere(n);
    }

    float cosI = dot(n, wi);
    if (cosI <= 0.0) return false;

    vec3 h = normalize(wo + wi);
    float nh = clamp(dot(n, h), 0.0, 1.0);
    float woh = max(dot(wo, h), 1e-4);
    float pdfH = ((s + 1.0) / (2.0 * PI)) * pow(nh, s);
    float pdfSpec = pdfH / (4.0 * woh);
    float pdfDiff = cosI / PI;
    float pdf = mix(pdfDiff, pdfSpec, pSpec);
    if (pdf <= 1e-7) return false;

    vec3 f = evalBlinnPhong(id, n, wo, wi);
    weight = f * (cosI / pdf);
    weight = clamp(weight, vec3(0.0), vec3(16.0));
    return true;
}

// ---------------------------------------------------------------------------
// Glass helper: exact Fresnel reflectance for a dielectric interface
// ---------------------------------------------------------------------------
float fresnelDielectric(float cosI, float cosT, float n1, float n2) {
    float rs = (n1 * cosI - n2 * cosT) / (n1 * cosI + n2 * cosT);
    float rp = (n1 * cosT - n2 * cosI) / (n1 * cosT + n2 * cosI);
    return clamp(0.5 * (rs * rs + rp * rp), 0.0, 1.0);
}

// ---------------------------------------------------------------------------
// Path tracing
// ---------------------------------------------------------------------------
vec3 trace(Ray ray) {
    vec3 radiance = vec3(0.0);
    vec3 throughput = vec3(1.0);
    bool insideGlass = false;
    vec3 absorptionSigma = vec3(0.0);

    for (int depth = 0; depth < 12; ++depth) {
        if (depth >= uMaxDepth) break;

        Hit hit;
        bool hitObject = intersectScene(ray.o, ray.d, 1e30, hit);

        int bulbIndex = -1;
        float bulbT = 1e30;
        bool hitBulb = intersectBulbs(ray.o, ray.d, hitObject ? hit.t : 1e30,
                                      bulbIndex, bulbT);
        if (hitBulb) {
            radiance += throughput * uLightColor[bulbIndex] *
                        (uLightIntensity[bulbIndex] * 0.30);
            break;
        }
        if (!hitObject) break;

        // Beer-Lambert absorption over the segment travelled inside glass.
        if (insideGlass) {
            throughput *= exp(-absorptionSigma * hit.t);
        }

        vec3 n = hit.n;
        vec3 wo = -ray.d;
        int id = hit.id;

        if (uMatType[id] == 1) {
            // Dielectric glass: Fresnel reflection / refraction (delta BSDF).
            bool entering = hit.front;
            float etaI = entering ? 1.0 : uMatIOR[id];
            float etaT = entering ? uMatIOR[id] : 1.0;
            float eta = etaI / etaT;
            float cosI = clamp(-dot(ray.d, n), 0.0, 1.0);
            float sin2T = eta * eta * (1.0 - cosI * cosI);
            bool tir = sin2T >= 1.0;
            float fresnel = 1.0;
            if (!tir) {
                float cosT = sqrt(max(0.0, 1.0 - sin2T));
                fresnel = fresnelDielectric(cosI, cosT, etaI, etaT);
            }

            bool doReflect = tir || (rnd() < fresnel);
            if (doReflect) {
                ray.o = hit.p + n * EPS;
                ray.d = normalize(reflect(ray.d, n));
            } else {
                vec3 refracted = refract(ray.d, n, eta);
                if (dot(refracted, refracted) < 1e-8) {
                    ray.o = hit.p + n * EPS;
                    ray.d = normalize(reflect(ray.d, n));
                } else {
                    ray.o = hit.p - n * EPS;
                    ray.d = normalize(refracted);
                    if (entering) {
                        insideGlass = true;
                        absorptionSigma =
                            -log(clamp(uMatDiffuse[id], vec3(0.001), vec3(1.0)));
                    } else {
                        insideGlass = false;
                        absorptionSigma = vec3(0.0);
                    }
                }
            }
        } else {
            // Next-event estimation: direct illumination from the point lights.
            for (int i = 0; i < MAX_LIGHTS; ++i) {
                if (i >= uLightCount || uLightEnabled[i] == 0) continue;
                if (uLightIntensity[i] <= 0.0) continue;

                vec3 toLight = uLightPos[i] - hit.p;
                float dist2 = dot(toLight, toLight);
                if (dist2 < 1e-6) continue;
                float dist = sqrt(dist2);
                vec3 wi = toLight / dist;
                float cosI = dot(n, wi);
                if (cosI <= 0.0) continue;

                vec3 f = evalBlinnPhong(id, n, wo, wi);
                if (f.r <= 0.0 && f.g <= 0.0 && f.b <= 0.0) continue;

                vec3 shadowOrigin = hit.p + n * EPS;
                if (occluded(shadowOrigin, wi, dist - EPS)) continue;

                vec3 Li = uLightColor[i] * (uLightIntensity[i] / dist2);
                radiance += throughput * f * Li * cosI;
            }

            vec3 wi;
            vec3 weight;
            if (!sampleBlinnPhong(id, n, wo, wi, weight)) break;

            throughput *= weight;
            ray.o = hit.p + n * EPS;
            ray.d = wi;
        }

        if (depth >= 3) {
            float p = clamp(max(max(throughput.r, throughput.g), throughput.b),
                            0.05, 0.95);
            if (rnd() > p) break;
            throughput /= p;
        }
        if (max(max(throughput.r, throughput.g), throughput.b) < 1e-6) break;
    }

    return min(radiance, vec3(48.0));
}

void main() {
    ivec2 pixel = ivec2(gl_FragCoord.xy);
    uint seed = hashU(uint(pixel.x) + hashU(uint(pixel.y) +
                           hashU(uint(uSampleIndex) + 0x9e3779b9u)));
    rngState = seed;

    vec2 jitter = vec2(rnd(), rnd());
    Ray ray = generateCameraRay(vec2(pixel) + jitter);
    vec3 current = trace(ray);

    vec3 previous = vec3(0.0);
    if (uSampleCount > 0) {
        previous = texture(uPrev, vUV).rgb;
    }
    fragColor = vec4(previous + current, 1.0);
}
