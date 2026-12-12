#pragma once

#include <Arduino.h>

static const char WEB_UI_HTML[] PROGMEM = R"INTERRADIO_HTML(
<!doctype html>
<html lang="ru">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<meta name="theme-color" content="#111827">
<title>InterRadio</title>
<style>
:root{color-scheme:dark;--bg:#0b1120;--panel:#151f31;--panel2:#1d2a40;--text:#eef3fb;--muted:#9aabc2;--accent:#54d6b2;--danger:#ff7c86;--line:#2a3a53}
*{box-sizing:border-box}body{margin:0;background:linear-gradient(145deg,#0b1120,#101b2c 55%,#0b1120);color:var(--text);font:16px/1.5 system-ui,-apple-system,"Segoe UI",sans-serif;min-height:100vh}
header{padding:22px max(20px,calc((100vw - 960px)/2));border-bottom:1px solid var(--line);display:flex;align-items:center;justify-content:space-between;gap:16px}
.brand{display:flex;align-items:center;gap:12px;font-weight:750;font-size:21px;letter-spacing:.2px}.logo{width:38px;height:38px;border-radius:12px;background:var(--accent);color:#09241e;display:grid;place-items:center;font-size:21px}
.header-language{width:auto;min-width:76px;max-width:130px;padding:8px 30px 8px 11px;border-radius:10px;font-size:13px;font-weight:750;text-align:center;cursor:pointer}
main{width:min(960px,calc(100% - 32px));margin:28px auto 60px}
.tabs{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:20px}.tab{border:1px solid var(--line);background:transparent;color:var(--muted);padding:10px 16px;border-radius:11px;cursor:pointer;font:inherit}.tab.active{background:var(--panel2);border-color:#49617f;color:var(--text)}
.grid{display:grid;grid-template-columns:1.15fr .85fr;gap:18px}.card{background:rgba(21,31,49,.94);border:1px solid var(--line);border-radius:18px;padding:22px;box-shadow:0 12px 35px #0002}
h1{font-size:clamp(24px,4vw,34px);line-height:1.15;margin:0 0 9px}h2{font-size:19px;margin:0 0 16px}p{margin:0;color:var(--muted)}.eyebrow{color:var(--accent);font-size:12px;font-weight:700;letter-spacing:1.1px;text-transform:uppercase;margin-bottom:9px}
.statrow{display:flex;justify-content:space-between;gap:14px;padding:11px 0;border-bottom:1px solid var(--line)}.statrow:last-child{border:0}.statrow span:first-child{color:var(--muted)}.value{font-weight:650;text-align:right;overflow-wrap:anywhere}
.statusdot{display:inline-block;width:9px;height:9px;border-radius:50%;background:#8b98aa;margin-right:8px}.statusdot.ok{background:var(--accent);box-shadow:0 0 12px #54d6b277}.statusdot.warn{background:#f2bd65}
label{display:block;font-size:13px;color:var(--muted);margin:15px 0 7px}input{width:100%;background:#0d1727;border:1px solid #344761;border-radius:10px;padding:12px 13px;color:var(--text);font:inherit;outline:none}input:focus,select:focus{border-color:var(--accent);box-shadow:0 0 0 3px #54d6b222}select{width:100%;background:#0d1727;border:1px solid #344761;border-radius:10px;padding:12px 13px;color:var(--text);font:inherit}
button{font:inherit}.primary{background:var(--accent);border:0;color:#08251e;font-weight:750;padding:12px 17px;border-radius:10px;cursor:pointer}.secondary{background:var(--panel2);border:1px solid #3a506d;color:var(--text);padding:9px 13px;border-radius:10px;cursor:pointer}.primary:disabled,.secondary:disabled{opacity:.5;cursor:wait}
.actions{display:flex;align-items:center;gap:10px;flex-wrap:wrap;margin-top:16px}.hint{font-size:13px;margin-top:12px}.message{margin-top:14px;padding:11px 13px;border-radius:10px;background:#102b29;color:#aaf0dc;font-size:14px;display:none}.message.error{background:#351d29;color:#ffc0c5}
.network-list{margin-top:12px;display:grid;gap:8px}.network{display:flex;align-items:center;justify-content:space-between;gap:12px;text-align:left;width:100%;padding:11px 13px;border:1px solid var(--line);border-radius:10px;background:#101a2a;color:var(--text);cursor:pointer}.network:hover{border-color:#6686a8}.network small{color:var(--muted)}.station-choice{width:100%;cursor:pointer}.station-choice.active{border-color:var(--accent);background:#12312d}.station-choice:disabled{opacity:.55;cursor:wait}
.volume{display:flex;align-items:center;gap:14px;margin-top:22px}.volume input{padding:0;accent-color:var(--accent)}.volume strong{min-width:48px;text-align:right}.equalizer{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:14px;margin-top:20px}.eq-control label{margin:0 0 8px}.eq-control input{padding:0;accent-color:var(--accent)}.eq-control output{display:block;text-align:center;color:var(--muted);font-size:12px;margin-top:4px}
.logbox{white-space:pre-wrap;overflow-wrap:anywhere;max-height:55vh;overflow:auto;background:#08111f;border:1px solid var(--line);border-radius:10px;padding:14px;font:12px/1.55 ui-monospace,SFMono-Regular,Consolas,monospace;color:#c8d7e9}.hidden{display:none!important}.full{grid-column:1/-1}.footer{margin-top:20px;text-align:center;font-size:12px;color:#74869f}
@media(max-width:720px){header{padding:16px}.grid{grid-template-columns:1fr}.card{padding:19px}main{margin-top:18px}.full{grid-column:auto}}
</style>
</head>
<body>
<header><div class="brand"><div class="logo">♫</div><span>InterRadio</span></div><select id="header-locale" class="header-language" aria-label="Язык интерфейса" data-i18n-aria-label="web.language.select"><option value="ru-RU">РУС</option></select></header>
<main>
<div class="tabs"><button class="tab active" data-tab="radio" data-i18n="web.tab.radio">Радио</button><button class="tab" data-tab="stations" data-i18n="web.tab.stations">Станции</button><button class="tab" data-tab="settings" data-i18n="web.tab.settings">Настройки</button><button class="tab" data-tab="updates" data-i18n="web.tab.updates">Обновления</button></div>
<section id="radio" class="grid">
<div class="card">
<div class="eyebrow" data-i18n="web.now">Сейчас</div><h1 id="station">InterRadio</h1><p id="track" data-i18n="web.track.starting">Ожидаем начало воспроизведения…</p>
<div class="volume"><label for="volume" style="margin:0" data-i18n="web.volume">Громкость</label><input id="volume" type="range" min="0" max="25" step="1" value="12"><strong id="volume-value">48%</strong></div><div class="eyebrow" style="margin:20px 0 0" data-i18n="web.equalizer">Эквалайзер</div><div class="equalizer"><div class="eq-control"><label for="eq-bass" data-i18n="web.equalizer.bass">Низкие</label><input id="eq-bass" type="range" min="-12" max="12" step="1" value="0"><output id="eq-bass-value">0 дБ</output></div><div class="eq-control"><label for="eq-mid" data-i18n="web.equalizer.mid">Средние</label><input id="eq-mid" type="range" min="-12" max="12" step="1" value="0"><output id="eq-mid-value">0 дБ</output></div><div class="eq-control"><label for="eq-treble" data-i18n="web.equalizer.treble">Высокие</label><input id="eq-treble" type="range" min="-12" max="12" step="1" value="0"><output id="eq-treble-value">0 дБ</output></div></div>
<div class="hint" data-i18n="web.radio.hint">Управление каталогом радиостанций доступно на вкладке «Станции».</div>
</div>
<div class="card"><h2 data-i18n="web.device.state">Состояние устройства</h2>
<div class="statrow"><span data-i18n="web.wifi">Wi-Fi</span><span class="value" id="wifi-state" data-i18n="web.checking">Проверка…</span></div>
<div class="statrow"><span data-i18n="web.network">Сеть</span><span class="value" id="wifi-ssid">—</span></div>
<div class="statrow"><span data-i18n="web.ip">IP-адрес</span><span class="value" id="wifi-ip">—</span></div>
<div class="statrow"><span data-i18n="web.signal">Уровень сигнала</span><span class="value" id="wifi-rssi">—</span></div>
<div class="statrow"><span data-i18n="web.battery">Заряд батареи</span><span class="value" id="battery-level">—</span></div>
<div class="statrow"><span data-i18n="web.access.point">Точка настройки</span><span class="value" id="ap-state">—</span></div>
<button class="secondary" style="margin-top:15px" onclick="showTab('settings')" data-i18n="web.configure.wifi">Настроить Wi-Fi</button>
</div>
<div class="card full" id="radio-catalog">
<div class="eyebrow" data-i18n="web.radio.stations">Радиостанции</div><h2 data-i18n="web.radio.choose">Выбор станции</h2>
<label for="radio-folder-select" data-i18n="web.radio.folder">Папка</label>
<select id="radio-folder-select" aria-label="Папка радиостанций" data-i18n-aria-label="web.radio.folder"></select>
<div id="radio-station-list" class="network-list"><p data-i18n="web.radio.loading">Загрузка списка станций…</p></div>
<div id="radio-station-message" class="message" role="status"></div>
</div>
</section>
<section id="stations" class="grid hidden">
<div class="card full">
<div class="eyebrow" data-i18n="web.catalog.library">Библиотека</div><h1 data-i18n="web.catalog.title">Каталог радиостанций</h1>
<p data-i18n="web.catalog.intro">Создавайте папки, добавляйте станции и задавайте порядок воспроизведения. Пустое название станции автоматически заменяется названием из потока, а при его отсутствии — URL.</p>
<div class="card" style="margin:16px 0;background:var(--panel2)">
<h2 data-i18n="web.catalog.file">Файл каталога</h2>
<p class="hint" data-i18n="web.catalog.file.hint">Сохраните весь список в JSON, отредактируйте его на компьютере и загрузите обратно. Импорт полностью заменяет каталог только после проверки файла.</p>
<div class="actions">
<a class="button secondary" href="/api/v1/catalog/export" style="display:inline-flex;align-items:center;text-decoration:none" data-i18n="web.catalog.export">Скачать stations.json</a>
<form id="catalog-import-form" style="display:flex;flex-wrap:wrap;gap:10px;align-items:center">
<input id="catalog-import-file" type="file" accept=".json,application/json" required style="max-width:260px">
<button class="primary" type="submit" id="catalog-import-button" data-i18n="web.catalog.import">Загрузить каталог</button>
</form>
</div>
<div id="catalog-import-message" class="message" role="status"></div>
</div>
<div class="grid" style="margin-top:18px">
<div>
<h2 data-i18n="web.catalog.folders">Папки</h2>
<form id="catalog-folder-form">
<label for="catalog-folder-name" data-i18n="web.catalog.folder.new">Новая папка</label>
<input id="catalog-folder-name" maxlength="48" required placeholder="Например, Джаз" data-i18n-placeholder="web.catalog.folder.placeholder">
<div class="actions"><button class="primary" type="submit" id="catalog-folder-add" data-i18n="web.catalog.folder.create">Создать папку</button></div>
</form>
<div id="catalog-folders" class="network-list"></div>
</div>
<div>
<h2 data-i18n="web.catalog.station.add.title">Добавить станцию</h2>
<form id="catalog-station-form">
<label for="catalog-station-folder" data-i18n="web.catalog.folder">Папка</label><select id="catalog-station-folder" required></select>
<label for="catalog-station-name" data-i18n="web.catalog.station.name">Название (необязательно)</label><input id="catalog-station-name" maxlength="96" placeholder="Из метаданных потока" data-i18n-placeholder="web.catalog.station.name.placeholder">
<label for="catalog-station-url" data-i18n="web.catalog.station.url">URL потока</label><input id="catalog-station-url" type="url" maxlength="512" required placeholder="https://example.com/radio.mp3">
<div class="actions"><button class="primary" type="submit" id="catalog-station-add" data-i18n="web.catalog.station.add">Добавить станцию</button></div>
</form>
</div>
</div>
<div id="catalog-message" class="message" role="status"></div>
</div>
<div class="card full">
<h2 data-i18n="web.catalog.station.list">Станции по папкам</h2>
<div id="catalog-stations" class="network-list"><p data-i18n="web.catalog.loading">Загрузка каталога…</p></div>
</div>
</section>
<section id="settings" class="grid hidden">
<div class="card">
<div class="eyebrow" data-i18n="web.network.connect">Подключение к сети</div><h1 data-i18n="web.wifi.setup">Настройка Wi-Fi</h1><p data-i18n="web.wifi.instructions">Выберите домашнюю сеть и введите пароль. После успешного подключения параметры сохранятся в памяти устройства.</p>
<div class="actions"><button class="secondary" id="scan" onclick="scanNetworks()" data-i18n="web.scan">Найти сети</button><span class="hint" id="scan-state" data-i18n="web.scan.waiting">Список сетей ещё не загружен.</span></div>
<div id="networks" class="network-list"></div>
<form id="wifi-form">
<label for="ssid" data-i18n="web.ssid">Имя сети (SSID)</label><input id="ssid" name="ssid" maxlength="32" required autocomplete="off" placeholder="Название Wi-Fi сети" data-i18n-placeholder="web.ssid.placeholder">
<label for="password" data-i18n="web.password">Пароль Wi-Fi</label><input id="password" name="password" type="password" maxlength="63" autocomplete="new-password" placeholder="Пароль сети" data-i18n-placeholder="web.password.placeholder">
<div class="actions"><button class="primary" id="connect" type="submit" data-i18n="web.connect">Подключиться</button><span class="hint" data-i18n="web.open.network.hint">Для открытой сети оставьте пароль пустым.</span></div>
</form>
<div id="wifi-message" class="message" role="status"></div>
</div>
<div class="card"><h2 data-i18n="web.network.state">Состояние сети</h2>
<div class="statrow"><span data-i18n="web.state">Состояние</span><span class="value" id="net-status">—</span></div>
<div class="statrow"><span data-i18n="web.connected.network">Подключённая сеть</span><span class="value" id="net-ssid">—</span></div>
<div class="statrow"><span data-i18n="web.device.ip">IP устройства</span><span class="value" id="net-ip">—</span></div>
<div class="statrow"><span data-i18n="web.setup.ap">Точка доступа настройки</span><span class="value" id="net-ap">—</span></div>
<p class="hint" data-i18n="web.ap.hint">Если домашняя сеть недоступна, InterRadio поднимает собственную точку доступа. Подключитесь к ней и откройте адрес <b>192.168.4.1</b>. Интерфейс предназначен для локальной сети: не публикуйте его в интернете и не настраивайте перенаправление порта 80.</p>
</div>
<div class="card full">
<h2 data-i18n="web.time.title">Часы и часовой пояс</h2>
<p data-i18n="web.time.intro">Время синхронизируется через NTP при подключении к Wi-Fi. Укажите часовой пояс в формате POSIX TZ; настройка сохраняется в памяти устройства.</p>
<form id="timezone-form">
<label for="timezone-preset" data-i18n="web.time.preset">Выберите часовой пояс</label>
<select id="timezone-preset" aria-label="Предустановленный часовой пояс" data-i18n-aria-label="web.time.preset">
<option value="UTC0" data-i18n="web.time.utc">UTC</option>
<option value="EST5EDT,M3.2.0/2,M11.1.0/2" data-i18n="web.time.toronto">Торонто / Нью-Йорк</option>
<option value="CST6CDT,M3.2.0/2,M11.1.0/2" data-i18n="web.time.chicago">Чикаго</option>
<option value="MST7MDT,M3.2.0/2,M11.1.0/2" data-i18n="web.time.denver">Денвер</option>
<option value="PST8PDT,M3.2.0/2,M11.1.0/2" data-i18n="web.time.vancouver">Ванкувер / Лос-Анджелес</option>
<option value="GMT0BST,M3.5.0/1,M10.5.0/2" data-i18n="web.time.london">Лондон</option>
<option value="CET-1CEST,M3.5.0,M10.5.0/3" data-i18n="web.time.berlin">Берлин / Центральная Европа</option>
<option value="MSK-3" data-i18n="web.time.moscow">Москва</option>
<option value="JST-9" data-i18n="web.time.tokyo">Токио</option>
<option value="custom" data-i18n="web.time.custom">Другой (POSIX TZ)</option>
</select>
<label for="timezone" data-i18n="web.time.rule">Правило часового пояса (для режима «Другой»)</label>
<input id="timezone" name="timezone" maxlength="48" required value="UTC0" autocomplete="off" spellcheck="false" placeholder="EST5EDT,M3.2.0/2,M11.1.0/2">
<p class="hint" data-i18n="web.time.examples">Примеры: UTC — <code>UTC0</code>; Торонто — <code>EST5EDT,M3.2.0/2,M11.1.0/2</code>; Москва — <code>MSK-3</code>; Лондон — <code>GMT0BST,M3.5.0/1,M10.5.0/2</code>.</p>
<div class="actions"><button class="primary" id="timezone-save" type="submit" data-i18n="web.time.save">Сохранить часовой пояс</button><span class="hint" id="timezone-state" data-i18n="web.time.loading">Текущее значение загружается…</span></div>
<div id="timezone-message" class="message" role="status"></div>
</form>
</div>
<div class="card full">
<div class="eyebrow" data-i18n="web.service">Сервис устройства</div><h1 data-i18n="web.diagnostics.title">Журнал диагностики</h1>
<p data-i18n="web.diagnostics.instructions">Последние события с момента включения устройства. Журнал хранится в оперативной памяти и доступен без USB/Serial. Обновление выполняется автоматически.</p>
<div class="statrow"><span data-i18n="web.filesystem">LittleFS</span><span class="value" id="fs-state" data-i18n="web.checking">Проверка…</span></div>
<div class="actions"><button class="secondary" id="log-refresh" type="button" data-i18n="web.refresh">Обновить</button><label style="display:flex;align-items:center;gap:8px;margin:0"><input id="log-auto" type="checkbox" checked style="width:auto"> <span data-i18n="web.auto.refresh">Автообновление</span></label></div>
<pre id="diagnostic-log" class="logbox" aria-live="polite" data-i18n="web.log.waiting">Ожидание журнала…</pre>
</div>
</section>
<section id="updates" class="grid hidden">
<div class="card full">
<div class="eyebrow" data-i18n="web.maintenance">Обслуживание устройства</div><h1 data-i18n="web.firmware.update">Обновление прошивки</h1>
<p data-i18n="web.firmware.instructions">Выберите готовый бинарный файл <b>firmware.bin</b>, собранный PlatformIO для InterRadio / ESP32-S3-N16R8. Повторная компиляция не требуется: устройство запишет переданный файл в неактивный OTA-раздел и перезагрузится.</p>
<form id="firmware-form">
<label for="firmware-file" data-i18n="web.firmware.file">Файл прошивки (.bin)</label>
<input id="firmware-file" name="firmware" type="file" accept=".bin,application/octet-stream" required>
<div class="actions"><button class="primary" id="firmware-upload" type="submit" data-i18n="web.upload.install">Загрузить и установить</button><span class="hint" id="firmware-state" data-i18n="web.firmware.wait">До завершения обновления не отключайте питание устройства.</span></div>
<progress id="firmware-progress" max="100" value="0" style="width:100%;height:12px;margin-top:16px;accent-color:var(--accent);display:none"></progress>
<div id="firmware-message" class="message" role="status"></div>
</form>
<p class="hint" data-i18n="web.firmware.warning">Во время обновления воспроизведение остановится. Не закрывайте страницу и не отключайте питание. После проверки образа устройство автоматически перезагрузится. Используйте только прошивки из доверенного источника.</p>
</div>
<div class="card full">
<h2 data-i18n="web.firmware.where">Где найти файл</h2>
<p data-i18n="web.firmware.path">Исходный код проекта и инструкции доступны в <a href="https://github.com/konstsaf/InterRadio" target="_blank" rel="noopener noreferrer">репозитории InterRadio</a>. После сборки PlatformIO файл прошивки находится в проекте: <code>.pio/build/esp32s3_devkitc1/firmware.bin</code>.</p>
</div>
<div class="card full">
<div class="eyebrow" data-i18n="web.localization">Локализация</div><h1 data-i18n="web.languages.title">Языковые пакеты</h1>
<p data-i18n="web.languages.instructions">Установите ZIP-пакет языка с компьютера. Установка работает локально, без интернета, и не прерывает воспроизведение радио.</p>
<div class="card full">
<div class="eyebrow" data-i18n="web.language.active">Активный язык</div>
<p id="locale-current">Активен: Русский</p>
<div id="locale-message" class="message" role="status"></div>
<div class="actions"><button class="secondary" id="language-delete" type="button" data-i18n="web.language.delete">Удалить выбранный языковой пакет</button></div>
</div>
<form id="language-form">
<label for="language-file" data-i18n="web.language.file">ZIP-файл языкового пакета</label>
<input id="language-file" name="language" type="file" accept=".zip,application/zip" required>
<div class="actions"><button class="primary" id="language-upload" type="submit" data-i18n="web.language.upload">Проверить и установить</button><span class="hint" id="language-state" data-i18n="web.language.maxsize">Максимальный размер архива — 256 КиБ.</span></div>
<progress id="language-progress" max="100" value="0" style="width:100%;height:12px;margin-top:16px;accent-color:var(--accent);display:none"></progress>
<div id="language-message" class="message" role="status"></div>
</form>
<div class="statrow"><span data-i18n="web.installed.packs">Установленные пакеты</span><span class="value" id="language-installed">—</span></div>
<div class="statrow"><span data-i18n="web.state">Состояние</span><span class="value" id="language-install-state">Ожидание</span></div>
</div>
</section>


<div class="footer">InterRadio · <a href="https://github.com/konstsaf/InterRadio/blob/main/LICENSE" target="_blank" rel="noopener noreferrer">GNU GPL v3.0</a> · <a href="https://github.com/konstsaf/InterRadio" target="_blank" rel="noopener noreferrer" data-i18n="web.footer.repository">Репозиторий</a></div>
</main>
<script>
const $=id=>document.getElementById(id);
function showTab(name){document.querySelectorAll('.tab').forEach(b=>b.classList.toggle('active',b.dataset.tab===name));['radio','stations','settings','updates'].forEach(id=>$(id).classList.toggle('hidden',name!==id));if(name==='radio')refreshRadioCatalog();if(name==='stations')refreshCatalog();if(name==='settings'){refreshStatus();refreshLog()}if(name==='updates')refreshLanguageStatus()}
document.querySelectorAll('.tab').forEach(b=>b.addEventListener('click',()=>showTab(b.dataset.tab)));
function message(text,error=false){const el=$('wifi-message');el.textContent=text;el.className='message'+(error?' error':'');el.style.display='block'}
let activeTranslations={};
function tr(key,fallback=''){return activeTranslations[key]||fallback}
function setLocalizedContent(el,value){
 const template=document.createElement('template');
 template.innerHTML=value;
 const allowedTags=new Set(['B','STRONG','EM','CODE','BR','A']);
 const sanitize=node=>{
  Array.from(node.childNodes).forEach(child=>{
   if(child.nodeType===Node.ELEMENT_NODE){
    if(!allowedTags.has(child.tagName)){
     child.replaceWith(document.createTextNode(child.textContent));
    }else if(child.tagName==='A'){
     const href=child.getAttribute('href')||'';
     if(!href.startsWith('https://github.com/konstsaf/InterRadio')){
      child.replaceWith(document.createTextNode(child.textContent));
     }else{
      Array.from(child.attributes).forEach(attribute=>child.removeAttribute(attribute.name));
      child.setAttribute('href',href);
      child.setAttribute('target','_blank');
      child.setAttribute('rel','noopener noreferrer');
      sanitize(child);
     }
    }else{
     Array.from(child.attributes).forEach(attribute=>child.removeAttribute(attribute.name));
     sanitize(child);
    }
   }else if(child.nodeType!==Node.TEXT_NODE){
    child.remove();
   }
  });
 };
 sanitize(template.content);
 el.replaceChildren(template.content.cloneNode(true));
}
const localizationDefaults=new WeakMap();
const placeholderDefaults=new WeakMap();
const ariaLabelDefaults=new WeakMap();
function applyLocalization(data){
 activeTranslations=data.translations||{};
 document.documentElement.lang=data.locale||'ru-RU';
 document.documentElement.dataset.locale=data.locale||'ru-RU';
 document.title=tr('web.title','InterRadio');
 document.querySelectorAll('[data-i18n]').forEach(el=>{
  if(!localizationDefaults.has(el))localizationDefaults.set(el,el.innerHTML);
  const value=activeTranslations[el.dataset.i18n];
  setLocalizedContent(el,value!==undefined?value:localizationDefaults.get(el));
 });
 document.querySelectorAll('[data-i18n-aria-label]').forEach(el=>{
  if(!ariaLabelDefaults.has(el))ariaLabelDefaults.set(el,el.getAttribute('aria-label')||'');
  const value=activeTranslations[el.dataset.i18nAriaLabel];
  el.setAttribute('aria-label',value!==undefined?value:ariaLabelDefaults.get(el));
 });
 document.querySelectorAll('[data-i18n-placeholder]').forEach(el=>{
  if(!placeholderDefaults.has(el))placeholderDefaults.set(el,el.placeholder);
  const value=activeTranslations[el.dataset.i18nPlaceholder];
  el.placeholder=value!==undefined?value:placeholderDefaults.get(el);
 });
 $('locale-current').textContent=tr('web.language.active.value','Активен: ')+data.displayName;
 if(radioCatalogData)renderRadioStationList();
 document.querySelectorAll('.eq-control output').forEach(el=>{const id=el.id.replace('-value','');const input=$(id);if(input)el.textContent=input.value+' '+tr('web.unit.db','дБ')});
 const select=$('header-locale');
 if(select&&Array.from(select.options).some(option=>option.value===data.locale))
  select.value=data.locale;
 return data;
}
async function refreshLocalization(){
 return applyLocalization(await api('/api/v1/localization'));
}
async function api(path,options){const r=await fetch(path,{cache:'no-store',...options});const data=await r.json();if(!r.ok)throw new Error(data.error||tr('web.error.request','Ошибка запроса'));return data}
async function refreshLog(){
 try{
  const data=await api('/api/v1/log');
  $('fs-state').textContent=data.filesystemReady?tr('web.fs.available','LittleFS доступна'):tr('web.fs.unavailable','Недоступна — используется встроенный режим');
  $('fs-state').style.color=data.filesystemReady?'var(--accent)':'var(--danger)';
  const lines=data.entries||[];
  $('diagnostic-log').textContent=lines.length?lines.join('\n'):tr('web.log.empty','Событий пока нет.');
  $('diagnostic-log').scrollTop=$('diagnostic-log').scrollHeight;
 }catch(e){$('diagnostic-log').textContent=tr('web.log.error','Не удалось получить журнал: ')+e.message}
}
$('log-refresh').addEventListener('click',refreshLog);
async function refreshLanguageStatus(){
 try{
  const s=await api('/api/v1/languages');
  const activeLocale=document.documentElement.dataset.locale||'ru-RU';
  $('language-install-state').textContent=tr('web.language.state.'+s.state,s.state);
  const installed=s.installed||[];
  $('language-installed').textContent=installed.length?installed.map(p=>p.displayName+' · '+p.locale+' · '+p.version).join(' | '):tr('web.no.packs','Пакеты не установлены');
  const options=[{locale:'ru-RU',displayName:tr('web.language.russian','Русский (встроенный)')}];
  installed.forEach(p=>{if(!options.some(o=>o.locale===p.locale))options.push({locale:p.locale,displayName:p.displayName})});
  const headerSelect=$('header-locale'), previous=headerSelect.value;headerSelect.replaceChildren();
  const shortLabel=tag=>{const code=(tag||'').split('-')[0].toLowerCase();return code==='ru'?'РУС':code==='en'?'ENG':code==='el'?'GRE':code.toUpperCase()};
  options.forEach(p=>{
   const compact=document.createElement('option');compact.value=p.locale;compact.textContent=shortLabel(p.locale);compact.title=p.displayName;headerSelect.append(compact);
  });
  const selected=options.some(o=>o.locale===activeLocale)?activeLocale:(options.some(o=>o.locale===previous)?previous:'ru-RU');
  headerSelect.value=selected;
  const deleteButton=$('language-delete');
  if(deleteButton)deleteButton.disabled=activeLocale==='ru-RU'||!installed.some(p=>p.locale===activeLocale);
  if(s.state==='failed'&&s.message){$('language-message').textContent=s.message;$('language-message').className='message error';$('language-message').style.display='block'}
  else if(s.state==='installed'){$('language-message').textContent=tr('web.language.installed','Language package installed successfully.');$('language-message').className='message';$('language-message').style.display='block'}
  else{$('language-message').style.display='none'}
  return s;
 }catch(e){$('language-install-state').textContent=tr('web.no.connection','Нет связи');$('language-message').textContent=e.message;$('language-message').className='message error';$('language-message').style.display='block';return null}
}
$('language-delete').addEventListener('click',async()=>{
 const locale=document.documentElement.dataset.locale||'ru-RU';
 if(locale==='ru-RU')return;
 if(!confirm(tr('web.language.delete.confirm','Remove the selected language pack?')))return;
 const button=$('language-delete');button.disabled=true;
 try{
  const result=await api('/api/v1/languages?locale='+encodeURIComponent(locale),{method:'DELETE'});
  applyLocalization(result.localization);
  await refreshLanguageStatus();
  $('locale-message').textContent=tr('web.language.delete.done','Language package removed. The built-in Russian language is active.');
  $('locale-message').className='message';$('locale-message').style.display='block';
 }catch(e){
  $('locale-message').textContent=tr('web.language.delete.error','Could not remove the language package: ')+e.message;
  $('locale-message').className='message error';$('locale-message').style.display='block';
  await refreshLanguageStatus();
 }
});
$('header-locale').addEventListener('change',async()=>{
 const select=$('header-locale'),requestedLocale=select.value;select.disabled=true;
 try{
  const localization=await api('/api/v1/languages/select',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({locale:requestedLocale})});
  applyLocalization(localization);
  await Promise.all([refreshStatus(),refreshLog()]);
  if(!$('stations').classList.contains('hidden'))await refreshCatalog();
  $('locale-message').textContent=tr('web.language.changed','Язык интерфейса и экрана изменён.');
  $('locale-message').className='message';$('locale-message').style.display='block';
 }catch(e){
  $('locale-message').textContent=e.message;$('locale-message').className='message error';$('locale-message').style.display='block';
  await refreshLanguageStatus();
 }finally{select.disabled=false}
});
$('language-form').addEventListener('submit',e=>{
 e.preventDefault();
 const file=$('language-file').files[0];if(!file)return;
 if(!file.name.toLowerCase().endsWith('.zip')){$('language-message').textContent=tr('web.language.file.invalid','Выберите ZIP-файл');$('language-message').className='message error';$('language-message').style.display='block';return}
 const button=$('language-upload'),progress=$('language-progress'),output=$('language-message');
 const form=new FormData();form.append('language',file,file.name);
 button.disabled=true;progress.style.display='block';progress.value=0;
 output.textContent=tr('web.language.uploading','Передача ZIP-пакета…');output.className='message';output.style.display='block';
 $('language-state').textContent=tr('web.language.uploading.status','Загрузка…');
 const xhr=new XMLHttpRequest();xhr.open('POST','/api/v1/languages/upload');xhr.timeout=120000;
 xhr.upload.onprogress=e=>{if(e.lengthComputable){progress.value=Math.round(e.loaded*100/e.total);$('language-state').textContent=tr('web.upload.progress','Передано ')+progress.value+'%'}};
 xhr.onload=async()=>{
  let result={};try{result=JSON.parse(xhr.responseText)}catch(_){}
  if(xhr.status===202&&result.accepted){
   output.textContent=tr('web.language.received','Архив принят. Проверка и распаковка выполняются на устройстве…');
   $('language-state').textContent=tr('web.language.installing','Проверка и установка…');
   let attempts=0;
   const timer=setInterval(async()=>{
    attempts++;const s=await refreshLanguageStatus();
    if(s&&(s.state==='installed'||s.state==='failed')){
     clearInterval(timer);button.disabled=false;
     if(s.state==='installed'){progress.value=100;$('language-state').textContent=tr('web.language.done',tr('web.install.done','Установка завершена'));output.className='message'}
     else{$('language-state').textContent=tr('web.language.rejected','Пакет отклонён');output.className='message error'}
    }else if(attempts>180){clearInterval(timer);button.disabled=false;$('language-state').textContent=tr('web.language.upload.progress.check','Проверка продолжается или прервана');}
   },700);
  }else{
   output.textContent=result.error||(tr('web.upload.error','Ошибка загрузки (HTTP ')+xhr.status+tr('web.upload.error.suffix',').'));output.className='message error';button.disabled=false;$('language-state').textContent=tr('web.retry','Можно повторить попытку');
  }
 };
 xhr.onerror=()=>{output.textContent=tr('web.language.connection.error','Соединение прервано. Проверьте состояние устройства и журнал диагностики.');output.className='message error';button.disabled=false};
 xhr.ontimeout=()=>{output.textContent=tr('web.language.timeout','Истекло время ожидания. Проверьте состояние устройства перед повторной загрузкой.');output.className='message error';button.disabled=false};
 xhr.send(form);
});
let stationCatalogData=null;
let radioCatalogData=null;
function renderRadioStationList(){
 const list=$('radio-station-list'), select=$('radio-folder-select');
 if(!radioCatalogData||!select.value){list.textContent=tr('web.radio.empty','В выбранной папке нет станций.');return}
 const folderId=Number(select.value);
 const stations=radioCatalogData.stations.filter(item=>item.folderId===folderId);
 list.replaceChildren();
 if(!stations.length){const empty=document.createElement('p');empty.textContent=tr('web.radio.empty','В выбранной папке нет станций.');list.append(empty);return}
 stations.forEach(station=>{
  const button=document.createElement('button');button.type='button';
  const playing=Number(station.id)===Number(radioCatalogData.currentStationId);
  button.className='network station-choice'+(playing?' active':'');
  button.setAttribute('aria-pressed',playing?'true':'false');
  const name=document.createElement('strong');name.textContent=station.name||station.url;
  const state=document.createElement('small');state.textContent=playing?tr('web.radio.playing','Сейчас играет'):'';
  button.append(name,state);
  button.addEventListener('click',()=>playRadioStation(station));
  list.append(button);
 });
}
function renderRadioCatalog(data,resetFolder=false){
 radioCatalogData=data;
 const select=$('radio-folder-select');
 const previous=Number(select.value);
 select.replaceChildren();
 data.folders.forEach(folder=>{
  const option=document.createElement('option');option.value=folder.id;option.textContent=folder.name;select.append(option);
 });
 if(!data.folders.length){
  select.disabled=true;
  $('radio-station-list').textContent=tr('web.radio.empty','В выбранной папке нет станций.');
  return;
 }
 select.disabled=false;
 const keepPrevious=!resetFolder&&data.folders.some(folder=>folder.id===previous);
 select.value=String(keepPrevious?previous:data.currentFolderId);
 if(!select.value)select.value=String(data.folders[0].id);
 renderRadioStationList();
}
async function refreshRadioCatalog(){
 try{renderRadioCatalog(await api('/api/v1/catalog'),!radioCatalogData)}
 catch(e){$('radio-station-list').textContent=e.message}
}
async function playRadioStation(station){
 const buttons=$('radio-station-list').querySelectorAll('button');
 buttons.forEach(button=>button.disabled=true);
 const output=$('radio-station-message');output.style.display='none';
 try{
  const body=new URLSearchParams({action:'playStation',id:String(station.id)});
  const data=await api('/api/v1/catalog/action',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
  stationCatalogData=data;renderCatalog(data);
  renderRadioCatalog(data,true);
  output.textContent=tr('web.radio.selected','Выбрана станция: ')+(station.name||station.url);
  output.className='message';output.style.display='block';
  await refreshStatus();
 }catch(e){
  output.textContent=e.message;output.className='message error';output.style.display='block';
 }finally{
  $('radio-station-list').querySelectorAll('button').forEach(button=>button.disabled=false);
 }
}
$('radio-folder-select').addEventListener('change',renderRadioStationList);
function catalogMessage(text,error=false){
 const el=$('catalog-message');el.textContent=text;el.className='message'+(error?' error':'');el.style.display='block';
}
async function catalogAction(values){
 const body=new URLSearchParams(values);
 const result=await api('/api/v1/catalog/action',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
 stationCatalogData=result;renderCatalog(result);return result;
}
function catalogButton(label,handler,kind='secondary'){
 const button=document.createElement('button');button.type='button';button.className=kind;button.textContent=label;
 button.addEventListener('click',handler);return button;
}
function renderCatalog(data){
 stationCatalogData=data;
 const folderList=$('catalog-folders'), stationList=$('catalog-stations'), select=$('catalog-station-folder');
 folderList.replaceChildren();stationList.replaceChildren();select.replaceChildren();
 data.folders.forEach((folder,index)=>{
  const option=document.createElement('option');option.value=folder.id;option.textContent=folder.name;select.append(option);
  const row=document.createElement('div');row.className='network';row.style.flexWrap='wrap';
  const title=document.createElement('strong');title.textContent=folder.name+' · '+folder.stationCount;
  const actions=document.createElement('span');actions.className='actions';actions.style.margin='0';
  actions.append(catalogButton('↑',async()=>runCatalogAction({action:'reorderFolder',id:folder.id,direction:'up'})),
                 catalogButton('↓',async()=>runCatalogAction({action:'reorderFolder',id:folder.id,direction:'down'})),
                 catalogButton(tr('web.catalog.rename','Переименовать'),async()=>{
                   const name=prompt(tr('web.catalog.folder.rename.prompt','Новое название папки:'),folder.name);if(name===null)return;
                   await runCatalogAction({action:'renameFolder',id:folder.id,name});
                 }));
  actions.append(catalogButton(tr('web.delete','Удалить'),async()=>deleteCatalogFolder(folder), 'secondary'));
  row.append(title,actions);folderList.append(row);
  const heading=document.createElement('h3');heading.textContent=folder.name+' ('+folder.stationCount+')';heading.style.margin='18px 0 4px';
  stationList.append(heading);
  const stations=data.stations.filter(item=>item.folderId===folder.id);
  if(!stations.length){const empty=document.createElement('p');empty.textContent=tr('web.catalog.folder.empty','В этой папке пока нет станций.');stationList.append(empty)}
  stations.forEach((station)=>{
   const stationRow=document.createElement('div');stationRow.className='network';stationRow.style.flexWrap='wrap';
   const info=document.createElement('span');info.style.minWidth='180px';info.style.flex='1';
   const name=document.createElement('strong');name.textContent=station.name||tr('web.catalog.station.name.fallback','Название из потока / URL');
   const url=document.createElement('small');url.textContent=station.url;url.style.display='block';url.style.overflowWrap='anywhere';
   info.append(name,url);
   const actions=document.createElement('span');actions.className='actions';actions.style.margin='0';
   actions.append(catalogButton('↑',()=>runCatalogAction({action:'reorderStation',id:station.id,direction:'up'})),
                  catalogButton('↓',()=>runCatalogAction({action:'reorderStation',id:station.id,direction:'down'})),
                  catalogButton(tr('web.edit','Изменить'),async()=>{
                    const nameValue=prompt(tr('web.catalog.station.rename.prompt','Название станции (пустое — брать из потока):'),station.name);if(nameValue===null)return;
                    const urlValue=prompt(tr('web.catalog.station.url.prompt','URL потока:'),station.url);if(urlValue===null)return;
                    await runCatalogAction({action:'updateStation',id:station.id,name:nameValue,url:urlValue});
                  }));
   actions.append(catalogButton(tr('web.move','Переместить'),async()=>{
    const choices=data.folders.filter(item=>item.id!==station.folderId).map(item=>item.id+': '+item.name).join('\n');
    if(!choices){alert(tr('web.catalog.move.none','Нет другой папки для перемещения.'));return}
    const target=prompt(tr('web.catalog.folder.move.id','Введите ID папки назначения:\n')+choices);if(target===null)return;
    await runCatalogAction({action:'moveStation',id:station.id,folderId:target});
   }));
   actions.append(catalogButton(tr('web.delete','Удалить'),async()=>{
    if(confirm(tr('web.catalog.station.delete.confirm','Удалить станцию «')+(station.name||station.url)+'»?'))await runCatalogAction({action:'deleteStation',id:station.id});
   }));
   stationRow.append(info,actions);stationList.append(stationRow);
  });
 });
 if(data.folders.length===0){folderList.textContent=tr('web.catalog.folder.none','Папок нет');select.disabled=true}
 else{select.disabled=false}
 renderRadioCatalog(data);
}
async function runCatalogAction(values){
 try{await catalogAction(values);catalogMessage(tr('web.catalog.saved','Каталог сохранён.'));return true}
 catch(e){catalogMessage(e.message,true);return false}
}
async function deleteCatalogFolder(folder){
 if(!confirm(tr('web.catalog.folder.delete.confirm','Удалить папку «')+folder.name+tr('web.catalog.folder.delete.suffix','»? Сначала выберите, что сделать с её станциями.')))return;
 const choice=prompt(tr('web.catalog.folder.delete.prompt','Действие со станциями:\n1 — перенести в существующую папку\n2 — создать новую папку и перенести\n3 — удалить станции вместе с папкой'));
 if(choice===null)return;
 let values={action:'deleteFolder',id:folder.id};
 if(choice==='1'){
  const choices=stationCatalogData.folders.filter(item=>item.id!==folder.id).map(item=>item.id+': '+item.name).join('\n');
  const target=prompt(tr('web.catalog.folder.move.id','Введите ID папки назначения:\\n')+choices);if(target===null)return;
  values.disposition='move';values.targetFolderId=target;
 }else if(choice==='2'){
  const name=prompt(tr('web.catalog.folder.new.prompt','Название новой папки:'));if(name===null)return;
  values.disposition='new';values.newFolderName=name;
 }else if(choice==='3'){
  if(!confirm(tr('web.catalog.folder.delete.all.confirm','Подтвердите удаление всех станций из папки «')+folder.name+'».'))return;
  values.disposition='delete';
 }else return;
 await runCatalogAction(values);
}
async function refreshCatalog(){
 try{renderCatalog(await api('/api/v1/catalog'))}
 catch(e){catalogMessage(e.message,true);$('catalog-stations').textContent=tr('web.catalog.load.error','Не удалось загрузить каталог.')}
}
$('catalog-import-form').addEventListener('submit',async e=>{
 e.preventDefault();
 const file=$('catalog-import-file').files[0];
 if(!file)return;
 if(file.size>96*1024){catalogMessage(tr('web.catalog.import.too.large','Файл слишком большой (максимум 96 КБ).'),true);return}
 if(!confirm(tr('web.catalog.import.confirm','Импорт полностью заменит текущий каталог. Продолжить?')))return;
 const button=$('catalog-import-button'),status=$('catalog-import-message');
 button.disabled=true;status.textContent=tr('web.catalog.import.processing','Загрузка и проверка файла…');status.className='message';status.style.display='block';
 try{
  const form=new FormData();form.append('file',file,file.name);
  const response=await fetch('/api/v1/catalog/import',{method:'POST',body:form,cache:'no-store'});
  const data=await response.json();
  if(!response.ok)throw new Error(data.error||tr('web.catalog.import.error','Не удалось импортировать каталог.'));
  renderCatalog(data);
  status.textContent=tr('web.catalog.import.done','Каталог загружен: ')+data.folders.length+tr('web.catalog.import.folders',' папок, ')+data.stations.length+tr('web.catalog.import.stations',' станций.');
  $('catalog-import-file').value='';
 }catch(error){
  status.textContent=error.message;status.className='message error';
 }finally{button.disabled=false}
});
$('catalog-folder-form').addEventListener('submit',async e=>{
 e.preventDefault();const name=$('catalog-folder-name').value.trim();if(!name)return;
 if(await runCatalogAction({action:'addFolder',name}))$('catalog-folder-name').value='';
});
$('catalog-station-form').addEventListener('submit',async e=>{
 e.preventDefault();
 const folderId=$('catalog-station-folder').value;
 if(!folderId){catalogMessage(tr('web.catalog.folder.create.first','Сначала создайте папку.'),true);return}
 if(await runCatalogAction({action:'addStation',folderId,name:$('catalog-station-name').value,url:$('catalog-station-url').value.trim()})){
  $('catalog-station-name').value='';$('catalog-station-url').value='';
 }
});
async function refreshStatus(){
 try{
  const s=await api('/api/v1/status'),connected=s.connected;
  if(document.activeElement!==$('volume')){$('volume').value=s.volume;$('volume-value').textContent=(s.volume*4)+'%'}
  $('station').textContent=s.station||'InterRadio';
  if(radioCatalogData&&s.currentStationId!==undefined){radioCatalogData.currentStationId=Number(s.currentStationId);radioCatalogData.currentFolderId=Number(s.currentFolderId);renderRadioStationList()}
  const eq=s.equalizer||{bass:0,mid:0,treble:0};
  [['bass','eq-bass'],['mid','eq-mid'],['treble','eq-treble']].forEach(([key,id])=>{if(document.activeElement!==$(id))$(id).value=eq[key]||0;$(id+'-value').textContent=(Number($(id).value)>0?'+':'')+$(id).value+' '+tr('web.unit.db','дБ')});
  $('track').textContent=s.folderSelection?tr('web.track.folder.selection','Выбор папки: вращайте энкодер, короткое нажатие откроет её станции.'):(s.stationSelection?tr('web.track.selection','Выбор станции: вращайте энкодер, короткое нажатие подтвердит выбор.'):(connected?(s.radioRequested?(s.streamReady?(s.streamTitle||tr('web.track.no.title','Название композиции не передаётся')):tr('web.track.starting','Ожидаем начало воспроизведения…')):tr('web.track.wait.start','Wi-Fi подключён. Запуск радиопотока…')):tr('web.track.waiting','Подключите устройство к Wi-Fi, чтобы начать воспроизведение.')));
  const state=connected?tr('web.connected','Подключено'):tr('web.not.connected','Нет подключения');
  $('wifi-state').innerHTML='<span class="statusdot '+(connected?'ok':'warn')+'"></span>'+state;
  $('wifi-ssid').textContent=s.ssid||'—';$('wifi-ip').textContent=s.ip||'—';
  $('wifi-rssi').textContent=connected?s.rssi+' dBm':'—';
  const batteryPercent=Number(s.batteryPercent);
  $('battery-level').textContent=Number.isFinite(batteryPercent)?Math.max(0,Math.min(100,Math.round(batteryPercent)))+'%':'—';
  $('ap-state').textContent=s.apActive?s.apSsid+' · '+s.apIp:tr('web.disabled','Выключена');
  if(document.activeElement!==$('timezone')){
   $('timezone').value=s.timezone||'UTC0';
   const preset=$('timezone-preset');
   const known=Array.from(preset.options).some(o=>o.value!=='custom'&&o.value===(s.timezone||'UTC0'));
   preset.value=known?(s.timezone||'UTC0'):'custom';
  }
  $('timezone-state').textContent=tr('web.time.saved','Сохранено: ')+(s.timezone||'UTC0');
  $('net-status').textContent=s.connecting?tr('web.connecting','Подключение…'):state;
  $('net-ssid').textContent=s.ssid||'—';$('net-ip').textContent=s.ip||'—';
  $('net-ap').textContent=s.apActive?s.apSsid+' · '+s.apIp:tr('web.disabled','Выключена');
  if(s.error)message(s.error,true);
 }catch(e){$('wifi-state').textContent=tr('web.no.connection','Нет связи')}
}
$('timezone-preset').addEventListener('change',()=>{
 const value=$('timezone-preset').value;
 if(value!=='custom'){$('timezone').value=value;$('timezone').focus()}
 else{$('timezone').focus();$('timezone').select()}
});
$('timezone-form').addEventListener('submit',async e=>{
 e.preventDefault();
 const button=$('timezone-save'), output=$('timezone-message');
 button.disabled=true;output.style.display='none';
 try{
  const body=new URLSearchParams({timezone:$('timezone').value.trim()});
  const result=await api('/api/v1/timezone',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});
  $('timezone').value=result.timezone;$('timezone-state').textContent=tr('web.time.saved','Сохранено: ')+result.timezone;
  output.textContent=tr('web.time.saved.message','Часовой пояс сохранён. При наличии Wi-Fi запрошена синхронизация времени.');output.className='message';output.style.display='block';
 }catch(err){output.textContent=err.message;output.className='message error';output.style.display='block'}
 finally{button.disabled=false}
});
async function scanNetworks(){
 const b=$('scan');b.disabled=true;$('scan-state').textContent=tr('web.scanning','Поиск сетей…');$('networks').replaceChildren();
 try{
  let data=await api('/api/v1/networks?refresh=1');
  while(data.scanning){await new Promise(r=>setTimeout(r,900));data=await api('/api/v1/networks')}
  $('scan-state').textContent=data.networks.length?tr('web.scan.found','Найдено сетей: ')+data.networks.length:tr('web.scan.none','Сети не найдены');
  data.networks.forEach(n=>{
   const btn=document.createElement('button');btn.type='button';btn.className='network';
   const name=document.createElement('span');name.textContent=n.ssid||tr('web.hidden.network','(скрытая сеть)');
   const info=document.createElement('small');info.textContent=n.rssi+' dBm · '+(n.secure?tr('web.secured','Защищена'):tr('web.open','Открытая'));
   btn.append(name,info);btn.addEventListener('click',()=>{$('ssid').value=n.ssid;$('password').focus()});$('networks').append(btn);
  });
 }catch(e){$('scan-state').textContent=e.message}finally{b.disabled=false}
}
$('wifi-form').addEventListener('submit',async e=>{e.preventDefault();const b=$('connect');b.disabled=true;message(tr('web.wifi.sending','Отправляем параметры сети…'));try{const body=new URLSearchParams({ssid:$('ssid').value,password:$('password').value});await api('/api/v1/wifi',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body});message(tr('web.wifi.accepted','Параметры приняты. Ожидаем подключения к Wi-Fi…'));$('password').value='';let attempts=0;const timer=setInterval(async()=>{attempts++;await refreshStatus();try{const s=await api('/api/v1/status');if(s.connected){clearInterval(timer);message(tr('web.wifi.connected.message','Устройство подключено к сети ')+s.ssid+'. IP: '+s.ip);b.disabled=false}else if(attempts>30){clearInterval(timer);message(tr('web.wifi.connect.failed','Подключение не подтверждено. Проверьте пароль и доступность сети.'),true);b.disabled=false}}catch(_){if(attempts>30){clearInterval(timer);b.disabled=false}}},1000)}catch(err){message(err.message,true);b.disabled=false}});
$('firmware-form').addEventListener('submit',e=>{
 e.preventDefault();
 const file=$('firmware-file').files[0];
 if(!file){return}
 if(!file.name.toLowerCase().endsWith('.bin')){$('firmware-message').textContent=tr('web.firmware.file.invalid','Выберите файл с расширением .bin');$('firmware-message').className='message error';$('firmware-message').style.display='block';return}
 const button=$('firmware-upload'), progress=$('firmware-progress'), output=$('firmware-message');
 const form=new FormData();form.append('firmware',file,file.name);
 button.disabled=true;progress.style.display='block';progress.value=0;
 output.textContent=tr('web.firmware.uploading','Передача файла на устройство…');output.className='message';output.style.display='block';
 const xhr=new XMLHttpRequest();xhr.open('POST','/api/v1/update');xhr.timeout=180000;
 xhr.upload.onprogress=e=>{if(e.lengthComputable){progress.value=Math.round(e.loaded*100/e.total);$('firmware-state').textContent=tr('web.upload.progress','Передано ')+progress.value+'%'}};
 xhr.onload=()=>{
  let result={};try{result=JSON.parse(xhr.responseText)}catch(_){}
  if(xhr.status>=200&&xhr.status<300&&result.updated){
   progress.value=100;output.textContent=tr('web.firmware.installed','Прошивка записана и проверена. Устройство перезагружается; подождите, затем обновите страницу.');$('firmware-state').textContent=tr('web.install.done','Установка завершена');
   setTimeout(()=>location.reload(),12000);
  }else{
   output.textContent=result.error||(tr('web.firmware.upload.error','Ошибка обновления (HTTP ')+xhr.status+tr('web.firmware.upload.error.suffix',').'));output.className='message error';button.disabled=false;$('firmware-state').textContent=tr('web.retry','Можно повторить попытку');
  }
 };
 xhr.onerror=()=>{output.textContent=tr('web.connection.interrupted','Соединение прервано. Проверьте состояние устройства перед повторной загрузкой.');output.className='message error';button.disabled=false};
 xhr.ontimeout=()=>{output.textContent=tr('web.firmware.timeout','Истекло время ожидания. Не отключайте питание; проверьте, перезагрузилось ли устройство.');output.className='message error';button.disabled=false};
 xhr.send(form);
});
let volumeTimer=null;let volumeRequest=Promise.resolve();
let equalizerTimer=null;let equalizerRequest=Promise.resolve();
function sendEqualizer(save=false){const values={bass:$('eq-bass').value,mid:$('eq-mid').value,treble:$('eq-treble').value};equalizerRequest=equalizerRequest.then(()=>api('/api/v1/equalizer',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({...values,save:save?'1':'0'})})).catch(e=>message(e.message,true))}
['bass','mid','treble'].forEach(key=>{const input=$('eq-'+key);input.addEventListener('input',()=>{$('eq-'+key+'-value').textContent=(Number(input.value)>0?'+':'')+input.value+' '+tr('web.unit.db','дБ');clearTimeout(equalizerTimer);equalizerTimer=setTimeout(()=>sendEqualizer(false),100)});input.addEventListener('change',()=>{clearTimeout(equalizerTimer);sendEqualizer(true)})});
function sendVolume(save=false){const value=$('volume').value;volumeRequest=volumeRequest.then(()=>api('/api/v1/volume',{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams({value,save:save?'1':'0'})})).catch(e=>message(e.message,true))}
$('volume').addEventListener('input',()=>{$('volume-value').textContent=(Number($('volume').value)*4)+'%';clearTimeout(volumeTimer);volumeTimer=setTimeout(()=>sendVolume(false),70)});
$('volume').addEventListener('change',()=>{clearTimeout(volumeTimer);sendVolume(true)});
refreshLocalization();refreshRadioCatalog();refreshLanguageStatus();refreshStatus();setInterval(refreshStatus,5000);setInterval(()=>{if(!$('settings').classList.contains('hidden')&&$('log-auto').checked)refreshLog();if(!$('updates').classList.contains('hidden'))refreshLanguageStatus()},2000);
</script>
</body></html>
)INTERRADIO_HTML";
