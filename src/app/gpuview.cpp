#include "gpuview.hpp"

#include <QImage>
#include <QMouseEvent>
#include <QOpenGLFramebufferObject>
#include <QOpenGLShaderProgram>
#include <QSurfaceFormat>
#include <QVector3D>
#include <QWheelEvent>

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace {

constexpr int kMaxObjects = 16;
constexpr int kMaxLights = 2;
constexpr float kPi = 3.14159265358979323846f;

float linearToSRGB(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    if (c <= 0.0031308f) return 12.92f * c;
    return 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

float acesToneMap(float x) {
    x = std::max(0.0f, x);
    const float a = 2.51f;
    const float b = 0.03f;
    const float c = 2.43f;
    const float d = 0.59f;
    const float e = 0.14f;
    return std::clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0f, 1.0f);
}

}  // namespace

GpuRenderWidget::GpuRenderWidget(QWidget* parent) : QOpenGLWidget(parent) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(false);
    setCursor(Qt::OpenHandCursor);
    setMinimumSize(320, 240);

    frameTimer_.setInterval(0);
    connect(&frameTimer_, &QTimer::timeout, this, qOverload<>(&QWidget::update));
}

GpuRenderWidget::~GpuRenderWidget() {
    if (context()) {
        makeCurrent();
        cleanupGL();
        doneCurrent();
    }
}

void GpuRenderWidget::setScene(const pt::Scene& scene) {
    scene_ = scene;
    resetRender();
}

void GpuRenderWidget::setCamera(const pt::Camera& camera) {
    camera_ = camera;
    resetRender();
}

void GpuRenderWidget::setProjection(pt::ProjectionType projection) {
    if (camera_.projection == projection) return;
    camera_.projection = projection;
    resetRender();
}

void GpuRenderWidget::setFovDegrees(float fovDegrees) {
    camera_.fovDegrees = std::clamp(fovDegrees, 5.0f, 120.0f);
    resetRender();
}

void GpuRenderWidget::setOrthoHeight(float orthoHeight) {
    camera_.orthoHeight = std::clamp(orthoHeight, 0.2f, 30.0f);
    resetRender();
}

void GpuRenderWidget::setRenderSize(int width, int height) {
    width = std::max(1, width);
    height = std::max(1, height);
    if (width == renderWidth_ && height == renderHeight_) return;

    renderWidth_ = width;
    renderHeight_ = height;
    if (glReady_) {
        makeCurrent();
        destroyFramebuffers();
        doneCurrent();
    }
    resetRender();
}

void GpuRenderWidget::setMaxSamples(int maxSamples) {
    maxSamples_ = std::max(1, maxSamples);
    if (samples_ >= maxSamples_) {
        stopFrameTimer();
    } else if (!paused_) {
        startFrameTimer();
    }
    emitProgress();
    update();
}

void GpuRenderWidget::setExposure(float exposure) {
    exposure_ = std::max(0.001f, exposure);
    update();
}

void GpuRenderWidget::setPaused(bool paused) {
    paused_ = paused;
    if (paused_) {
        stopFrameTimer();
    } else if (samples_ < maxSamples_) {
        startFrameTimer();
    }
    update();
}

void GpuRenderWidget::resetRender() {
    samples_ = 0;
    latestIndex_ = 1;
    renderTimer_.restart();
    lastProgressMs_ = -1000;
    emitProgress();
    if (!paused_ && glReady_) startFrameTimer();
    update();
}

void GpuRenderWidget::startFrameTimer() {
    if (!frameTimer_.isActive()) frameTimer_.start();
}

void GpuRenderWidget::stopFrameTimer() {
    if (frameTimer_.isActive()) frameTimer_.stop();
}

