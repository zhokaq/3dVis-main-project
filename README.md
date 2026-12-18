# 3dVis-main-project

Учебный GPU-трассировщик лучей (path tracing, Монте-Карло) на C++17, OpenGL 3.3 и Qt 6 Widgets.

![Пример рендера](docs/preview.png)

## Возможности
- Обратная стохастическая трассировка лучей во фрагментном шейдере OpenGL 3.3.
- Прогрессивное накопление сэмплов в HDR FBO, ACES tone mapping и sRGB.
- Точечные источники света с проверкой теней, русская рулетка.
- Материалы: Блинн-Фонг (диффузный цвет, цвет/сила блика, глянцевость) и стекло (IOR, оттенок, Френель, преломление, поглощение).
- Управление камерой мышью: ЛКМ — вращение, колесо — зум, Shift+ЛКМ — панорамирование.
- Перспективная/ортографическая проекция, настройка света, материалов, разрешения, сэмплов и экспозиции, сохранение кадра.

## Требования
- CMake ≥ 3.16, компилятор с C++17
- Qt 6 ≥ 6.2 с модулями Widgets и OpenGLWidgets
- GPU с поддержкой OpenGL 3.3 Core

## Сборка и запуск

### Linux
```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/3dVis-main-project
```

### Windows (MSVC)
```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
      -DCMAKE_PREFIX_PATH=C:\Qt\6.8.0\msvc2022_64
cmake --build build --config Release
build\Release\3dVis-main-project.exe
```

Для запуска вне окружения Qt:
```powershell
C:\Qt\6.8.0\msvc2022_64\bin\windeployqt.exe build\Release\3dVis-main-project.exe
```
