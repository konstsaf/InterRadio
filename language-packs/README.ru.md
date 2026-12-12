# Исходники языковых пакетов InterRadio

[English version](README.md) · [Спецификация](../docs/ru/localization.md)

В исходном каталоге каждой локали находятся manifest.json, strings.json и oled_font.hex. В ZIP для прошивки включаются ровно manifest.json, strings.json и сгенерированный oled_font.bin в корне архива.

## Доступные пакеты

- en-US — English, версия 1.0.7.
- el-GR — Ελληνικά, версия 1.0.2.
- ru-RU встроен в прошивку и не собирается отдельным пакетом.

## Сборка

Python 3.10+, только стандартная библиотека. Запускать из корня репозитория:

    python3 tools/build_language_packs.py --locale en-US
    python3 tools/build_language_packs.py --all

По умолчанию ZIP создаются в dist/. Сборщик проверяет manifest, UTF-8 JSON, обязательные ключи интерфейса, IRF1 glyph, ограничения размеров и целостность ZIP.

Для добавления языка скопируйте _template в каталог с тегом локали, измените manifest и переведите значения strings.json, не меняя ключи. Файл oled_font.hex содержит hex-данные glyph IRF1 6×8. Сборщик создаёт oled_font.bin внутри архива.

Прошивка принимает до 256 ключей перевода и 512 glyph.
