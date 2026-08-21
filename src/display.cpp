#include "display.h"

#include <Arduino.h>
#include <WiFi.h>
#include <Wire.h>
#include <U8g2lib.h>


// ============================================================
// OLED 128x64 I2C
// ============================================================

#define OLED_SDA 11
#define OLED_SCL 12

// На модуле выбран адрес 0x78.
// U8g2 использует 8-битное представление адреса.
#define OLED_ADDRESS 0x78

#define OLED_WIDTH  128
#define OLED_HEIGHT 64


// ============================================================
// U8g2
// ============================================================

U8G2_SSD1306_128X64_NONAME_F_HW_I2C display(
    U8G2_R0,
    U8X8_PIN_NONE
);


// ============================================================
// Состояние интерфейса
// ============================================================

static char stationText[192] = "Наше Радио";
static char trackText[192]   = "Ожидание потока...";

static int currentVolume = 15;
static int currentRSSI = -100;

// Состояние загрузки потока.
static bool loadingStream = false;
static unsigned long loadingAnimationFrame = 0;
static unsigned long lastLoadingAnimation = 0;
static const unsigned long LOADING_ANIMATION_INTERVAL = 120;
static bool selectionMenuActive = false;


// ============================================================
// Скроллинг
// ============================================================

// Положение текста относительно левого края дисплея.
//
//  0       = начало текста у левого края
// -50      = текст сдвинут влево на 50 пикселей
//
// Для длинного текста минимальное значение:
// -(ширина текста - ширина экрана)

static int stationScrollX = 0;
static int trackScrollX   = 0;


// Направление движения:
//
// -1 = движение влево
// +1 = движение вправо

static int stationScrollDirection = -1;
static int trackScrollDirection   = -1;


// Таймер движения

static unsigned long lastScrollTime = 0;


// Интервал между шагами.
//
// 140 мс ≈ 7 пикселей/секунду.
// Спокойный, медленный скроллинг.

static const unsigned long SCROLL_INTERVAL = 140;


// Пауза в крайних положениях.
//
// Перед началом движения текст немного стоит,
// затем начинает двигаться.
// То же самое происходит на другом конце.

static const unsigned long SCROLL_PAUSE = 1200;


// Время окончания текущей паузы

static unsigned long stationPauseUntil = 0;
static unsigned long trackPauseUntil   = 0;


// Нужно ли вообще прокручивать строку?

static bool stationNeedsScroll = false;
static bool trackNeedsScroll   = false;


// ============================================================
// Параметры строк
// ============================================================

static const int STATION_BASELINE = 26;
static const int TRACK_BASELINE   = 41;


// ============================================================
// Копирование текста
// ============================================================

static void copyText(
    char* destination,
    size_t destinationSize,
    const char* source
)
{
    if (source == nullptr)
    {
        destination[0] = '\0';
        return;
    }

    strncpy(
        destination,
        source,
        destinationSize - 1
    );

    destination[destinationSize - 1] = '\0';
}


// ============================================================
// Удаление пробелов и управляющих символов в конце строки
// ============================================================
//
// Например:
//
// "Наше Радио   "
//             ^^^
//
// превращается в:
//
// "Наше Радио"
//
// Это важно для корректного определения конца скроллинга.
// ============================================================

static void trimTrailingWhitespace(
    char* text
)
{
    if (text == nullptr)
    {
        return;
    }

    size_t len = strlen(text);

    while (
        len > 0 &&
        (
            text[len - 1] == ' '  ||
            text[len - 1] == '\t' ||
            text[len - 1] == '\r' ||
            text[len - 1] == '\n'
        )
    )
    {
        text[--len] = '\0';
    }
}


// ============================================================
// Определение необходимости скроллинга
// ============================================================

static void updateScrollRequirements()
{
    display.setFont(
        u8g2_font_6x13_t_cyrillic
    );


    int stationWidth =
        display.getUTF8Width(
            stationText
        );

    int trackWidth =
        display.getUTF8Width(
            trackText
        );


    // --------------------------------------------------------
    // Станция
    // --------------------------------------------------------

    stationNeedsScroll =
        stationWidth > OLED_WIDTH;


    if (!stationNeedsScroll)
    {
        // Короткий текст:
        // всегда начинаем с нулевой позиции.

        stationScrollX = 0;

        stationScrollDirection = -1;

        stationPauseUntil = 0;
    }
    else
    {
        // Длинный текст:
        // начинаем с его начала.

        stationScrollX = 0;

        stationScrollDirection = -1;

        // Небольшая пауза перед первым движением.

        stationPauseUntil =
            millis() + SCROLL_PAUSE;
    }


    // --------------------------------------------------------
    // Трек
    // --------------------------------------------------------

    trackNeedsScroll =
        trackWidth > OLED_WIDTH;


    if (!trackNeedsScroll)
    {
        trackScrollX = 0;

        trackScrollDirection = -1;

        trackPauseUntil = 0;
    }
    else
    {
        trackScrollX = 0;

        trackScrollDirection = -1;

        trackPauseUntil =
            millis() + SCROLL_PAUSE;
    }
}