void GpuRenderWidget::initializeGL() {
    initializeOpenGLFunctions();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    const float vertices[] = {-1.0f, -1.0f, 1.0f, -1.0f,
                              -1.0f,  1.0f, 1.0f,  1.0f};
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), nullptr);
    glBindVertexArray(0);
    resourcesCreated_ = true;

    glReady_ = true;
    if (!initShaders()) {
        shaderError_ = true;
        return;
    }

    renderTimer_.restart();
    resetRender();
}

bool GpuRenderWidget::initShaders() {
    traceProgram_ = std::make_unique<QOpenGLShaderProgram>();
    if (!traceProgram_->addShaderFromSourceFile(QOpenGLShader::Vertex,
                                                QStringLiteral(":/shaders/fullscreen.vert")) ||
        !traceProgram_->addShaderFromSourceFile(QOpenGLShader::Fragment,
                                                QStringLiteral(":/shaders/path_trace.frag")) ||
        !traceProgram_->link()) {
        emit errorOccurred(QStringLiteral("Ошибка компиляции path tracing шейдера:\n%1")
                               .arg(traceProgram_->log()));
        return false;
    }

    displayProgram_ = std::make_unique<QOpenGLShaderProgram>();
    if (!displayProgram_->addShaderFromSourceFile(QOpenGLShader::Vertex,
                                                  QStringLiteral(":/shaders/fullscreen.vert")) ||
        !displayProgram_->addShaderFromSourceFile(QOpenGLShader::Fragment,
                                                  QStringLiteral(":/shaders/display.frag")) ||
        !displayProgram_->link()) {
        emit errorOccurred(QStringLiteral("Ошибка компиляции display шейдера:\n%1")
                               .arg(displayProgram_->log()));
        return false;
    }
    return true;
}

bool GpuRenderWidget::initFramebuffers() {
    destroyFramebuffers();

    QOpenGLFramebufferObjectFormat format;
    format.setAttachment(QOpenGLFramebufferObject::NoAttachment);
    format.setTextureTarget(GL_TEXTURE_2D);
    format.setInternalTextureFormat(GL_RGBA32F);
    format.setSamples(0);

    fbo_[0] = std::make_unique<QOpenGLFramebufferObject>(renderWidth_, renderHeight_, format);
    fbo_[1] = std::make_unique<QOpenGLFramebufferObject>(renderWidth_, renderHeight_, format);
    if (!fbo_[0]->isValid() || !fbo_[1]->isValid()) {
        emit errorOccurred(QStringLiteral("Не удалось создать float FBO для GPU-рендера."));
        destroyFramebuffers();
        return false;
    }

    fboReady_ = true;
    latestIndex_ = 1;
    return true;
}

void GpuRenderWidget::destroyFramebuffers() {
    fbo_[0].reset();
    fbo_[1].reset();
    fboReady_ = false;
}

void GpuRenderWidget::cleanupGL() {
    if (!resourcesCreated_) return;
    destroyFramebuffers();
    traceProgram_.reset();
    displayProgram_.reset();
    if (vbo_ != 0) {
        glDeleteBuffers(1, &vbo_);
        vbo_ = 0;
    }
    if (vao_ != 0) {
        glDeleteVertexArrays(1, &vao_);
        vao_ = 0;
    }
    resourcesCreated_ = false;
    glReady_ = false;
}

void GpuRenderWidget::resizeGL(int w, int h) {
    glViewport(0, 0, w, h);
}

