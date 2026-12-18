#include "mainwindow.hpp"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>

#include "../core/default_scene.hpp"
#include "doubleslider.hpp"
#include "gpuview.hpp"

namespace {

float linearToSRGB(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    if (c <= 0.0031308f) return 12.92f * c;
    return 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
}

float srgbToLinear(float c) {
    c = std::clamp(c, 0.0f, 1.0f);
    if (c <= 0.04045f) return c / 12.92f;
    return std::pow((c + 0.055f) / 1.055f, 2.4f);
}

QColor vecToQColor(const pt::Vec3& c) {
    return QColor::fromRgbF(std::clamp(linearToSRGB(c.x), 0.0f, 1.0f),
                            std::clamp(linearToSRGB(c.y), 0.0f, 1.0f),
                            std::clamp(linearToSRGB(c.z), 0.0f, 1.0f));
}

pt::Vec3 qColorToVec(const QColor& c) {
    return {srgbToLinear(static_cast<float>(c.redF())),
            srgbToLinear(static_cast<float>(c.greenF())),
            srgbToLinear(static_cast<float>(c.blueF()))};
}

void updateColorButton(QPushButton* button, const pt::Vec3& color) {
    const QColor qc = vecToQColor(color);
    const double brightness = 0.299 * qc.redF() + 0.587 * qc.greenF() + 0.114 * qc.blueF();
    const QString foreground = brightness > 0.55 ? QStringLiteral("#111111")
                                                 : QStringLiteral("#ffffff");
    button->setText(qc.name(QColor::HexRgb).toUpper());
    button->setStyleSheet(
        QString("QPushButton { background-color: %1; color: %2; border: 1px solid #555; "
                "border-radius: 3px; padding: 4px 8px; }")
            .arg(qc.name(), foreground));
    button->setMinimumHeight(26);
}

bool chooseColor(pt::Vec3& color, QWidget* parent, const QString& title) {
    const QColor initial = vecToQColor(color);
    const QColor chosen = QColorDialog::getColor(initial, parent, title);
    if (!chosen.isValid()) return false;
    color = qColorToVec(chosen);
    return true;
}

}  // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    scene_ = pt::makeDefaultScene();
    camera_ = pt::makeDefaultCamera();

    for (int i = 0; i < static_cast<int>(scene_.objects.size()); ++i) {
        if (scene_.objects[i].editable) editableObjectIndices_.push_back(i);
    }

    setWindowTitle(QStringLiteral("3dVis — GPU Cornell Box Path Tracer (OpenGL / Qt 6)"));
    resize(1220, 800);

    auto* central = new QWidget(this);
    auto* mainLayout = new QHBoxLayout(central);
    mainLayout->setContentsMargins(6, 6, 6, 6);
    mainLayout->setSpacing(6);

    renderView_ = new GpuRenderWidget(central);
    renderView_->setScene(scene_);
    renderView_->setCamera(camera_);
    renderView_->setRenderSize(width_, height_);
    renderView_->setMaxSamples(maxSamples_);
    renderView_->setExposure(0.4f);
    mainLayout->addWidget(renderView_, 1);

    auto* scroll = new QScrollArea(central);
    scroll->setWidgetResizable(true);
    scroll->setMinimumWidth(400);
    scroll->setMaximumWidth(450);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    auto* panel = new QWidget(scroll);
    auto* panelLayout = new QVBoxLayout(panel);
    panelLayout->setContentsMargins(6, 6, 6, 6);
    panelLayout->setSpacing(8);

    panelLayout->addWidget(buildCameraGroup());
    panelLayout->addWidget(buildLightGroup());
    panelLayout->addWidget(buildObjectGroup());
    panelLayout->addWidget(buildRenderGroup());
    panelLayout->addStretch(1);

    scroll->setWidget(panel);
    mainLayout->addWidget(scroll, 0);
    setCentralWidget(central);

    sceneUpdateTimer_ = new QTimer(this);
    sceneUpdateTimer_->setSingleShot(true);
    connect(sceneUpdateTimer_, &QTimer::timeout, this, &MainWindow::applyScene);

    connect(renderView_, &GpuRenderWidget::progressChanged, this, &MainWindow::onProgress);
    connect(renderView_, &GpuRenderWidget::errorOccurred, this, [this](const QString& message) {
        statusLabel_->setText(message);
        QMessageBox::warning(this, QStringLiteral("OpenGL"), message);
    });
    connect(renderView_, &GpuRenderWidget::orthoHeightChanged, this, [this](double value) {
        if (orthoHeightSlider_) orthoHeightSlider_->setValue(value);
        camera_.orthoHeight = static_cast<float>(value);
    });

    updateProjectionControls();
    updateSecondLightEnabled();
    updateMaterialUi();

    QTimer::singleShot(0, renderView_, &GpuRenderWidget::resetRender);
}

