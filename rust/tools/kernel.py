#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""kernel.py — где лежит образ ядра для прогонов Rust-контура.

Поиск по именам артефактов, а не по угаданной раскладке: релизный образ —
`build/<preset>`, инструментированный (`forma_test_shared`) — в
`build/<preset>/tests`. Порядок поиска не случайность: батареи и примеры
создают окна, и только инструментированный сборочный флаг
`FORMA_TEST_WINDOWS_HIDDEN` делает их скрытыми и нефокусируемыми
(`src/platform/sdl3.c:1135-1145`) без потери достоверности кадра. Релизный
образ поднимал бы настоящие окна на рабочем столе, поэтому он — второй
кандидат, а не первый; явно его выбирает `FORMA_KERNEL_LIB=FormaGUI`.

Явный `FORMA_KERNEL_DIR` сужает поиск до указанного каталога (так делает CI).

Здесь же — раскладка программного GL рядом с бинарниками cargo (`stage_gl`):
она отталкивается от того же каталога ядра, куда workflow кладёт Mesa.
"""
import os
import shutil
import sys

RUST = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = os.path.dirname(RUST)
PRESET = "windows-release" if os.name == "nt" else "linux-release"
TEST_LIB = "forma_test_shared"
RELEASE_LIB = "FormaGUI"

# Файлы программного GL, которые шаг CI раскладывает рядом с артефактами ядра.
GL_STAGE_FILES = ("opengl32.dll", "libgallium_wgl.dll")


def stage_gl(kernel_dir, exe_paths):
    """Перекладывает Mesa-библиотеки из каталога ядра рядом с бинарниками cargo.

    Нужен именно каталог exe: на Windows implicit-импорт `opengl32.dll`
    ищется сначала в каталоге процесса, потом в System32, и только потом в
    PATH — а PATH перекрыть System32 нельзя. На headless-раннере в System32
    лежит Microsoft OpenGL 1.1: `gladLoadGL` возвращает для него ненулевое
    число (версия 1.1 >= 1.0). До гейта версии GL ядро с таким контекстом
    доходило до `glCreateProgram`
    (`src/includes/nuklear/nuklear_sdl3_gl3.h:1246`), где указатели функций
    2.0+ дают 0xC0000005 (CI 27.12, run 140938690917). Теперь отказ оформлен
    раньше — `forma_window_create` возвращает NULL с причиной 98
    `GL_VERSION_UNSUPPORTED` (`src/platform/sdl3.c:1219-1230`), но для батарей
    это тот же ноль проверяемых кадров, только без падения процесса. C-контур
    Mesa получает от workflow, каталоги `rust/target` — нет.

    Локально (реальный GPU, библиотек в каталоге ядра нет) и на Unix (rpath +
    системный libGL) функция ничего не делает — это подготовка окружения, а не
    ветка поведения теста. Возвращает (число каталогов, пояснение).
    """
    if os.name != "nt":
        return 0, "не-Windows: GL находится через rpath, зеркалирование не нужно"
    names = [n for n in GL_STAGE_FILES if os.path.isfile(os.path.join(kernel_dir, n))]
    if not names:
        return 0, "в каталоге ядра нет библиотек Mesa — пропущено (локальный GPU)"
    dirs = sorted({os.path.dirname(p) for p in exe_paths if p})
    done = 0
    for d in dirs:
        if not os.path.isdir(d):
            continue
        for n in names:
            dst = os.path.join(d, n)
            if not os.path.isfile(dst):
                shutil.copy2(os.path.join(kernel_dir, n), dst)
        done += 1
    if not done:
        return 0, "каталог бинарников не найден (%d путей) — сборка не удалась?" % len(dirs)
    return done, "Mesa (%s) разложена в %d каталогах бинарников" % (", ".join(names), done)


def image_name(lib):
    """Имя рантайм-образа: CMake снимает `lib`-префикс только на Windows
    (`CMakeLists.txt:553-557`), на Unix артефакт — `libFormaGUI.so`."""
    if os.name == "nt":
        return lib + ".dll"
    stem = lib if lib.startswith("lib") else "lib" + lib
    return stem + (".dylib" if sys.platform == "darwin" else ".so")


def candidates():
    dirs = []
    explicit = os.environ.get("FORMA_KERNEL_DIR")
    if explicit:
        dirs.append(explicit)
    else:
        dirs += [os.path.join(REPO, "build", PRESET, "tests"),
                 os.path.join(REPO, "build", PRESET)]
    lib = os.environ.get("FORMA_KERNEL_LIB")
    libs = [lib] if lib else [TEST_LIB, RELEASE_LIB]
    return dirs, libs


def resolve():
    """Возвращает (каталог, имя библиотеки); при неудаче завершает процесс."""
    dirs, libs = candidates()
    for d in dirs:
        for l in libs:
            if os.path.exists(os.path.join(d, image_name(l))):
                return d, l
    sys.exit("образ ядра не найден: искали %s в %s — соберите ядро или задайте "
             "FORMA_KERNEL_DIR/FORMA_KERNEL_LIB"
             % (", ".join(image_name(l) for l in libs), ", ".join(dirs)))