void GpuRenderWidget::uploadSceneUniforms() {
    std::array<GLint, kMaxObjects> types{};
    std::array<GLfloat, kMaxObjects * 3> centers{};
    std::array<GLfloat, kMaxObjects> radii{};
    std::array<GLfloat, kMaxObjects * 3> boxMin{};
    std::array<GLfloat, kMaxObjects * 3> boxMax{};
    std::array<GLfloat, kMaxObjects * 3> quadOrigin{};
    std::array<GLfloat, kMaxObjects * 3> quadU{};
    std::array<GLfloat, kMaxObjects * 3> quadV{};
    std::array<GLint, kMaxObjects> matType{};
    std::array<GLfloat, kMaxObjects * 3> diffuse{};
    std::array<GLfloat, kMaxObjects * 3> specular{};
    std::array<GLfloat, kMaxObjects> specStrength{};
    std::array<GLfloat, kMaxObjects> shininess{};
    std::array<GLfloat, kMaxObjects> ior{};

    const int objectCount = std::min<int>(kMaxObjects, static_cast<int>(scene_.objects.size()));
    for (int i = 0; i < objectCount; ++i) {
        const pt::Object& o = scene_.objects[i];
        types[i] = static_cast<GLint>(o.primitive);
        centers[i * 3 + 0] = o.center.x;
        centers[i * 3 + 1] = o.center.y;
        centers[i * 3 + 2] = o.center.z;
        radii[i] = o.radius;
        boxMin[i * 3 + 0] = o.boxMin.x;
        boxMin[i * 3 + 1] = o.boxMin.y;
        boxMin[i * 3 + 2] = o.boxMin.z;
        boxMax[i * 3 + 0] = o.boxMax.x;
        boxMax[i * 3 + 1] = o.boxMax.y;
        boxMax[i * 3 + 2] = o.boxMax.z;
        quadOrigin[i * 3 + 0] = o.quadOrigin.x;
        quadOrigin[i * 3 + 1] = o.quadOrigin.y;
        quadOrigin[i * 3 + 2] = o.quadOrigin.z;
        quadU[i * 3 + 0] = o.quadU.x;
        quadU[i * 3 + 1] = o.quadU.y;
        quadU[i * 3 + 2] = o.quadU.z;
        quadV[i * 3 + 0] = o.quadV.x;
        quadV[i * 3 + 1] = o.quadV.y;
        quadV[i * 3 + 2] = o.quadV.z;
        matType[i] = static_cast<GLint>(o.material.type);
        diffuse[i * 3 + 0] = o.material.color.x;
        diffuse[i * 3 + 1] = o.material.color.y;
        diffuse[i * 3 + 2] = o.material.color.z;
        specular[i * 3 + 0] = o.material.specularColor.x;
        specular[i * 3 + 1] = o.material.specularColor.y;
        specular[i * 3 + 2] = o.material.specularColor.z;
        specStrength[i] = o.material.specularStrength;
        shininess[i] = o.material.shininess;
        ior[i] = o.material.ior;
    }

    traceProgram_->setUniformValue("uObjectCount", objectCount);
    glUniform1iv(traceProgram_->uniformLocation("uObjType"), kMaxObjects, types.data());
    glUniform3fv(traceProgram_->uniformLocation("uObjCenter"), kMaxObjects, centers.data());
    glUniform1fv(traceProgram_->uniformLocation("uObjRadius"), kMaxObjects, radii.data());
    glUniform3fv(traceProgram_->uniformLocation("uObjBoxMin"), kMaxObjects, boxMin.data());
    glUniform3fv(traceProgram_->uniformLocation("uObjBoxMax"), kMaxObjects, boxMax.data());
    glUniform3fv(traceProgram_->uniformLocation("uObjQuadOrigin"), kMaxObjects,
                 quadOrigin.data());
    glUniform3fv(traceProgram_->uniformLocation("uObjQuadU"), kMaxObjects, quadU.data());
    glUniform3fv(traceProgram_->uniformLocation("uObjQuadV"), kMaxObjects, quadV.data());
    glUniform1iv(traceProgram_->uniformLocation("uMatType"), kMaxObjects, matType.data());
    glUniform3fv(traceProgram_->uniformLocation("uMatDiffuse"), kMaxObjects, diffuse.data());
    glUniform3fv(traceProgram_->uniformLocation("uMatSpecular"), kMaxObjects, specular.data());
    glUniform1fv(traceProgram_->uniformLocation("uMatSpecStrength"), kMaxObjects,
                 specStrength.data());
    glUniform1fv(traceProgram_->uniformLocation("uMatShininess"), kMaxObjects,
                 shininess.data());
    glUniform1fv(traceProgram_->uniformLocation("uMatIOR"), kMaxObjects, ior.data());

    std::array<GLfloat, kMaxLights * 3> lightPos{};
    std::array<GLfloat, kMaxLights * 3> lightColor{};
    std::array<GLfloat, kMaxLights> lightIntensity{};
    std::array<GLint, kMaxLights> lightEnabled{};
    std::array<GLfloat, kMaxLights> lightRadius{};

    const int lightCount = std::min<int>(kMaxLights, static_cast<int>(scene_.lights.size()));
    for (int i = 0; i < lightCount; ++i) {
        const pt::PointLight& l = scene_.lights[i];
        lightPos[i * 3 + 0] = l.position.x;
        lightPos[i * 3 + 1] = l.position.y;
        lightPos[i * 3 + 2] = l.position.z;
        lightColor[i * 3 + 0] = l.color.x;
        lightColor[i * 3 + 1] = l.color.y;
        lightColor[i * 3 + 2] = l.color.z;
        lightIntensity[i] = l.intensity;
        lightEnabled[i] = l.enabled ? 1 : 0;
        lightRadius[i] = l.bulbRadius;
    }
    traceProgram_->setUniformValue("uLightCount", lightCount);
    glUniform3fv(traceProgram_->uniformLocation("uLightPos"), kMaxLights, lightPos.data());
    glUniform3fv(traceProgram_->uniformLocation("uLightColor"), kMaxLights, lightColor.data());
    glUniform1fv(traceProgram_->uniformLocation("uLightIntensity"), kMaxLights,
                 lightIntensity.data());
    glUniform1iv(traceProgram_->uniformLocation("uLightEnabled"), kMaxLights,
                 lightEnabled.data());
    glUniform1fv(traceProgram_->uniformLocation("uLightRadius"), kMaxLights, lightRadius.data());

    traceProgram_->setUniformValue("uCamPos",
                                   QVector3D(camera_.position.x, camera_.position.y,
                                             camera_.position.z));
    traceProgram_->setUniformValue("uCamTarget",
                                   QVector3D(camera_.target.x, camera_.target.y,
                                             camera_.target.z));
    traceProgram_->setUniformValue("uCamUp",
                                   QVector3D(camera_.up.x, camera_.up.y, camera_.up.z));
    traceProgram_->setUniformValue("uFovRad", camera_.fovDegrees * kPi / 180.0f);
    traceProgram_->setUniformValue("uProjection",
                                   camera_.projection == pt::ProjectionType::Perspective ? 0 : 1);
    traceProgram_->setUniformValue("uOrthoHeight", camera_.orthoHeight);
    traceProgram_->setUniformValue("uResolution",
                                   QVector2D(static_cast<float>(renderWidth_),
                                             static_cast<float>(renderHeight_)));
    traceProgram_->setUniformValue("uSampleIndex", samples_);
    traceProgram_->setUniformValue("uSampleCount", samples_);
    traceProgram_->setUniformValue("uMaxDepth", std::clamp(scene_.maxDepth, 1, 12));
    traceProgram_->setUniformValue("uPrev", 0);
}