QGroupBox* MainWindow::buildCameraGroup() {
    auto* group = new QGroupBox(QStringLiteral("Камера"), this);
    auto* layout = new QVBoxLayout(group);
    layout->setSpacing(4);

    projectionCombo_ = new QComboBox(group);
    projectionCombo_->addItem(QStringLiteral("Перспективная проекция"),
                              static_cast<int>(pt::ProjectionType::Perspective));
    projectionCombo_->addItem(QStringLiteral("Ортографическая проекция"),
                              static_cast<int>(pt::ProjectionType::Orthographic));
    projectionCombo_->setCurrentIndex(camera_.projection == pt::ProjectionType::Perspective ? 0
                                                                                           : 1);
    layout->addWidget(projectionCombo_);

    fovSlider_ = new DoubleSlider(QStringLiteral("Угол обзора, °"), 15.0, 100.0,
                                  camera_.fovDegrees, 0.5, 1, group);
    orthoHeightSlider_ =
        new DoubleSlider(QStringLiteral("Высота орто"), 1.0, 8.0, camera_.orthoHeight, 0.05, 2,
                         group);
    layout->addWidget(fovSlider_);
    layout->addWidget(orthoHeightSlider_);

    resetCameraButton_ = new QPushButton(QStringLiteral("Сбросить камеру"), group);
    layout->addWidget(resetCameraButton_);

    auto* hint = new QLabel(
        QStringLiteral("Мышь:\n"
                       "• ЛКМ + перетаскивание — вращение камеры вокруг сцены\n"
                       "• Shift + ЛКМ — панорамирование\n"
                       "• колесо мыши — приближение / отдаление"),
        group);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #999;"));
    layout->addWidget(hint);

    connect(projectionCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                camera_.projection =
                    static_cast<pt::ProjectionType>(projectionCombo_->itemData(index).toInt());
                renderView_->setProjection(camera_.projection);
                updateProjectionControls();
            });
    connect(fovSlider_, &DoubleSlider::valueChanged, this, [this](double v) {
        camera_.fovDegrees = static_cast<float>(v);
        renderView_->setFovDegrees(camera_.fovDegrees);
    });
    connect(orthoHeightSlider_, &DoubleSlider::valueChanged, this, [this](double v) {
        camera_.orthoHeight = static_cast<float>(v);
        renderView_->setOrthoHeight(camera_.orthoHeight);
    });
    connect(resetCameraButton_, &QPushButton::clicked, this, &MainWindow::resetCamera);

    return group;
}

