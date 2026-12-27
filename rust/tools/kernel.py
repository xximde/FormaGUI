#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""kernel.py — где лежит образ ядра для прогонов Rust-контура.

Поиск по именам артефактов, а не по угаданной раскладке: релизный образ —
`build/<preset>`, инструментированный (`forma_test_shared`) — в
`build/<preset>/tests`. Порядок поиска не случайность: батареи и примеры
создают окна, и только инструментированный сборочный флаг
`FORMA_TEST_WINDOWS_HIDDEN` делает их скрытыми и нефокусируемыми
(`src/platform/sdl3.c:1117-1127`) без потери достоверности кадра. Релизный
образ поднимал бы настоящие окна на рабочем столе, поэтому он — второй
кандидат, а не первый; явно его выбирает `FORMA_KERNEL_LIB=FormaGUI`.

Явный `FORMA_KERNEL_DIR` сужает поиск до указанного каталога (так делает CI).
"""
import os
import sys

RUST = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = os.path.dirname(RUST)
PRESET = "windows-release" if os.name == "nt" else "linux-release"
TEST_LIB = "forma_test_shared"
RELEASE_LIB = "FormaGUI"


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