// ============================================================
// Индикатор Wi-Fi
// ============================================================
//
// Уровни:
//
// >= -55 dBm  = 4 сектора
// >= -65 dBm  = 3 сектора
// >= -75 dBm  = 2 сектора
// >= -85 dBm  = 1 сектор
// <  -85 dBm  = 0
//
// Пустые сектора отображаются рамкой.
// ============================================================

static void drawWiFiSignal(
    int rssi
)
{
    int level = 0;


    if (rssi >= -55)
    {
        level = 4;
    }
    else if (rssi >= -65)
    {
        level = 3;
    }
    else if (rssi >= -75)
    {
        level = 2;
    }
    else if (rssi >= -85)
    {
        level = 1;
    }
    else
    {
        level = 0;
    }


    // Четыре столбика справа.

    const int baseX = 106;
    const int baseY = 9;


    for (int i = 0; i < 4; i++)
    {
        int height =
            2 + i * 2;

        int x =
            baseX + i * 5;

        int y =
            baseY - height;


        if (i < level)
        {
            display.drawBox(
                x,
                y,
                3,
                height
            );
        }
        else
        {
            display.drawFrame(
                x,
                y,
                3,
                height
            );
        }
    }
}


// ============================================================
// Экран выбора стиля/станции
// ============================================================

void displayShowSelection(
    const char* title,
    const char* previous,
    const char* current,
    const char* next
)
{
    selectionMenuActive = true;

    display.clearBuffer();
    display.setFont(u8g2_font_6x13_t_cyrillic);

    display.drawUTF8(0, 11, title);

    display.drawUTF8(0, 27, previous ? previous : "");
    display.drawUTF8(0, 43, ">");
    display.drawUTF8(8, 43, current ? current : "");
    display.drawUTF8(0, 59, next ? next : "");

    display.sendBuffer();
}


// ============================================================
// Отрисовка прокручиваемой строки
// ============================================================

static void drawScrollingText(
    const char* text,
    int baseline,
    int scrollX
)
{
    display.setFont(
        u8g2_font_6x13_t_cyrillic
    );


    display.drawUTF8(
        scrollX,
        baseline,
        text
    );
}


// ============================================================
// Экран первоначальной загрузки потока
// ============================================================

static void drawLoadingScreen()
{
    display.setFont(
        u8g2_font_6x13_t_cyrillic
    );

    // Верхняя строка остаётся информативной:
    // IP слева, динамический Wi-Fi справа.
    char ipText[24];

    IPAddress ip = WiFi.localIP();

    snprintf(
        ipText,
        sizeof(ipText),
        "%u.%u.%u.%u",
        ip[0],
        ip[1],
        ip[2],
        ip[3]
    );

    display.drawStr(
        0,
        10,
        ipText
    );

    drawWiFiSignal(currentRSSI);

    display.drawHLine(
        0,
        12,
        128
    );

    // Сообщение о загрузке.
    const char* text = "Загружаю поток";

    int textWidth =
        display.getUTF8Width(text);

    int textX =
        (OLED_WIDTH - textWidth) / 2;

    display.drawUTF8(
        textX,
        31,
        text
    );

    // Небольшой "спрайт": три бегущих квадратика.
    // Он занимает мало места и не требует bitmap-массива.
    const int baseX = 48;
    const int baseY = 43;
    const int step = 10;

    int active =
        loadingAnimationFrame % 3;

    for (int i = 0; i < 3; ++i)
    {
        int x = baseX + i * step;

        if (i == active)
        {
            display.drawBox(
                x,
                baseY,
                7,
                7
            );
        }
        else
        {
            display.drawFrame(
                x,
                baseY,
                7,
                7
            );
        }
    }

    // Тонкая подсказка внизу.
    display.setFont(
        u8g2_font_5x8_t_cyrillic
    );

    display.drawUTF8(
        28,
        62,
        "Ожидание буфера..."
    );
}


// ============================================================
// Полная отрисовка интерфейса
// ============================================================

