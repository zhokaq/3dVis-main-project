#pragma once

#include <QMainWindow>
#include <utility>
#include <vector>

#include "../core/scene.hpp"

class QCheckBox;
class QComboBox;
class QGroupBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QSpinBox;
class QTimer;

class DoubleSlider;
class GpuRenderWidget;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

private:
    QGroupBox* buildCameraGroup();
    QGroupBox* buildLightGroup();
    QGroupBox* buildObjectGroup();
    QGroupBox* buildRenderGroup();

    void updateProjectionControls();
    void updateSecondLightEnabled();
    void updateMaterialUi();
    void currentMaterialIndex(int& comboIndex, int& objectIndex) const;

    void scheduleSceneUpdate();
    void applyScene();
    void resetCamera();
    void onPauseToggled(bool paused);
    void saveImage();
    void onProgress(int samples, int maxSamples, double seconds, double samplesPerSecond);

    pt::Scene scene_;
    pt::Camera camera_;
    std::vector<int> editableObjectIndices_;

    int width_ = 640;
    int height_ = 480;
    int maxSamples_ = 256;
    std::vector<std::pair<int, int>> resolutions_ = {
        {320, 240}, {480, 360}, {640, 480}, {800, 600}, {1024, 768}};

    GpuRenderWidget* renderView_ = nullptr;

    // Camera widgets
    QComboBox* projectionCombo_ = nullptr;
    DoubleSlider* fovSlider_ = nullptr;
    DoubleSlider* orthoHeightSlider_ = nullptr;
    QPushButton* resetCameraButton_ = nullptr;

    // Light widgets
    DoubleSlider* mainLightIntensity_ = nullptr;
    QPushButton* mainLightColorButton_ = nullptr;
    DoubleSlider* mainLightX_ = nullptr;
    DoubleSlider* mainLightY_ = nullptr;
    DoubleSlider* mainLightZ_ = nullptr;

    QCheckBox* secondLightCheck_ = nullptr;
    DoubleSlider* secondLightIntensity_ = nullptr;
    QPushButton* secondLightColorButton_ = nullptr;
    DoubleSlider* secondLightX_ = nullptr;
    DoubleSlider* secondLightY_ = nullptr;
    DoubleSlider* secondLightZ_ = nullptr;

    // Material widgets
    QComboBox* objectCombo_ = nullptr;
    QComboBox* materialTypeCombo_ = nullptr;
    QLabel* materialColorLabel_ = nullptr;
    QPushButton* materialColorButton_ = nullptr;
    QLabel* specularColorLabel_ = nullptr;
    QPushButton* specularColorButton_ = nullptr;
    DoubleSlider* specularStrength_ = nullptr;
    DoubleSlider* shininess_ = nullptr;
    DoubleSlider* iorSlider_ = nullptr;

    // Render widgets
    QComboBox* resolutionCombo_ = nullptr;
    QSpinBox* maxSamplesSpin_ = nullptr;
    DoubleSlider* exposureSlider_ = nullptr;
    QPushButton* restartButton_ = nullptr;
    QPushButton* pauseButton_ = nullptr;
    QPushButton* saveButton_ = nullptr;
    QProgressBar* progressBar_ = nullptr;
    QLabel* statusLabel_ = nullptr;

    QTimer* sceneUpdateTimer_ = nullptr;
};
