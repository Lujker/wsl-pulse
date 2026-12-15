<p align="center"><img src="docs/banner.svg" width="100%" alt="WSL Pulse — Windows and Linux, one taskbar"></p>

<p align="center">
  <a href="https://github.com/Lujker/wsl-pulse/actions/workflows/windows.yml"><img alt="Windows build" src="https://github.com/Lujker/wsl-pulse/actions/workflows/windows.yml/badge.svg"></a>
  <a href="https://github.com/Lujker/wsl-pulse/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Lujker/wsl-pulse?color=109f80&amp;label=release"></a>
  <img alt="Windows 10 and 11 x64" src="https://img.shields.io/badge/Windows-10%20%2F%2011%20x64-1867b8">
</p>

<p align="center"><a href="https://lujker.github.io/wsl-pulse/?lang=ru">Сайт</a> · <a href="README.md">English</a> · <a href="https://github.com/Lujker/wsl-pulse/releases">Версии</a> · <a href="https://github.com/Lujker/wsl-pulse/issues">Сообщить о проблеме</a></p>

**WSL Pulse** показывает нагрузку Windows и состояние дистрибутивов Linux прямо на панели задач. Проверка не запускает остановленные дистрибутивы.

<p align="center"><img src="docs/taskbar.png" alt="Расширенный индикатор на панели задач" width="340"></p>

## Установка

| Windows 10 и 11, x64 | Как запустить |
| --- | --- |
| [**Скачать установщик**](https://github.com/Lujker/wsl-pulse/releases/latest/download/WSL-Pulse-Setup-x64.exe) | Установка для текущего пользователя. Ярлык и запуск при входе в систему выбираются отдельно. |
| [**Портативная версия**](https://github.com/Lujker/wsl-pulse/releases/latest/download/WSL-Pulse-Portable-x64.zip) | Распакуйте архив и откройте `WslPulse.exe`. |
| [Контрольные суммы](https://github.com/Lujker/wsl-pulse/releases/latest/download/SHA256SUMS.txt) | Сравните с выводом команды `Get-FileHash .\WSL-Pulse-Setup-x64.exe -Algorithm SHA256`. |

Файлы без цифровой подписи. Используйте официальный раздел Releases. Перед обновлением или удалением выберите **Закрыть монитор** в меню значка в трее. Установленную версию можно удалить через параметры Windows. У портативной достаточно удалить распакованный файл.

## Что показывают индикаторы

<p align="center"><img src="docs/dashboard.png" width="414" alt="Пример интерфейса с демонстрационными данными"></p>

- **WSL 2/4** означает, что запущены два из четырёх дистрибутивов. Список обновляется примерно каждые 30 секунд. Для ручной проверки нажмите F5.
- **VM** показывает общую оценку памяти VmmemWSL или Vmmem. Она может включать Docker и другие виртуальные машины. Эта память уже учтена в расходе ОЗУ Windows. После остановки Linux она освобождается постепенно.
- **CPU и ОЗУ** обновляются раз в две секунды. Графики охватывают последние две минуты. После пяти высоких замеров подряд монитор подсказывает, что проверить.
- **Сеть** показывает скорость приёма и передачи на физических адаптерах.

## Управление

Левый щелчок по капсуле открывает или сворачивает панель. Правый открывает меню. Там можно добавить CPU и ОЗУ, переключить язык или скрыть виджет. Крестик и Esc сворачивают окно в трей.

| Параметр запуска | Результат |
| --- | --- |
| `--tray` | Запуск со скрытым окном |
| `--widget` | Капсулы WSL и VM |
| `--host` | Дополнительно CPU и ОЗУ |

Виджет расположен поверх основной горизонтальной панели задач рядом с Argus или треем. При нехватке места он может перекрывать кнопки. Его можно отключить в меню. Настройки меню действуют до выхода из программы.

## Приватность

Измерения хранятся в оперативной памяти. Нет телеметрии и автоматического завершения приложений. Имена дистрибутивов видны в окне, проверяйте скриншоты перед публикацией.

Кнопка «Управление» появляется при наличии локального ярлыка `%LOCALAPPDATA%\WSL Pulse\Controller.lnk`. Он открывается только по щелчку. Используйте ярлык доверенной программы. Если его нет, кнопка обновляет список WSL.

[Сборка, тесты и выпуск пакетов](README.md#build-and-test)