static void render()
{
    display.clearBuffer();

    // Во время первоначального заполнения буфера не показываем
    // старое название станции/трека и не запускаем их скроллинг.
    if (loadingStream)
    {
        drawLoadingScreen();
        display.sendBuffer();
        return;
    }


    // --------------------------------------------------------
    // Основной шрифт
    // --------------------------------------------------------

    display.setFont(
        u8g2_font_6x13_t_cyrillic
    );


    // ========================================================
    // СТРОКА 1
    // IP слева
    // Wi-Fi справа
    // ========================================================

    char ipText[24];


    IPAddress ip =
        WiFi.localIP();


    snprintf(
        ipText,
        sizeof(ipText),
        "%u.%u.%u.%u",
        ip[0],
        ip[1],
        ip[2],
        ip[3]
    );


    display.drawStr(
        0,
        10,
        ipText
    );


    drawWiFiSignal(
        currentRSSI
    );


    // Разделитель

    display.drawHLine(
        0,
        12,
        128
    );


    // ========================================================
    // СТРОКА 2 — РАДИОСТАНЦИЯ
    // ========================================================

    // Ограничиваем область вывода.
    //
    // Благодаря clip window текст может двигаться,
    // но никогда не рисуется за пределами строки.

    display.setClipWindow(
        0,
        14,
        127,
        28
    );


    drawScrollingText(
        stationText,
        STATION_BASELINE,
        stationScrollX
    );


    display.setMaxClipWindow();


    // ========================================================
    // СТРОКА 3 — ТРЕК
    // ========================================================

    display.setClipWindow(
        0,
        29,
        127,
        44
    );


    drawScrollingText(
        trackText,
        TRACK_BASELINE,
        trackScrollX
    );


    display.setMaxClipWindow();


    // ========================================================
    // Разделитель
    // ========================================================

    display.drawHLine(
        0,
        47,
        128
    );


    // ========================================================
    // СТРОКА 4 — ГРОМКОСТЬ
    // ========================================================

    display.setFont(
        u8g2_font_6x13_t_cyrillic
    );


    char volumeText[16];


    snprintf(
        volumeText,
        sizeof(volumeText),
        "VOL %02d",
        currentVolume
    );


    display.drawStr(
        0,
        59,
        volumeText
    );


    // ========================================================
    // ИНДИКАТОР ГРОМКОСТИ
    // ========================================================

    const int barX = 38;
    const int barY = 51;

    const int barW = 88;
    const int barH = 9;


    // Рамка шкалы

    display.drawFrame(
        barX,
        barY,
        barW,
        barH
    );


    // Заполненная часть

    int fillWidth =
        map(
            currentVolume,
            0,
            21,
            0,
            barW - 2
        );


    if (fillWidth > 0)
    {
        display.drawBox(
            barX + 1,
            barY + 1,
            fillWidth,
            barH - 2
        );
    }


    // ========================================================
    // Выводим готовый framebuffer на OLED
    // ========================================================

    display.sendBuffer();
}


// ============================================================
// Инициализация дисплея
// ============================================================

void initDisplay()
{
    Serial.println(
        "[Display] Инициализация OLED/U8g2..."
    );


    Serial.println(
        "[Display] SDA = GPIO11"
    );

    Serial.println(
        "[Display] SCL = GPIO12"
    );

    Serial.println(
        "[Display] Address = 0x78"
    );


    // --------------------------------------------------------
    // I2C
    // --------------------------------------------------------

    Wire.begin(
        OLED_SDA,
        OLED_SCL
    );


    // 400 kHz достаточно быстро для OLED 128x64.

    Wire.setClock(
        400000
    );


    // --------------------------------------------------------
    // OLED
    // --------------------------------------------------------

    display.setI2CAddress(
        OLED_ADDRESS
    );


    display.begin();


    // --------------------------------------------------------
    // UTF-8
    // --------------------------------------------------------

    display.enableUTF8Print();


    // Кириллица + латиница.

    display.setFont(
        u8g2_font_6x13_t_cyrillic
    );


    display.setFontMode(1);


    Serial.println(
        "[Display] OLED 128x64 initialized"
    );

    Serial.println(
        "[Display] Cyrillic font enabled"
    );


    // --------------------------------------------------------
    // Первый экран
    // --------------------------------------------------------

    render();
}


// ============================================================
// Управление экраном первоначальной загрузки
// ============================================================

void displaySetLoading(bool loading)
{
    loadingStream = loading;

    if (loadingStream)
    {
        loadingAnimationFrame = 0;
        lastLoadingAnimation = millis();
    }

    render();
}


// ============================================================
// Обновление содержимого дисплея
// ============================================================

void updateDisplay(
    const char* stationName,
    const char* streamTitle,
    int volume,
    int wifiRSSI
)
{
    selectionMenuActive = false;

    // --------------------------------------------------------
    // Получаем новые строки
    // --------------------------------------------------------

    copyText(
        stationText,
        sizeof(stationText),
        stationName
    );


    copyText(
        trackText,
        sizeof(trackText),
        streamTitle
    );


    // --------------------------------------------------------
    // Убираем пробелы в конце
    // --------------------------------------------------------

    trimTrailingWhitespace(
        stationText
    );


    trimTrailingWhitespace(
        trackText
    );


    // --------------------------------------------------------
    // Остальные параметры
    // --------------------------------------------------------

    currentVolume =
        constrain(
            volume,
            0,
            21
        );


    currentRSSI =
        wifiRSSI;


    // --------------------------------------------------------
    // Пересчитываем скроллинг
    // --------------------------------------------------------

    updateScrollRequirements();


    // --------------------------------------------------------
    // Немедленно показываем новое состояние
    // --------------------------------------------------------

    render();
}


