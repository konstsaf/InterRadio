# Генерация шрифта OLED

Для экрана SSD1306 (128×64) используется компактная монохромная растеризация
**Noto Sans Display**. В прошивку попадают только нужные пиксельные глифы:
латиница с расширениями, IPA и знаки-модификаторы,
греческий алфавит и его расширения, кириллица с расширениями, пунктуация,
валютные и буквоподобные символы.

## Зависимости Ubuntu

Установить шрифт, fontconfig и Pillow:

```bash
sudo apt update
sudo apt install fonts-noto-core fontconfig python3-pil
```

Перед сборкой PlatformIO автоматически запускает
`tools/platformio_fontgen.py`, который вызывает
`tools/generate_oled_fonts.py` системным Python и создаёт
`src/generated/noto_oled_fonts.cpp`. Это генерируемый файл, он исключён из
Git и пересоздаётся при каждой сборке.

Подготавливаются три начертания:
- Small — Noto Sans Display Bold, 8 px.
- Large — Noto Sans Display Bold, 13 px.
- Bold — Noto Sans Display Bold, 8 px.

Генератор проверяет, что fontconfig нашёл именно Noto Sans Display. Если шрифт
не установлен, сборка останавливается с подсказкой, а другой шрифт молча не
подставляется.

Noto Sans Display распространяется по лицензии SIL Open Font License 1.1.
Метаданные и текст лицензии находятся в
[официальном каталоге шрифта](https://github.com/google/fonts/tree/main/ofl/notosansdisplay).

Полный текст лицензии включён в `licenses/Noto-Sans-Display-OFL.txt`.

Греческие StreamTitle в ISO-8859-7 нормализуются в UTF-8 до записи в журнал и передачи на OLED; уже корректный UTF-8 не перекодируется.