QGroupBox* MainWindow::buildLightGroup() {
    auto* group = new QGroupBox(QStringLiteral("Освещение (точечные источники)"), this);
    auto* layout = new QVBoxLayout(group);
    layout->setSpacing(4);

    auto* mainLabel = new QLabel(QStringLiteral("<b>Источник 1</b>"), group);
    layout->addWidget(mainLabel);

    mainLightIntensity_ = new DoubleSlider(QStringLiteral("Интенсивность"), 0.0, 100.0,
                                           scene_.lights[0].intensity, 0.5, 1, group);
    layout->addWidget(mainLightIntensity_);

    auto* mainColorRow = new QHBoxLayout();
    auto* mainColorLabel = new QLabel(QStringLiteral("Цвет"), group);
    mainColorLabel->setMinimumWidth(112);
    mainLightColorButton_ = new QPushButton(group);
    mainColorRow->addWidget(mainColorLabel);
    mainColorRow->addWidget(mainLightColorButton_, 1);
    layout->addLayout(mainColorRow);
    updateColorButton(mainLightColorButton_, scene_.lights[0].color);

    mainLightX_ = new DoubleSlider(QStringLiteral("Позиция X"), -2.0, 2.0,
                                   scene_.lights[0].position.x, 0.01, 2, group);
    mainLightY_ = new DoubleSlider(QStringLiteral("Позиция Y"), 0.2, 2.95,
                                   scene_.lights[0].position.y, 0.01, 2, group);
    mainLightZ_ = new DoubleSlider(QStringLiteral("Позиция Z"), -2.0, 2.0,
                                   scene_.lights[0].position.z, 0.01, 2, group);
    layout->addWidget(mainLightX_);
    layout->addWidget(mainLightY_);
    layout->addWidget(mainLightZ_);

    auto* separator = new QFrame(group);
    separator->setFrameShape(QFrame::HLine);
    separator->setFrameShadow(QFrame::Sunken);
    layout->addWidget(separator);

    secondLightCheck_ = new QCheckBox(QStringLiteral("Второй источник включён"), group);
    secondLightCheck_->setChecked(scene_.lights[1].enabled);
    layout->addWidget(secondLightCheck_);

    secondLightIntensity_ = new DoubleSlider(QStringLiteral("Интенсивность"), 0.0, 100.0,
                                             scene_.lights[1].intensity, 0.5, 1, group);
    layout->addWidget(secondLightIntensity_);

    auto* secondColorRow = new QHBoxLayout();
    auto* secondColorLabel = new QLabel(QStringLiteral("Цвет"), group);
    secondColorLabel->setMinimumWidth(112);
    secondLightColorButton_ = new QPushButton(group);
    secondColorRow->addWidget(secondColorLabel);
    secondColorRow->addWidget(secondLightColorButton_, 1);
    layout->addLayout(secondColorRow);
    updateColorButton(secondLightColorButton_, scene_.lights[1].color);

    secondLightX_ = new DoubleSlider(QStringLiteral("Позиция X"), -2.0, 2.0,
                                     scene_.lights[1].position.x, 0.01, 2, group);
    secondLightY_ = new DoubleSlider(QStringLiteral("Позиция Y"), 0.2, 2.95,
                                     scene_.lights[1].position.y, 0.01, 2, group);
    secondLightZ_ = new DoubleSlider(QStringLiteral("Позиция Z"), -2.0, 2.0,
                                     scene_.lights[1].position.z, 0.01, 2, group);
    layout->addWidget(secondLightX_);
    layout->addWidget(secondLightY_);
    layout->addWidget(secondLightZ_);

    connect(mainLightIntensity_, &DoubleSlider::valueChanged, this, [this](double v) {
        scene_.lights[0].intensity = static_cast<float>(v);
        scheduleSceneUpdate();
    });
    connect(mainLightColorButton_, &QPushButton::clicked, this, [this]() {
        if (chooseColor(scene_.lights[0].color, this,
                        QStringLiteral("Цвет основного источника"))) {
            updateColorButton(mainLightColorButton_, scene_.lights[0].color);
            scheduleSceneUpdate();
        }
    });
    connect(mainLightX_, &DoubleSlider::valueChanged, this, [this](double v) {
        scene_.lights[0].position.x = static_cast<float>(v);
        scheduleSceneUpdate();
    });
    connect(mainLightY_, &DoubleSlider::valueChanged, this, [this](double v) {
        scene_.lights[0].position.y = static_cast<float>(v);
        scheduleSceneUpdate();
    });
    connect(mainLightZ_, &DoubleSlider::valueChanged, this, [this](double v) {
        scene_.lights[0].position.z = static_cast<float>(v);
        scheduleSceneUpdate();
    });

    connect(secondLightCheck_, &QCheckBox::toggled, this, [this](bool checked) {
        scene_.lights[1].enabled = checked;
        updateSecondLightEnabled();
        scheduleSceneUpdate();
    });
    connect(secondLightIntensity_, &DoubleSlider::valueChanged, this, [this](double v) {
        scene_.lights[1].intensity = static_cast<float>(v);
        scheduleSceneUpdate();
    });
    connect(secondLightColorButton_, &QPushButton::clicked, this, [this]() {
        if (chooseColor(scene_.lights[1].color, this, QStringLiteral("Цвет второго источника"))) {
            updateColorButton(secondLightColorButton_, scene_.lights[1].color);
            scheduleSceneUpdate();
        }
    });
    connect(secondLightX_, &DoubleSlider::valueChanged, this, [this](double v) {
        scene_.lights[1].position.x = static_cast<float>(v);
        scheduleSceneUpdate();
    });
    connect(secondLightY_, &DoubleSlider::valueChanged, this, [this](double v) {
        scene_.lights[1].position.y = static_cast<float>(v);
        scheduleSceneUpdate();
    });
    connect(secondLightZ_, &DoubleSlider::valueChanged, this, [this](double v) {
        scene_.lights[1].position.z = static_cast<float>(v);
        scheduleSceneUpdate();
    });

    return group;
}

