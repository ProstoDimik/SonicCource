Курсовой проект Sonic — C++17 / OpenGL 4.0
Visual Studio: установите Desktop development with C++, CMake, Git.
В x64 Native Tools Command Prompt (из папки проекта):
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake -DVCPKG_TARGET_TRIPLET=x64-windows
cmake --build build
.\build\SonicCourse.exe
Путь к vcpkg замените на фактический. vcpkg.json автоматически установит зависимости в manifest mode.
WASD — движение; Shift — бег; Space — прыжок; правая кнопка мыши + движение — камера; колесо — масштаб; F — каркас; P — проекция; L — освещение; M — mipmap; R — сброс; Esc — выход.
Три составных объекта: персонаж, кольца (два тора), пружина (основание, витки, крышка). Площадка использует предоставленную текстуру.
ПР1: окно и шейдеры; ПР2: треугольники и цвета; ПР3: индексные массивы и матрицы; ПР4: 3D, глубина и проекции; ПР5: камера; ПР6: освещение Фонга; ПР7: текстура и фильтрация.
Проверка: запустить, проверить WASD, Shift, Space, вращение камеры, F/P/L/M, автоматическое вращение колец и сжатие пружины. Сборка и запуск в Windows не проверены.
