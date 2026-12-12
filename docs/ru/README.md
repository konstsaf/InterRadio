# Документация InterRadio

[English index](../README.md) · [README проекта](../../README.md)

- [Руководство по созданию, прошивке и эксплуатации](device-guide.md)
- [Архитектура ПО](architecture.md)
- [Требования и аппаратная конфигурация](requirements.md)
- [Каталог радиостанций: модель, хранение и API](station-catalog.md)
- [Языковые пакеты: формат и работа прошивки](localization.md)
- [ADR-0001: платформа и зависимости](decisions/0001-platform-stack.md)
- [Сторонние компоненты и лицензии](third-party-notices.md)
- [Релизный комплект и контрольный список](../../release/README.md)

Документы описывают текущую реализацию. Ограничения и функции, прямо обозначенные как нереализованные, не следует считать доступными возможностями.

Сборка: pio run -e esp32s3_devkitc1.
OTA-образ: .pio/build/esp32s3_devkitc1/firmware.bin.
Языковые пакеты: python3 tools/build_language_packs.py --all; результат — каталог dist/.

Лицензия проекта: GPL-3.0-only. Сторонние компоненты сохраняют собственные лицензии.