QGroupBox* MainWindow::buildObjectGroup() {
    auto* group = new QGroupBox(QStringLiteral("Объекты и материалы"), this);
    auto* layout = new QVBoxLayout(group);
    layout->setSpacing(4);

    auto* objectLabel = new QLabel(QStringLiteral("Объект"), group);
    layout->addWidget(objectLabel);
    objectCombo_ = new QComboBox(group);
    for (int idx : editableObjectIndices_) {
        objectCombo_->addItem(QString::fromStdString(scene_.objects[idx].name), idx);
    }
    layout->addWidget(objectCombo_);

    auto* typeLabel = new QLabel(QStringLiteral("Тип материала"), group);
    layout->addWidget(typeLabel);
    materialTypeCombo_ = new QComboBox(group);
    materialTypeCombo_->addItem(QStringLiteral("Блинн-Фонг (непрозрачный)"),
                                static_cast<int>(pt::MaterialType::BlinnPhong));
    materialTypeCombo_->addItem(QStringLiteral("Стекло (диэлектрик)"),
                                static_cast<int>(pt::MaterialType::Glass));
    layout->addWidget(materialTypeCombo_);

    auto* colorRow = new QHBoxLayout();
    materialColorLabel_ = new QLabel(QStringLiteral("Диффузный цвет"), group);
    materialColorLabel_->setMinimumWidth(112);
    materialColorButton_ = new QPushButton(group);
    colorRow->addWidget(materialColorLabel_);
    colorRow->addWidget(materialColorButton_, 1);
    layout->addLayout(colorRow);

    auto* specColorRow = new QHBoxLayout();
    specularColorLabel_ = new QLabel(QStringLiteral("Цвет блика"), group);
    specularColorLabel_->setMinimumWidth(112);
    specularColorButton_ = new QPushButton(group);
    specColorRow->addWidget(specularColorLabel_);
    specColorRow->addWidget(specularColorButton_, 1);
    layout->addLayout(specColorRow);

    specularStrength_ =
        new DoubleSlider(QStringLiteral("Сила блика"), 0.0, 1.0, 0.35, 0.01, 2, group);
    shininess_ =
        new DoubleSlider(QStringLiteral("Глянцевость (n)"), 1.0, 2048.0, 48.0, 1.0, 0, group);
    iorSlider_ = new DoubleSlider(QStringLiteral("Преломление (IOR)"), 1.0, 2.5, 1.5, 0.01, 2,
                                  group);
    layout->addWidget(specularStrength_);
    layout->addWidget(shininess_);
    layout->addWidget(iorSlider_);

    auto* hint = new QLabel(
        QStringLiteral("Для непрозрачных и глянцевых поверхностей используется модель "
                       "Блинн-Фонга. Тип «Стекло» включает френелевское отражение и "
                       "преломление, а цвет задаёт оттенок стекла."),
        group);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: #999;"));
    layout->addWidget(hint);

    connect(objectCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int) { updateMaterialUi(); });

    connect(materialTypeCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                int comboIndex = 0, objectIndex = -1;
                currentMaterialIndex(comboIndex, objectIndex);
                if (objectIndex < 0 || index < 0) return;
                scene_.objects[objectIndex].material.type =
                    static_cast<pt::MaterialType>(materialTypeCombo_->itemData(index).toInt());
                updateMaterialUi();
                scheduleSceneUpdate();
            });

    connect(materialColorButton_, &QPushButton::clicked, this, [this]() {
        int comboIndex = 0, objectIndex = -1;
        currentMaterialIndex(comboIndex, objectIndex);
        if (objectIndex < 0) return;
        pt::Material& mat = scene_.objects[objectIndex].material;
        const bool glass = mat.type == pt::MaterialType::Glass;
        const QString title = glass ? QStringLiteral("Оттенок стекла")
                                    : QStringLiteral("Диффузный цвет материала");
        if (chooseColor(mat.color, this, title)) {
            updateColorButton(materialColorButton_, mat.color);
            scheduleSceneUpdate();
        }
    });

    connect(specularColorButton_, &QPushButton::clicked, this, [this]() {
        int comboIndex = 0, objectIndex = -1;
        currentMaterialIndex(comboIndex, objectIndex);
        if (objectIndex < 0) return;
        pt::Material& mat = scene_.objects[objectIndex].material;
        if (chooseColor(mat.specularColor, this, QStringLiteral("Цвет блика"))) {
            updateColorButton(specularColorButton_, mat.specularColor);
            scheduleSceneUpdate();
        }
    });

    connect(specularStrength_, &DoubleSlider::valueChanged, this, [this](double v) {
        int comboIndex = 0, objectIndex = -1;
        currentMaterialIndex(comboIndex, objectIndex);
        if (objectIndex < 0) return;
        scene_.objects[objectIndex].material.specularStrength = static_cast<float>(v);
        scheduleSceneUpdate();
    });

    connect(shininess_, &DoubleSlider::valueChanged, this, [this](double v) {
        int comboIndex = 0, objectIndex = -1;
        currentMaterialIndex(comboIndex, objectIndex);
        if (objectIndex < 0) return;
        scene_.objects[objectIndex].material.shininess = static_cast<float>(v);
        scheduleSceneUpdate();
    });

    connect(iorSlider_, &DoubleSlider::valueChanged, this, [this](double v) {
        int comboIndex = 0, objectIndex = -1;
        currentMaterialIndex(comboIndex, objectIndex);
        if (objectIndex < 0) return;
        scene_.objects[objectIndex].material.ior = static_cast<float>(v);
        scheduleSceneUpdate();
    });

    return group;
}

