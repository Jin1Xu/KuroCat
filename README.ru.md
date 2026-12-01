<p align="center">
  <img src="assets/readme/hero-ru.svg" width="100%" alt="KuroCat — крошечный нативный чёрный кот, который печатает, кликает и играет вместе с вами. macOS, Windows, Linux / UOS.">
</p>

<p align="center">
  <a href="https://github.com/chanke17/KuroCat/releases/latest"><img src="https://img.shields.io/github/v/release/chanke17/KuroCat?style=flat-square&color=16161A&label=Release" alt="Последний релиз"/></a>
  <a href="https://github.com/chanke17/KuroCat/releases"><img src="https://img.shields.io/github/downloads/chanke17/KuroCat/total?style=flat-square&color=16161A&label=Downloads" alt="Всего загрузок"/></a>
  <a href="https://github.com/chanke17/KuroCat/stargazers"><img src="https://img.shields.io/github/stars/chanke17/KuroCat?style=flat-square&color=16161A&label=Stars" alt="Звёзды на GitHub"/></a>
  <a href="LICENSE"><img src="https://img.shields.io/github/license/chanke17/KuroCat?style=flat-square&color=16161A" alt="Лицензия MIT"/></a>
  <a href="https://signpath.io/"><img src="https://img.shields.io/badge/Code%20Signing-SignPath.io-16161A?style=flat-square" alt="Подпись кода — SignPath.io"/></a>
</p>

<p align="center">
  <a href="README.md">English</a> · <a href="README.zh-CN.md">简体中文</a> · <b>Русский</b>
  <br/>
  <a href="https://github.com/chanke17/KuroCat/releases/latest"><b>Скачать</b></a> ·
  <a href="https://kurocat.cc/en/">Демо в браузере</a> ·
  <a href="https://workshop.kurocat.cc/">Мастерская скинов</a> ·
  <a href="https://kurocat.cc/obs-guide/">Гайд по OBS</a>
</p>

**В этом форке** над котом виден остаток лимитов Codex. Войдите в Codex CLI с учётной записью ChatGPT и запустите собранное из этого репозитория приложение от обычного пользователя. Например, `5h 72% / 7d 48%` показывает остаток на пять часов и семь дней. Приложение получает уведомления от локального сервера Codex и обновляет данные каждую минуту. Ссылки выше ведут на сборки исходного проекта.

<br/>

<p align="center">
  <img src="assets/demo_typing.gif" width="32%" alt="Кот печатает вместе с вами; нажатые клавиши всплывают как кейкапы"/>
  <img src="assets/demo_hunting.gif" width="32%" alt="Быстро потрясите мышью — кот переходит в режим охоты с огромными круглыми глазами"/>
  <img src="assets/demo_combo.gif" width="32%" alt="Набор текста с мышью; третья клавиша нажимается задней лапой"/>
</p>
<p align="center"><sub><b>Печать</b> — нажимает то же, что и вы &nbsp;·&nbsp; <b>Охота</b> — потрясите мышью &nbsp;·&nbsp; <b>Комбо</b> — третья клавиша задней лапой</sub></p>

---

KuroCat — чёрный кот, который сидит на рабочем столе перед маленькой клавиатурой и мышью. Он **в реальном времени повторяет то, что делают ваши руки**: отдельные клавиши, сочетания, движения мыши — даже в полноэкранных играх. На каждой платформе это нативное приложение, поэтому оно маленькое, лёгкое и не отправляет ваши данные. Стримеры используют его как прозрачный оверлей в OBS, а остальным просто приятно, что рядом кот.

## Почему KuroCat

