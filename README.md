# InterRadio

Сетевой интернет-радиоприёмник на ESP32-S3 с OLED-дисплеем, энкодером,
веб-интерфейсом управления и OTA-обновлением.

Проект создаётся с чистого листа. Рабочая спецификация и аппаратная
конфигурация находятся в [docs/requirements.md](docs/requirements.md).
Архитектура ПО: [English](docs/architecture.md) / [Русский](docs/ru/architecture.md).
Оценка платформы и зависимостей: [English](docs/decisions/0001-platform-stack.md) / [Русский](docs/ru/decisions/0001-platform-stack.md).

## Сборка

Проект использует PlatformIO и Arduino framework.

```sh
pio run
```

Загрузка по USB:

```sh
pio run -t upload
```

На раннем этапе OTA ещё не реализован.

## Принципы разработки

- Работа ведётся в feature-ветках; `main` остаётся стабильной.
- Изменения в `main` и слияние выполняются только после отдельного согласования.
- Реализация разбивается на небольшие проверяемые этапы.
- GitHub Actions и платные проверки не используются.