QGroupBox* MainWindow::buildRenderGroup() {
    auto* group = new QGroupBox(QStringLiteral("Рендеринг (GPU)"), this);
    auto* layout = new QVBoxLayout(group);
    layout->setSpacing(4);

    auto* resolutionRow = new QHBoxLayout();
    auto* resLabel = new QLabel(QStringLiteral("Разрешение"), group);
    resLabel->setMinimumWidth(112);
    resolutionCombo_ = new QComboBox(group);
    for (const auto& res : resolutions_) {
        resolutionCombo_->addItem(
            QStringLiteral("%1 × %2").arg(res.first).arg(res.second));
    }
    resolutionCombo_->setCurrentIndex(2);  // 640 x 480
    resolutionRow->addWidget(resLabel);
    resolutionRow->addWidget(resolutionCombo_, 1);
    layout->addLayout(resolutionRow);

    auto* samplesRow = new QHBoxLayout();
    auto* samplesLabel = new QLabel(QStringLiteral("Макс. сэмплов"), group);
    samplesLabel->setMinimumWidth(112);
    maxSamplesSpin_ = new QSpinBox(group);
    maxSamplesSpin_->setRange(4, 8192);
    maxSamplesSpin_->setValue(maxSamples_);
    maxSamplesSpin_->setSingleStep(32);
    samplesRow->addWidget(samplesLabel);
    samplesRow->addWidget(maxSamplesSpin_, 1);
    layout->addLayout(samplesRow);

    exposureSlider_ = new DoubleSlider(QStringLiteral("Экспозиция"), 0.02, 2.0, 0.4, 0.005, 3,
                                       group);
    layout->addWidget(exposureSlider_);

    auto* buttonRow = new QHBoxLayout();
    restartButton_ = new QPushButton(QStringLiteral("Начать заново"), group);
    pauseButton_ = new QPushButton(QStringLiteral("Пауза"), group);
    pauseButton_->setCheckable(true);
    saveButton_ = new QPushButton(QStringLiteral("Сохранить PNG…"), group);
    buttonRow->addWidget(restartButton_);
    buttonRow->addWidget(pauseButton_);
    buttonRow->addWidget(saveButton_);
    layout->addLayout(buttonRow);

    progressBar_ = new QProgressBar(group);
    progressBar_->setTextVisible(false);
    progressBar_->setRange(0, maxSamples_);
    progressBar_->setValue(0);
    progressBar_->setMaximumHeight(12);
    layout->addWidget(progressBar_);

    statusLabel_ = new QLabel(QStringLiteral("Готов к GPU-рендерингу"), group);
    statusLabel_->setWordWrap(true);
    layout->addWidget(statusLabel_);

    connect(resolutionCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int index) {
                if (index < 0 || index >= static_cast<int>(resolutions_.size())) return;
                width_ = resolutions_[index].first;
                height_ = resolutions_[index].second;
                renderView_->setRenderSize(width_, height_);
            });
    connect(maxSamplesSpin_, qOverload<int>(&QSpinBox::valueChanged), this, [this](int value) {
        maxSamples_ = value;
        progressBar_->setRange(0, maxSamples_);
        renderView_->setMaxSamples(maxSamples_);
    });
    connect(exposureSlider_, &DoubleSlider::valueChanged, this,
            [this](double v) { renderView_->setExposure(static_cast<float>(v)); });
    connect(restartButton_, &QPushButton::clicked, this,
            [this]() { renderView_->resetRender(); });
    connect(pauseButton_, &QPushButton::toggled, this, &MainWindow::onPauseToggled);
    connect(saveButton_, &QPushButton::clicked, this, &MainWindow::saveImage);

    return group;
}