| | KuroCat | Питомцы на Electron / Web |
| :--- | :--- | :--- |
| **Размер** | **~802 КБ** (один `.exe` для Windows без зависимостей) | 80–150 МБ и больше (встроенный Chromium) |
| **Нагрузка** | Нативные Swift / C++17, в простое частота кадров снижается до 30/20/10 fps | Тяжёлый фоновый процесс рендеринга |
| **Ввод в играх** | **Настоящий аппаратный NKRO**, работает в играх на DirectX / Vulkan | Часто мешают IME, фокус игры или UAC |
| **2.5D-анимация** | Поворот головы по сфере как в Live2D + охотничьи глаза + «длинный кот» при перетаскивании | Простая смена картинок |
| **Скины и ИИ** | Онлайн-[мастерская 2.5D-скинов](https://workshop.kurocat.cc/) + [MCP-сервер для ИИ](mcp/README.md) | Ручное редактирование картинок |
| **Приватность** | **Всё обрабатывается локально в памяти**, нажатия нигде не записываются | Закрытый код или телеметрия |

## Как это работает

<p align="center">
  <img src="assets/readme/how-it-works-ru.svg" width="100%" alt="На каждой платформе KuroCat считывает аппаратный ввод (IOHIDManager + CGEventTap в macOS, Raw Input в Windows, XInput2 + evdev в Linux) и рисует кота нативным рендерером (CoreGraphics, GDI+, GTK3/Cairo) в прозрачном оверлее. Всё остаётся в локальной памяти.">
</p>

- **macOS** — два слоя: `IOHIDManager` (уровень HID ядра) + `CGEventTap`, переключение раскладки не мешает. Поддерживаются зажатые `WASD`, сочетания, отдельные модификаторы (`⌘ ⇧ ⌥ ⌃ Fn`), стрелки и `F1–F12`.
- **Windows** — нативный `Raw Input API (RIDEV_INPUTSINK)` с аппаратными скан-кодами: нажатия и мелкие движения мыши видны даже в играх на DirectX / Vulkan.
- **Linux и UOS / Kylin** — два слоя: `XInput2` + `evdev` ядра. **В UOS / Deepin / Ubuntu с X11 работает сразу, без `sudo`**; в Wayland добавьте пользователя в группу `input`.

## Что он умеет

- **2.5D-поворот головы** — голова, уши, глаза и усы поворачиваются к курсору с реалистичной сферической перспективой. Клавиатура и мышь стоят перед котом, как у вас: клавиатура слева, мышь справа.
- **Режим охоты** — быстро потрясите мышью: зрачки становятся огромными и круглыми, кот припадает к земле и быстрее машет хвостом.
- **Задняя лапа и хвост** — зажмите 3 клавиши, и кот нажмёт лишнюю задней лапой; зажмите 4 — в ход пойдёт хвост.
- **Бегущая подсветка** — RGB-огонёк, как комета, бежит по диагонали клавиатуры; чем больше клавиш зажато, тем он быстрее и длиннее (отключается отдельно).
- **Механическая клавиатура** — объёмные кейкапы, верх которых проседает при нажатии, и необязательный звук переключателей (линейные / тактильные / кликающие, по умолчанию выключен) с регулировкой громкости в **Настройки → Взаимодействие**.
- **Поглаживание и сон** — погладьте кота по голове, и он довольно зажмурится `— —` и засияет искорками; без дела он уснёт, выпуская `z`.
- **Пропуск кликов** — прозрачные области пропускают клики; для соревновательных игр есть **полный пропуск кликов**, а ещё автозапуск.
- **Скины и статистика** — встроенные окрасы (классический чёрный, сиамский, американский короткошёрстный, рыже-белый, полосатый табби) плюс скины `.kurocat` и клавиатуры `.kurokb` от сообщества. 3 темы клавиатуры, 6+ цветов глаз, 5 размеров, счётчик нажатий за день и KPM в реальном времени.
- **Три языка интерфейса** — 简体中文 / English / Русский, переключаются в **Настройки → Язык** на всех платформах.
- **Проверенные обновления** — встроенный апдейтер устанавливает релиз, только если его SHA-256 совпадает с хешем, который публикует GitHub (зеркало для Китая — просто более быстрый источник загрузки).

<details>
<summary><b>Шесть состояний встроенных скинов</b></summary>
<br/>

| Классический чёрный кот | Сиамский кот |
| :---: | :---: |
| <img src="assets/preview_black.jpg" width="420" alt="Классический чёрный кот"/> | <img src="assets/preview_siamese.jpg" width="420" alt="Сиамский кот"/> |

| Американский короткошёрстный | Рыже-белый кот |
| :---: | :---: |
| <img src="assets/preview_shorthair.jpg" width="420" alt="Американский короткошёрстный"/> | <img src="assets/preview_orangeWhite.jpg" width="420" alt="Рыже-белый кот"/> |

<p align="center">
  <img src="assets/preview_tabby_windows.png" width="520" alt="Классический чёрный и полосатый табби сидят и печатают"/>
</p>

</details>

---

## Скачать и запустить

Готовые сборки — в **[GitHub Releases](https://github.com/chanke17/KuroCat/releases/latest)**:

### macOS (Universal: Apple Silicon и Intel · macOS 11+)
1. Скачайте `KuroCat-macOS-universal.zip`, распакуйте и перетащите `KuroCat.app` в **Программы** (приложение живёт в строке меню, без значка в Dock).
2. Нажмите на подсказку внизу и включите `KuroCat` в **Системные настройки → Конфиденциальность и безопасность → Мониторинг ввода**, затем выберите **Перезапустить KuroCat** в строке меню.
3. Пока включён **полный пропуск кликов**, пользуйтесь значком в строке меню или **зажмите `⌥ Option`, чтобы нажать правой кнопкой / перетащить кота**.

<details>
<summary>🛠️ Сборка из исходников на macOS</summary>

```bash
chmod +x build.sh
./build.sh
open KuroCat.app
```

</details>

### Windows (Windows 7 SP1 / 8 / 10 / 11 x64)
1. Скачайте один файл `KuroCat-Windows-x64.exe` (~**802 КБ**, без внешних зависимостей). Запустите двойным щелчком — программа живёт в системном трее.
2. Пока включён **полный пропуск кликов**, выйти из него или открыть меню можно так:
   - глобальная комбинация: **`Ctrl + Alt + Shift + P`**;
   - временно: зажмите **`Alt`** и нажмите правой кнопкой / перетащите кота;
   - через значок в трее или **повторно запустив `KuroCat.exe`** — пропуск кликов сбросится и откроется меню.

<details>
<summary>❓ Вопросы по Windows и сборка из исходников</summary>

- **В игре кот следит за мышью, но не за клавиатурой?** Игры, запущенные от имени администратора, прячут нажатия от обычных программ. Нажмите правой кнопкой по коту → **Перезапустить от имени администратора** (или включите **Ручной запуск от админа**).
- **Кот пропадает в игре?** Переключите игру из *эксклюзивного полноэкранного* режима в *оконный без рамки*.
- **После загрузки всё равно просит обновиться?** Был запущен старый процесс; новые версии сами закрывают старые при запуске.

**Сборка из исходников (MSVC / MinGW / CMake):**
```bat
cd windows
build.bat
:: Или через CMake
cmake -B build && cmake --build build --config Release
```

</details>

### Linux и UOS / Kylin (x86_64 и ARM64)
Поддерживаются **Ubuntu 20.04+ / Debian 11+ / Deepin / UOS / Kylin / Arch / Fedora**:

1. **Установка без пароля (рекомендуется для UOS / Kylin)**: распакуйте `KuroCat-Linux-x86_64.tar.gz` или `KuroCat-Linux-arm64.tar.gz` и выполните `bash install.sh` (ставит в `~/.local` без `sudo`; удаление — `bash uninstall.sh`). Подробности — в `INSTALL.ru.txt` внутри архива.
2. **Пакет `.deb`**:
   ```bash
   sudo apt install ./KuroCat-Linux-amd64.deb
   ```

<details>
<summary>❓ Linux / Wayland / сборка из исходников</summary>

- **Сеансы Wayland**: один раз выполните `sudo usermod -aG input $USER` и перезайдите — заработает захват через `evdev` ядра.
- **Kylin не даёт поставить `.deb`?** Переключите *Центр безопасности → Защита приложений / Контроль запуска* в «Предупреждать» или «Выкл.», либо используйте `install.sh`.
- **Сборка из исходников (в том числе для LoongArch)**:
  ```bash
  sudo apt install g++ pkg-config libgtk-3-dev libcairo2-dev libx11-dev libxi-dev
  cd linux && chmod +x build.sh build_deb.sh
  ./build.sh        # собрать программу
  ./build_deb.sh    # собрать пакет .deb
  ```

</details>

---

## Экосистема и инструменты

| Ресурс | Ссылка | Описание |
| :--- | :--- | :--- |
| **Официальный сайт** | [kurocat.cc/en/](https://kurocat.cc/en/) · [中文](https://kurocat.cc/) | Интерактивное 2.5D-демо в браузере, загрузки с проверкой SHA-256 и FAQ |
| **Мастерская и галерея скинов** | [workshop.kurocat.cc](https://workshop.kurocat.cc/) | Редактор 2.5D-скинов в браузере + бесплатные скины `.kurocat` и клавиатуры `.kurokb` |
| **Гайд по OBS** | [kurocat.cc/obs-guide](https://kurocat.cc/obs-guide/) | Захват прозрачного окна, хромакей `#00FF00` и настройка пропуска кликов для игр |
| **MCP-сервер KuroCat** | [mcp/README.md](mcp/README.md) | MCP-сервер на Node.js без зависимостей: Claude, Cursor и Antigravity могут создавать и устанавливать скины |
| **Спецификация формата скинов** | [Русский](docs/skin-format.ru.md) · [English](docs/skin-format.en.md) · [中文](docs/skin-format.md) | Схема `.kurocat` v1 и схема координат |
| **Порт для HarmonyOS PC** (сообщество) | [544138272/kurocatforharmonyos](https://github.com/544138272/kurocatforharmonyos) | Порт от @544138272 с поддержкой перетаскивания скинов из Skin Plaza. Не опубликован в официальном магазине из‑за требуемых разрешений; установка через DevEco Studio. Значок в Dock скрыть нельзя из‑за ограничений системы |

---

## Code signing policy

Free code signing provided by [SignPath.io](https://about.signpath.io/), certificate by [SignPath Foundation](https://signpath.org/). Что подписывается, роли команды и политика конфиденциальности описаны в [Code signing policy](docs/CODE_SIGNING_POLICY.md).

---

## Участие в проекте

- **Скины и клавиатуры**: откройте PR в [KuroCat-Workshop](https://github.com/chanke17/KuroCat-Workshop), чтобы опубликовать свои `.kurocat` или `.kurokb` в галерее сообщества.
- **Код и баг-репорты**: [Issues](https://github.com/chanke17/KuroCat/issues) и Pull Request'ы приветствуются!

<details>
<summary><b>📁 Структура проекта</b></summary>

```text
KuroCat/
├── Sources/                    # Нативный код macOS на Swift (Universal)
├── Resources/                  # Info.plist, AppIcon.icns и локализации для macOS
├── build.sh                    # Скрипт универсальной сборки для macOS
├── windows/                    # Нативный C++17 для Windows (Win32 + GDI+ + Raw Input)
├── linux/                      # Нативный C++17 для Linux и UOS (GTK3 + Cairo + XInput2 + evdev)
├── shared/                     # Общий код: формат скинов, проверка обновлений, язык интерфейса
├── mcp/                        # MCP-сервер на Node.js без зависимостей
├── docs/                       # Спецификация формата скинов и скриншоты
└── .github/workflows/build.yml # Автоматическая сборка релизов для всех платформ
```

</details>

---

## Приватность и подпись кода

- **Приватность**: все сигналы клавиатуры и мыши обрабатываются **только локально в памяти и в реальном времени** — нажатия нигде не записываются и не сохраняются. Кроме проверки обновлений, KuroCat не делает никаких сетевых запросов.
- **Политика подписи кода**: бесплатную подпись кода предоставляет [SignPath.io](https://signpath.io/), сертификат — [SignPath Foundation](https://signpath.org/).
  - **Коммиттеры и ревьюеры**: мейнтейнеры `chanke17/KuroCat` (воспроизводимая сборка через GitHub Actions).
  - **Утверждающие**: владелец репозитория (`chanke17`).

## Поддержать KuroCat

Если KuroCat радует вас, вы можете поддержать дальнейшую разработку через WeChat. Спасибо!

<img src="homepage/assets/kurocat_reward.png" alt="Код поддержки через WeChat" width="260" />

## История звёзд

<a href="https://star-history.com/#chanke17/KuroCat&Date">
 <picture>
   <source media="(prefers-color-scheme: dark)" srcset="https://api.star-history.com/svg?repos=chanke17/KuroCat&type=Date&theme=dark" />
   <source media="(prefers-color-scheme: light)" srcset="https://api.star-history.com/svg?repos=chanke17/KuroCat&type=Date" />
   <img alt="График истории звёзд" src="https://api.star-history.com/svg?repos=chanke17/KuroCat&type=Date" width="600" />
 </picture>
</a>

## Лицензия

Распространяется по [лицензии MIT](LICENSE).
