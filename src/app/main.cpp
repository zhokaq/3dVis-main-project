#include <QApplication>
#include <QSurfaceFormat>

#include "mainwindow.hpp"

int main(int argc, char** argv) {
    // Request an OpenGL 3.3 core-profile context before the application (and
    // therefore the first QOpenGLWidget) is created.
    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setVersion(3, 3);
    format.setDepthBufferSize(24);
    format.setStencilBufferSize(8);
    format.setSwapInterval(0);
    QSurfaceFormat::setDefaultFormat(format);

    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("3dVis GPU Path Tracer"));
    app.setOrganizationName(QStringLiteral("3dVis"));

    MainWindow window;
    window.show();
    return app.exec();
}