void MainWindow::updateProjectionControls() {
    const bool perspective = camera_.projection == pt::ProjectionType::Perspective;
    fovSlider_->setEnabled(perspective);
    orthoHeightSlider_->setEnabled(!perspective);
}

void MainWindow::updateSecondLightEnabled() {
    const bool enabled = scene_.lights[1].enabled;
    secondLightIntensity_->setEnabled(enabled);
    secondLightColorButton_->setEnabled(enabled);
    secondLightX_->setEnabled(enabled);
    secondLightY_->setEnabled(enabled);
    secondLightZ_->setEnabled(enabled);
}

void MainWindow::currentMaterialIndex(int& comboIndex, int& objectIndex) const {
    comboIndex = objectCombo_ ? objectCombo_->currentIndex() : -1;
    objectIndex = -1;
    if (comboIndex >= 0 && comboIndex < static_cast<int>(editableObjectIndices_.size())) {
        objectIndex = editableObjectIndices_[comboIndex];
    }
}

void MainWindow::updateMaterialUi() {
    int comboIndex = 0, objectIndex = -1;
    currentMaterialIndex(comboIndex, objectIndex);
    if (objectIndex < 0) return;

    const pt::Material& mat = scene_.objects[objectIndex].material;
    const bool glass = mat.type == pt::MaterialType::Glass;

    {
        QSignalBlocker block(materialTypeCombo_);
        materialTypeCombo_->setCurrentIndex(glass ? 1 : 0);
    }

    materialColorLabel_->setText(glass ? QStringLiteral("Оттенок стекла")
                                       : QStringLiteral("Диффузный цвет"));
    updateColorButton(materialColorButton_, mat.color);
    updateColorButton(specularColorButton_, mat.specularColor);

    specularColorLabel_->setEnabled(!glass);
    specularColorButton_->setEnabled(!glass);
    specularStrength_->setEnabled(!glass);
    shininess_->setEnabled(!glass);
    iorSlider_->setEnabled(glass);

    specularStrength_->setValue(mat.specularStrength);
    shininess_->setValue(mat.shininess);
    iorSlider_->setValue(mat.ior);
}