void GpuRenderWidget::tracePass() {
    if (!traceProgram_ || !fboReady_) return;

    const int writeIndex = 1 - latestIndex_;
    fbo_[writeIndex]->bind();
    glViewport(0, 0, renderWidth_, renderHeight_);
    glDisable(GL_DEPTH_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    traceProgram_->bind();
    uploadSceneUniforms();

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fbo_[latestIndex_]->texture());
    drawFullscreen();
    traceProgram_->release();

    latestIndex_ = writeIndex;
}

void GpuRenderWidget::displayPass() {
    if (!displayProgram_ || !fboReady_) return;

    glBindFramebuffer(GL_FRAMEBUFFER, defaultFramebufferObject());
    const int deviceW = std::max(1, static_cast<int>(std::lround(width() * devicePixelRatioF())));
    const int deviceH = std::max(1, static_cast<int>(std::lround(height() * devicePixelRatioF())));
    glViewport(0, 0, deviceW, deviceH);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    const float widgetAspect = static_cast<float>(deviceW) / static_cast<float>(deviceH);
    const float renderAspect = static_cast<float>(renderWidth_) / static_cast<float>(renderHeight_);
    int vx = 0;
    int vy = 0;
    int vw = deviceW;
    int vh = deviceH;
    if (widgetAspect > renderAspect) {
        vw = static_cast<int>(std::lround(deviceH * renderAspect));
        vx = (deviceW - vw) / 2;
    } else {
        vh = static_cast<int>(std::lround(deviceW / renderAspect));
        vy = (deviceH - vh) / 2;
    }
    glViewport(vx, vy, std::max(1, vw), std::max(1, vh));

    displayProgram_->bind();
    displayProgram_->setUniformValue("uAccum", 0);
    displayProgram_->setUniformValue("uSamples", samples_);
    displayProgram_->setUniformValue("uExposure", exposure_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, fbo_[latestIndex_]->texture());
    drawFullscreen();
    displayProgram_->release();

    glViewport(0, 0, deviceW, deviceH);
}

