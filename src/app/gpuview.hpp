#pragma once

#include <QElapsedTimer>
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLWidget>
#include <QPoint>
#include <QTimer>

#include <memory>

#include "../core/scene.hpp"

class QOpenGLFramebufferObject;
class QOpenGLShaderProgram;

// OpenGL 3.3 GPU path tracer. The scene is uploaded to a fragment shader that
// performs backward Monte-Carlo path tracing with Blinn-Phong materials and
// progressive accumulation into two RGBA32F framebuffers.
class GpuRenderWidget : public QOpenGLWidget, protected QOpenGLFunctions_3_3_Core {
    Q_OBJECT
public:
    explicit GpuRenderWidget(QWidget* parent = nullptr);
    ~GpuRenderWidget() override;

    void setScene(const pt::Scene& scene);
    void setCamera(const pt::Camera& camera);
    void setProjection(pt::ProjectionType projection);
    void setFovDegrees(float fovDegrees);
    void setOrthoHeight(float orthoHeight);
    void setRenderSize(int width, int height);
    void setMaxSamples(int maxSamples);
    void setExposure(float exposure);
    void setPaused(bool paused);

    void resetRender();
    QImage renderImage();
    QSize renderSize() const { return {renderWidth_, renderHeight_}; }
    pt::Camera camera() const { return camera_; }

signals:
    void progressChanged(int samples, int maxSamples, double seconds, double samplesPerSecond);
    void errorOccurred(const QString& message);
    void orthoHeightChanged(double height);

protected:
    void initializeGL() override;
    void resizeGL(int w, int h) override;
    void paintGL() override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;

private:
    bool initShaders();
    bool initFramebuffers();
    void destroyFramebuffers();
    void cleanupGL();
    void uploadSceneUniforms();
    void tracePass();
    void displayPass();
    void drawFullscreen();
    void emitProgress();
    void startFrameTimer();
    void stopFrameTimer();
    void orbitCamera(const QPoint& delta);
    void panCamera(const QPoint& delta);

    std::unique_ptr<QOpenGLShaderProgram> traceProgram_;
    std::unique_ptr<QOpenGLShaderProgram> displayProgram_;
    std::unique_ptr<QOpenGLFramebufferObject> fbo_[2];

    GLuint vao_ = 0;
    GLuint vbo_ = 0;
    bool glReady_ = false;
    bool fboReady_ = false;
    bool shaderError_ = false;
    bool resourcesCreated_ = false;

    pt::Scene scene_;
    pt::Camera camera_;

    int renderWidth_ = 640;
    int renderHeight_ = 480;
    int samples_ = 0;
    int maxSamples_ = 256;
    int latestIndex_ = 1;
    float exposure_ = 0.4f;
    bool paused_ = false;

    QTimer frameTimer_;
    QElapsedTimer renderTimer_;
    qint64 lastProgressMs_ = -1000;

    bool dragging_ = false;
    bool panning_ = false;
    QPoint lastMousePos_;
};