// ============================================================
// Обновление только Wi-Fi индикатора
// ============================================================

void updateWifiRSSI(int wifiRSSI)
{
    currentRSSI = wifiRSSI;

    if (selectionMenuActive)
        return;

    render();
}


// ============================================================
// Обновление положения одной строки
// ============================================================
//
// Главное отличие от предыдущего алгоритма:
//
// Текст никогда не уходит полностью за пределы окна.
//
// Допустимый диапазон:
//
//     0
//     |
//     |-----------------------|
//     0             -(width-128)
//
// Например:
//
// текст = 300 px
//
// диапазон:
//
// 0 ... -172
//
// Поэтому:
// - слева не появляется пустота;
// - справа не появляется пустота;
// - последний символ всегда остаётся на экране.
// ============================================================

static bool updateScrollPosition(
    const char* text,
    int& scrollX,
    int& direction,
    unsigned long& pauseUntil
)
{
    unsigned long now =
        millis();


    // --------------------------------------------------------
    // Если сейчас пауза — ничего не делаем.
    // --------------------------------------------------------

    if (now < pauseUntil)
    {
        return false;
    }


    display.setFont(
        u8g2_font_6x13_t_cyrillic
    );


    int textWidth =
        display.getUTF8Width(
            text
        );

    // Небольшой запас, чтобы последний глиф
    // полностью помещался в видимую область.
    const int SCROLL_MARGIN = 4;

    int maxOffset =
        textWidth - OLED_WIDTH + SCROLL_MARGIN;


    // --------------------------------------------------------
    // Защита.
    //
    // Если текст вдруг оказался коротким,
    // скроллинг не нужен.
    // --------------------------------------------------------

    if (maxOffset <= 0)
    {
        scrollX = 0;

        return false;
    }


    // --------------------------------------------------------
    // Движение
    // --------------------------------------------------------

    scrollX += direction;


    // ========================================================
    // Достигли конца текста
    // ========================================================

    if (scrollX <= -maxOffset)
    {
        // Очень важно:
        // не позволяем выйти дальше последнего символа.

        scrollX =
            -maxOffset;


        // Теперь движемся обратно.

        direction = +1;


        // Пауза на конце.

        pauseUntil =
            now + SCROLL_PAUSE;
    }


    // ========================================================
    // Вернулись к началу
    // ========================================================

    else if (scrollX >= 0)
    {
        // Не позволяем появиться пустому месту
        // слева от текста.

        scrollX = 0;


        // Снова двигаемся влево.

        direction = -1;


        // Пауза в начале.

        pauseUntil =
            now + SCROLL_PAUSE;
    }


    return true;
}


// ============================================================
// Анимация скроллинга
// ============================================================

void displayTaskUpdate()
{
    unsigned long now = millis();

    // --------------------------------------------------------
    // Экран загрузки потока
    // --------------------------------------------------------

    if (loadingStream)
    {
        if (
            now - lastLoadingAnimation >=
            LOADING_ANIMATION_INTERVAL
        )
        {
            lastLoadingAnimation = now;
            loadingAnimationFrame++;
            render();
        }

        return;
    }

    // --------------------------------------------------------
    // Меню выбора станции/стиля
    // --------------------------------------------------------

    if (selectionMenuActive)
        return;


    // --------------------------------------------------------
    // Ограничиваем частоту движения скролла.
    // --------------------------------------------------------

    if (
        now - lastScrollTime <
        SCROLL_INTERVAL
    )
    {
        return;
    }


    lastScrollTime =
        now;


    bool changed = false;


    // ========================================================
    // СТАНЦИЯ
    // ========================================================

    if (stationNeedsScroll)
    {
        if (
            updateScrollPosition(
                stationText,
                stationScrollX,
                stationScrollDirection,
                stationPauseUntil
            )
        )
        {
            changed = true;
        }
    }


    // ========================================================
    // ТРЕК
    // ========================================================

    if (trackNeedsScroll)
    {
        if (
            updateScrollPosition(
                trackText,
                trackScrollX,
                trackScrollDirection,
                trackPauseUntil
            )
        )
        {
            changed = true;
        }
    }


    // ========================================================
    // Перерисовываем только при движении.
    // ========================================================

    if (changed)
    {
        render();
    }
}