void GpuRenderWidget::drawFullscreen() {
    glBindVertexArray(vao_);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
}

void GpuRenderWidget::paintGL() {
    if (!glReady_ || shaderError_) {
        glClearColor(0.04f, 0.04f, 0.05f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }

    if (!fboReady_ && !initFramebuffers()) {
        glClearColor(0.1f, 0.02f, 0.02f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }

    if (!paused_ && samples_ < maxSamples_) {
        tracePass();
        ++samples_;

        const qint64 now = renderTimer_.elapsed();
        if (samples_ >= maxSamples_ || now - lastProgressMs_ >= 100) {
            emitProgress();
            lastProgressMs_ = now;
        }
        if (samples_ >= maxSamples_) stopFrameTimer();
    }

    displayPass();
}

void GpuRenderWidget::emitProgress() {
    const double seconds = renderTimer_.isValid()
                               ? static_cast<double>(renderTimer_.elapsed()) / 1000.0
                               : 0.0;
    const double sps = seconds > 1e-6 ? static_cast<double>(samples_) / seconds : 0.0;
    emit progressChanged(samples_, maxSamples_, seconds, sps);
}

void GpuRenderWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        dragging_ = true;
        panning_ = (event->modifiers() & Qt::ShiftModifier) != 0;
        lastMousePos_ = event->position().toPoint();
        setCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    QOpenGLWidget::mousePressEvent(event);
}

void GpuRenderWidget::mouseMoveEvent(QMouseEvent* event) {
    if (!dragging_) {
        QOpenGLWidget::mouseMoveEvent(event);
        return;
    }

    const QPoint pos = event->position().toPoint();
    const QPoint delta = pos - lastMousePos_;
    lastMousePos_ = pos;
    if (delta.isNull()) return;

    if (panning_) {
        panCamera(delta);
    } else {
        orbitCamera(delta);
    }
    resetRender();
    event->accept();
}

void GpuRenderWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        dragging_ = false;
        panning_ = false;
        setCursor(Qt::OpenHandCursor);
        event->accept();
        return;
    }
    QOpenGLWidget::mouseReleaseEvent(event);
}