void MainWindow::scheduleSceneUpdate() {
    if (sceneUpdateTimer_) sceneUpdateTimer_->start(80);
}

void MainWindow::applyScene() {
    renderView_->setScene(scene_);
    statusLabel_->setText(QStringLiteral("Сцена обновлена, накопление сэмплов сброшено."));
}

void MainWindow::resetCamera() {
    camera_ = pt::makeDefaultCamera();
    {
        QSignalBlocker blockProjection(projectionCombo_);
        projectionCombo_->setCurrentIndex(0);
    }
    fovSlider_->setValue(camera_.fovDegrees);
    orthoHeightSlider_->setValue(camera_.orthoHeight);
    updateProjectionControls();
    renderView_->setCamera(camera_);
}

void MainWindow::onPauseToggled(bool paused) {
    renderView_->setPaused(paused);
    pauseButton_->setText(paused ? QStringLiteral("Продолжить") : QStringLiteral("Пауза"));
}

void MainWindow::saveImage() {
    QImage image = renderView_->renderImage();
    if (image.isNull()) {
        QMessageBox::information(this, QStringLiteral("Сохранение"),
                                 QStringLiteral("Изображение ещё не готово."));
        return;
    }
    QString path = QFileDialog::getSaveFileName(
        this, QStringLiteral("Сохранить изображение"), QStringLiteral("cornell_box.png"),
        QStringLiteral("PNG (*.png);;JPEG (*.jpg *.jpeg);;BMP (*.bmp)"));
    if (path.isEmpty()) return;
    if (QFileInfo(path).suffix().isEmpty()) path += QStringLiteral(".png");
    if (!image.save(path)) {
        QMessageBox::warning(this, QStringLiteral("Сохранение"),
                             QStringLiteral("Не удалось сохранить файл:\n%1").arg(path));
    } else {
        statusLabel_->setText(QStringLiteral("Сохранено: %1").arg(path));
    }
}

void MainWindow::onProgress(int samples, int maxSamples, double seconds, double samplesPerSecond) {
    progressBar_->setRange(0, std::max(1, maxSamples));
    progressBar_->setValue(samples);
    statusLabel_->setText(
        QStringLiteral("Сэмплы: %1 / %2   |   %3 с   |   %4 spp/s%5")
            .arg(samples)
            .arg(maxSamples)
            .arg(seconds, 0, 'f', 2)
            .arg(samplesPerSecond, 0, 'f', 1)
            .arg(samples >= maxSamples ? QStringLiteral("   |   Готово") : QString()));
}