void GpuRenderWidget::wheelEvent(QWheelEvent* event) {
    const float steps = static_cast<float>(event->angleDelta().y()) / 120.0f;
    if (std::fabs(steps) < 1e-4f) {
        event->ignore();
        return;
    }

    const float factor = std::pow(0.88f, steps);
    if (camera_.projection == pt::ProjectionType::Orthographic) {
        camera_.orthoHeight = std::clamp(camera_.orthoHeight * factor, 0.3f, 25.0f);
        emit orthoHeightChanged(camera_.orthoHeight);
    } else {
        pt::Vec3 offset = camera_.position - camera_.target;
        float radius = length(offset);
        if (radius < 1e-4f) {
            event->accept();
            return;
        }
        radius = std::clamp(radius * factor, 0.35f, 20.0f);
        camera_.position = camera_.target + normalize(offset) * radius;
    }

    resetRender();
    event->accept();
}

void GpuRenderWidget::orbitCamera(const QPoint& delta) {
    pt::Vec3 offset = camera_.position - camera_.target;
    const float radius = length(offset);
    if (radius < 1e-4f) return;

    float yaw = std::atan2(offset.x, offset.z);
    float pitch = std::asin(std::clamp(offset.y / radius, -1.0f, 1.0f));

    yaw -= static_cast<float>(delta.x()) * 0.005f;
    pitch += static_cast<float>(delta.y()) * 0.005f;
    pitch = std::clamp(pitch, -1.45f, 1.45f);

    const float cosPitch = std::cos(pitch);
    offset = {std::sin(yaw) * cosPitch, std::sin(pitch), std::cos(yaw) * cosPitch};
    camera_.position = camera_.target + offset * radius;
}

void GpuRenderWidget::panCamera(const QPoint& delta) {
    const pt::Vec3 forward = normalize(camera_.target - camera_.position);
    pt::Vec3 right = cross(forward, camera_.up);
    if (length(right) < 1e-6f) right = cross(forward, pt::Vec3(0.0f, 0.0f, 1.0f));
    right = normalize(right);
    const pt::Vec3 up = normalize(cross(right, forward));

    float worldPerPixel = camera_.orthoHeight / static_cast<float>(std::max(1, height()));
    if (camera_.projection == pt::ProjectionType::Perspective) {
        const float distance = length(camera_.position - camera_.target);
        worldPerPixel = 2.0f * distance * std::tan(camera_.fovDegrees * kPi / 360.0f) /
                        static_cast<float>(std::max(1, height()));
    }

    const pt::Vec3 move = right * (-static_cast<float>(delta.x()) * worldPerPixel) +
                          up * (static_cast<float>(delta.y()) * worldPerPixel);
    camera_.position += move;
    camera_.target += move;
}

QImage GpuRenderWidget::renderImage() {
    if (!glReady_ || !fboReady_ || samples_ <= 0) return {};

    makeCurrent();
    const int width = renderWidth_;
    const int height = renderHeight_;
    std::vector<float> data(static_cast<size_t>(width) * height * 4, 0.0f);

    glBindFramebuffer(GL_FRAMEBUFFER, fbo_[latestIndex_]->handle());
    glReadBuffer(GL_COLOR_ATTACHMENT0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_FLOAT, data.data());
    doneCurrent();

    QImage image(width, height, QImage::Format_RGB888);
    const float scale = exposure_ / static_cast<float>(samples_);
    for (int y = 0; y < height; ++y) {
        const int srcY = height - 1 - y;
        uchar* dst = image.scanLine(y);
        for (int x = 0; x < width; ++x) {
            const size_t idx = (static_cast<size_t>(srcY) * width + x) * 4;
            const float r = acesToneMap(data[idx + 0] * scale);
            const float g = acesToneMap(data[idx + 1] * scale);
            const float b = acesToneMap(data[idx + 2] * scale);
            dst[x * 3 + 0] = static_cast<uchar>(std::lround(255.0f * linearToSRGB(r)));
            dst[x * 3 + 1] = static_cast<uchar>(std::lround(255.0f * linearToSRGB(g)));
            dst[x * 3 + 2] = static_cast<uchar>(std::lround(255.0f * linearToSRGB(b)));
        }
    }
    return image;
}
