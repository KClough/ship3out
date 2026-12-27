/* Все русские строки игры. Кодировка UTF-8.
 * Меняйте текст в кавычках, сохраняя номера, имена, %s, %d и коды кнопок.
 * В таблице оригинала важны пробелы в конце строк и единицы длины трасс. */
#ifndef SHIP_TEXT_RU_H
#define SHIP_TEXT_RU_H

/* Оригинал: номера сообщений LANG2. Пропущенные номера берутся из английского. */
#ifdef SHIP_LANG2_MESSAGES
static const char *const messages[] = {
    [0] = "ПИТ",
    [1] = "КП",
    [2] = "НЕУДАЧА",
    [3] = "ВРЕМЯ ВЫШЛО",
    [4] = "КОРАБЛЬ УНИЧТОЖЕН",
    [5] = "ИТОГИ ГОНКИ",
    [6] = "КРУГ",
    [7] = "ПОЗДРАВЛЯЕМ",
    [8] = "БЕЗ МЕДАЛИ",
    [9] = "МЕСТО",
    [10] = "УНИЧТОЖЕНО",
    [11] = "ВРЕМЯ",
    [12] = "ДОБАВЛЕНО ВРЕМЯ",
    [13] = "УДЛ",
    [14] = "ВВЕДИТЕ ИМЯ ФАЙЛА",
    [15] = "ПРОВЕРКА КАРТ",
    [16] = "ПАМЯТИ",
    [17] = "Данные Wipeout 3 уже есть",
    [18] = "ЭТО НЕ СОХРАНЕНИЕ",
    [19] = "ИГРЫ WIPEOUT3",
    [20] = "КАРТА ПАМЯТИ НЕ",
    [21] = "ОТФОРМАТИРОВАНА",
    [22] = "Ошибка форматирования",
    [23] = "КАРТА ПАМЯТИ",
    [24] = "СБОЙ ЗАПИСИ ФАЙЛА",
    [25] = "Нет карты памяти",
    [26] = "ОШИБКА ЗАГРУЗКИ ФАЙЛА",
    [27] = "ОШИБКА ЗАПИСИ ФАЙЛА",
    [28] = "ОШИБКА УДАЛЕНИЯ ФАЙЛА",
    [29] = "Загрузка... Не вынимайте карту памяти",
    [30] = "Сохранение игры",
    [31] = "УДАЛЕНИЕ ДАННЫХ ИГРЫ",
    [32] = "ВЫБЕРИТЕ БЛОК",
    [33] = "КАРТЫ ПАМЯТИ ДЛЯ",
    [34] = "ЗАГРУЗКИ ИГРЫ",
    [35] = "ЗАПИСИ ИГРЫ",
    [36] = "УДАЛЕНИЯ ДАННЫХ",
    [37] = "ВЫБЕРИТЕ КАРТУ ПАМЯТИ",
    [38] = "НЕ ОТФОРМАТИРОВАНА",
    [39] = "заполнена",
    [40] = "НЕТ КАРТЫ ПАМЯТИ",
    [41] = "Нажмите кнопку",
    [42] = "-",
    [43] = "ИЗНУТРИ",
    [44] = "СНАРУЖИ",
    [45] = "КАБИНА",
    [46] = "ВЫКЛ",
    [47] = "ВКЛ",
    [48] = "ВЫКЛ",
    [49] = "ВКЛ",
    [50] = "ВЫКЛ",
    [51] = "ВКЛ",
    [52] = "ВЫКЛ",
    [53] = "В ПОРТУ 1 НЕТ КОНТРОЛЛЕРА",
    [54] = "ОДИН",
    [55] = "ДВА",
    [56] = "ТРИ",
    [57] = "ЧЕТЫРЕ",
    [58] = "ПЯТЬ",
    [59] = "ШЕСТЬ",
    [60] = "СЕМЬ",
    [61] = "ВОСЕМЬ",
    [62] = "ДЕВЯТЬ",
    [63] = "ДЕСЯТЬ",
    [64] = "РЕЖИМ ЗВУКА ",
    [65] = "ТРЕК CD ",
    [66] = "РАЗДЕЛЕНИЕ ЭКРАНА ",
    [67] = "ФОРМАТ ЭКРАНА ",
    [68] = "ДИНАМ",
    [69] = "ВЫБОР",
    [70] = "НАЗАД",
    [71] = "Psygnosis : логотип Psygnosis и Wipeout3 - < или > и ~ 1990-9",
    [72] = "компании Psygnosis Ltd .",
    [73] = "Выберите язык стрелками",
    [74] = "Нажмите START для начала игры",
    [75] = "Выберите класс стрелками",
    [76] = "Выберите трассу стрелками",
    [77] = "Игрок 1 : выберите команду стрелками",
    [78] = "Игрок 2 : выберите команду стрелками",
    [79] = "Сдвигайте экран стрелками",
    [80] = "Выберите настройки звука стрелками",
    [81] = "Измените настройку стрелками",
    [82] = "Выберите число игроков стрелками",
    [83] = "Выберите пункт меню стрелками",
    [84] = "Выберите пункт меню стрелками",
    [85] = "Выберите пункт меню стрелками",
    [86] = "СТАРТ",
    [87] = "НАСТРОЙКИ",
    [88] = "English",
    [89] = "Francais",
    [90] = "Espanol",
    [91] = "Italiano",
    [92] = "Deutsch",
    [93] = "ОДИН ИГРОК",
    [94] = "ОДИНОЧНАЯ ГОНКА",
    [95] = "НА ВРЕМЯ",
    [96] = "ИСПЫТАНИЯ",
    [97] = "БОЙ",
    [98] = "ТУРНИР",
    [99] = "VECTOR",
    [100] = "VENOM",
    [101] = "RAPIER",
    [102] = "PHANTOM",
    [103] = "ГОНКА ЗА МЕСТО",
    [104] = "ГОНКА НА ВРЕМЯ",
    [105] = "БОЕВАЯ ГОНКА",
    [106] = "КОМБИНИРОВАННАЯ ГОНКА",
    [107] = "ИСПЫТАНИЕ 1",
    [108] = "ИСПЫТАНИЕ 2",
    [109] = "ИСПЫТАНИЕ 3",
    [110] = "ИСПЫТАНИЕ 4",
    [111] = "ИСПЫТАНИЕ 5",
    [112] = "ИСПЫТАНИЕ 6",
    [113] = "ИСПЫТАНИЕ 7",
    [114] = "ИСПЫТАНИЕ 8",
    [115] = "УСЛОВИЯ ИСПЫТАНИЯ",
    [116] = "ИГРА",
    [117] = "УПРАВЛЕНИЕ",
    [118] = "ЗВУК",
    [119] = "ЭКРАН",
    [120] = "РЕКОРДЫ",
    [121] = "УСТАНОВИТЬ СВЯЗЬ",
    [122] = "ЗАГРУЗКА / ЗАПИСЬ",
    [123] = "ВЫХОД",
    [124] = "МЕНЮ ВЫБОРА",
    [125] = "КАМЕРА ",
    [126] = "СОПЕРНИКИ ",
    [127] = "ОРУЖИЕ ",
    [128] = "КОНТРОЛЬНЫЕ ТОЧКИ ",
    [129] = "ПОМОЩЬ ОТСТАЮЩИМ ",
    [130] = "КОНТРОЛЛЕР 1",
    [131] = "КОНТРОЛЛЕР 2",
    [132] = "ГАЗ",
    [133] = "ОГОНЬ",
    [134] = "СМЕНА ВИДА",
    [135] = "СБРОС ОРУЖИЯ",
    [136] = "ЛЕВЫЙ ТОРМОЗ",
    [137] = "ПРАВЫЙ ТОРМОЗ",
    [138] = "ФОРСАЖ",
    [139] = "ВИД НАЗАД",
    [140] = "СБРОС",
    [141] = "НАСТРОЙКА NEGCON",
    [142] = "КНОПКИ",
    [143] = "КАЛИБРОВКА",
    [144] = "КАЛИБРОВКА NEGCON",
    [145] = "ЦЕНТР РУЛЯ",
    [146] = "МАКС. ПОВОРОТ",
    [147] = "МЁРТВАЯ ЗОНА",
    [148] = "ГРОМКОСТЬ МУЗЫКИ",
    [149] = "ГРОМКОСТЬ ЭФФЕКТОВ",
    [150] = "СТЕРЕО",
    [151] = "МОНО",
    [152] = "ВПЕРЕМЕШКУ",
    [153] = "ПО ГОРИЗОНТАЛИ",
    [154] = "ПО ВЕРТИКАЛИ",
    [155] = "3x4 ОБЫЧНЫЙ",
    [156] = "16x9 ШИРОКИЙ",
    [157] = "СДВИГ ЭКРАНА",
    [158] = "ЗАГРУЗИТЬ",
    [159] = "СОХРАНИТЬ",
    [160] = "ОБЪЕДИНИТЬ РЕКОРДЫ",
    [161] = "ВЫБОР КАРТЫ ПАМЯТИ",
    [162] = "КАРТА ПАМЯТИ 1",
    [163] = "КАРТА ПАМЯТИ 2",
    [164] = "УСТАНОВКА СВЯЗИ",
    [165] = "СВЯЗЬ УСТАНОВЛЕНА : ВЕДУЩИЙ",
    [166] = "СВЯЗЬ УСТАНОВЛЕНА : ВЕДОМЫЙ",
    [167] = "НЕТ СВЯЗИ",
    [168] = "ЗАГРУЗКА",
    [169] = "НОВЫЙ ПРИЗРАК",
    [170] = "Обновить сохранение?",
    [171] = "ДИСК",
    [172] = "НАСТРОЙКА БОЯ",
    [173] = "ЦЕЛЬ ПО ОЧКАМ",
    [174] = "Подключите контроллер к порту 1",
    [175] = "Подключите контроллер к порту 2",
    [176] = "Psygnosis",
    [177] = "Нет заездов на время",
    [178] = "Лучшие круги",
    [179] = "Лучшие заезды",
    [180] = "Листайте рекорды стрелками влево и вправо",
    [181] = "Не задано",
    [182] = "Запись... Не вынимайте карту памяти",
    [183] = "Загрузка... Не вынимайте карту памяти",
    [184] = "ВИБРАЦИЯ",
    [185] = "ВИБРАЦИЯ КОНТРОЛЛЕРА 1 ",
    [186] = "ВИБРАЦИЯ КОНТРОЛЛЕРА 2 ",
    [187] = "КОМАНДА",
    [188] = "WIPEOUT THREE",
    [189] = "ОСОБОЕ ИЗДАНИЕ",
    [190] = "ДОБРО ПОЖАЛОВАТЬ",
    [191] = "Выберите язык игры стрелками",
    [192] = "РАЗОРВАТЬ СВЯЗЬ",
    [193] = "ВЫБОР КОМАНДЫ",
    [194] = "ВЫБОР БОНУСА",
    [195] = "КЛАСС",
    [196] = "ТРАССА",
    [197] = "ЗАГРУЗИТЬ ЗАЕЗД",
    [198] = "НОВЫЙ ЗАЕЗД",
    [199] = "ДРОН",
    [200] = "ВРЕМЯ ВЫШЛО",
    [201] = "ИГРА ОКОНЧЕНА",
    [202] = "УНИЧТОЖЕН",
    [203] = "МЕДЛЕННО",
    [204] = "ФИНИШ",
    [205] = "ИДЕАЛЬНЫЙ КРУГ",
    [206] = "ВЫ УВЕРЕНЫ ?",
    [207] = "ДА",
    [208] = "НЕТ",
    [209] = "НЕТ КОНТРОЛЛЕРА",
    [210] = "КОНТРОЛЛЕР",
    [211] = "ОТКЛЮЧЁН",
    [212] = "ПРОДОЛЖИТЬ",
    [213] = "НАЧАТЬ ЗАНОВО",
    [214] = "ВЫЙТИ ИЗ ИГРЫ",
    [215] = "ЗВУК",
    [216] = "ЦЕЛИ ЗАЕЗДА",
    [217] = "СЧЁТ",
    [218] = "ПОВТОР",
    [219] = "НАЗАД",
    [220] = "DUAL SHOCK ВКЛ",
    [221] = "DUAL SHOCK ВЫКЛ",
    [222] = "ПРОТОТИПЫ",
    [223] = "Карта памяти 1 заполнена",
    [224] = "Вставьте карту памяти с 1 свободным блоком",
    [225] = "Вставьте карту памяти с 2 свободными блоками",
    [226] = "На карте памяти 1 нет данных игры",
    [227] = "На карте памяти 2 нет данных игры",
    [228] = "СВЯЗЬ ПОТЕРЯНА",
    [229] = "СВЯЗЬ ПРЕРВАНА",
    [230] = "ПОДГОТОВКА",
    [231] = "ЖДИТЕ ВТОРОГО ИГРОКА",
    [232] = "ЧИТ ВКЛЮЧЁН",
    [233] = "СВЯЗЬ",
    [234] = "ВОЗВРАТ В МЕНЮ",
    [235] = "ЖДИТЕ",
    [236] = "ИГРОК 1",
    [237] = "ИГРОК 2",
    [238] = "ИГРОК 3",
    [239] = "ИГРОК 4",
    [240] = "ЖДИТЕ ИГРОКА 1",
    [241] = "ЖДИТЕ ИГРОКА 2",
    [242] = "ЖДИТЕ ОСТАЛЬНЫХ ИГРОКОВ",
    [243] = "ОСТАЛЬНЫХ",
    [244] = "ИГРОКОВ",
    [245] = "ФОРМАТИРОВАНИЕ КАРТЫ",
    [246] = "Карта памяти 1 отформатирована",
    [247] = "Форматировать карту памяти 1",
    [248] = "Форматировать карту памяти 2",
    [249] = "ИМЯ ИГРОКА 1 ПО УМОЛЧАНИЮ",
    [250] = "ИМЯ ИГРОКА 2 ПО УМОЛЧАНИЮ",
    [251] = "Введите основное имя игрока 1",
    [252] = "Введите основное имя игрока 2",
    [253] = "ИМЕНА ПО УМОЛЧАНИЮ",
    [254] = "ИМЯ ПО УМОЛЧАНИЮ",
    [255] = "АВТОРЫ",
    [256] = "Заезд на время сохранён",
    [257] = "НАЧИСЛЕНО ОЧКОВ",
    [258] = "ТАБЛИЦА ТУРНИРА",
    [259] = "НОВЫЙ РЕКОРД КРУГА",
    [260] = "НОВЫЙ РЕКОРД ГОНКИ",
    [261] = "РЕКОРД КРУГА",
    [262] = "РЕКОРД ГОНКИ",
    [263] = "ВВЕДИТЕ ИМЯ",
    [264] = "ПОБЕДИТЕЛЬ",
    [265] = "ОБРЫВ СВЯЗИ",
    [266] = "[Пауза]",
    [267] = "ЖДИТЕ РЕСТАРТА",
    [268] = "ВЕДУЩИЙ",
    [269] = "ВЕДОМЫЙ",
    [270] = "Игра загружена",
    [271] = "Игра сохранена",
    [272] = "МЕСТО",
    [273] = "МЕДАЛЬ",
    [274] = "БЕЗ НАГРАДЫ",
    [275] = "БРОНЗА",
    [276] = "СЕРЕБРО",
    [277] = "ЗОЛОТО",
    [278] = "ПОЛУЧЕНО",
    [279] = "ВРЕМЯ ЗАЕЗДА",
    [280] = "ДВА ИГРОКА",
    [281] = "СЛЕДУЮЩАЯ ГОНКА",
    [282] = "СЛЕД. ИСПЫТАНИЕ",
    [283] = "НАЧАТЬ ЗАНОВО",
    [284] = "ПОВТОРИТЬ",
    [285] = "ГОНКА",
    [286] = "Ltd",
    [287] = "Проверка... Не вынимайте карту памяти",
    [288] = "Не вынимайте",
    [289] = "Перезаписать данные?",
    [290] = "Не удалось проверить состояние",
    [291] = "Запись отменена",
    [292] = "Форматирование... Не вынимайте карту памяти",
    [293] = "Запись... Не вынимайте карту памяти",
    [294] = "Ошибка записи",
    [295] = "Ошибка загрузки",
    [296] = "Новый заезд на время",
    [297] = "Перезаписать заезд на время?",
    [298] = "сбой",
    [299] = "Нажмите любую кнопку",
    [300] = "ДЛИНА [X/M]",
    [301] = "РЕКОРД ТРАССЫ",
    [302] = "РЕКОРД КРУГА",
    [303] = "ТЯГА",
    [304] = "СКОРОСТЬ",
    [305] = "ЩИТ",
    [306] = "МАНЁВР",
    [307] = "НИЧЬЯ",
    [308] = "Прежнее время",
    [309] = "Новое время",
    [310] = "Ошибка форматирования карты 1",
    [311] = "Ошибка форматирования карты 2",
    [312] = "Запись заезда на время отменена",
    [313] = "Запись игры отменена",
    [314] = "кнопка перезапишет прошлый заезд на время",
    [315] = "Заезд на время загружен",
    [316] = "Ошибка загрузки заезда",
    [317] = "АВТОЗАГРУЗКА",
    [318] = "Ошибка автозагрузки",
    [319] = "Автозагрузка завершена",
    [320] = "Карта памяти 1 заполнена",
    [321] = "Карта памяти 2 заполнена",
    [322] = "Ошибка записи заезда",
    [323] = "Мало свободных блоков",
    [324] = "ЗЕРКАЛЬНЫЕ ТРАССЫ",
    [325] = "ЛИГА WIP3OUT",
    [326] = "КЛАССИЧЕСКАЯ ЛИГА",
    [327] = "ПОСЛЕДНИЙ КРУГ",
    [328] = "На карте 1 нет заездов на время",
    [329] = "На карте 2 нет заездов на время",
    [330] = "Карта памяти 2 заполнена",
    [331] = "Карта памяти 1 не отформатирована",
    [332] = "Карта памяти 2 не отформатирована",
    [333] = "VECTOR ПРОЙДЕН",
    [334] = "VENOM ПРОЙДЕН",
    [335] = "RAPIER ПРОЙДЕН",
    [336] = "PHANTOM ПРОЙДЕН",
    [337] = "PHANTOM ОТКРЫТ",
    [338] = "ПРОТОТИП",
    [339] = "ДОСТУПНЫ",
    [340] = "ПРОЙДЕНО",
    [341] = "ГОНКИ ЗА МЕСТО",
    [342] = "ГОНКИ НА ВРЕМЯ",
    [343] = "БОЕВЫЕ ГОНКИ",
    [344] = "КОМБИНИРОВАННЫЕ ГОНКИ",
    [345] = "Карта памяти 2 отформатирована",
};
#endif

/* Подписи оригинала вне LANG2. */
#define RU_DS_DISTANCE "ДЛИНА"
#define RU_DS_RACE_RECORD "РЕКОРД ГОНКИ"
#define RU_DS_LAP_RECORD "РЕКОРД КРУГА"
#define RU_DS_TEAM "КОМАНДА"
#define RU_DS_CLASS "КЛАСС"
#define RU_DS_PILOT_GUIDE "УПРАВЛЕНИЕ"
#define RU_DS_THRUST_CONFIRM "ГАЗ / ВЫБОР"
#define RU_DS_FIRE_WEAPON "ОГОНЬ"
#define RU_DS_DISCARD_WEAPON "СБРОС ОРУЖИЯ"
#define RU_DS_CAMERA_BACK "КАМЕРА / НАЗАД"
#define RU_DS_AIRBRAKES "АЭРОТОРМОЗА"
#define RU_DS_PAUSE "ПАУЗА"
#define RU_DS_B_SELECT_X_BACK "B  ВЫБОР     X  НАЗАД"
#define RU_DS_POSITION "ПОЗИЦИЯ"
#define RU_DS_LAP "КРУГ"
#define RU_DS_PAUSED "ПАУЗА"
#define RU_DS_RESULTS "РЕЗУЛЬТАТЫ"
#define RU_DS_RACE_TIME "ВРЕМЯ ГОНКИ"
#define RU_DS_SPEED "СКОРОСТЬ"
#define RU_DS_KM_H "КМ/Ч"
#define RU_DS_LAST "КРУГ"
#define RU_DS_BEST "ЛУЧШИЙ"
#define RU_DS_ENERGY "ЭНЕРГИЯ"

#define RU_MAIN_MENU "ГЛАВНОЕ МЕНЮ"
#define RU_SPEED_CLASS_FORMAT "КЛАСС %s"
#define RU_PLACE_SUFFIX "-Е"
#define RU_SPEED_CLASS "КЛАСС СКОРОСТИ"
#define RU_PLAYERS "ЧИСЛО ИГРОКОВ"
#define RU_LINK_UP "СЕТЕВАЯ ИГРА"
#define RU_LOGO "ЛОГОТИП"
#define RU_TEXT_READS "ТЕКСТ ЧИТАЕТСЯ"
#define RU_LEFT_TO_RIGHT "СЛЕВА НАПРАВО"
#define RU_FONT "ШРИФТ:"
#define RU_DESIGN "ДИЗАЙН: MITDR"
#define RU_IMPLEMENTATION "РЕАЛИЗАЦИЯ:"

/* Настройки видео на PlayStation. */
#define RU_PSX_VIDEO "ВИДЕО"
#define RU_PSX_WIDE "16:9 ШИРОКИЙ"
#define RU_PSX_STANDARD "4:3 ОБЫЧНЫЙ"
#define RU_PSX_NTSC "NTSC 60 ГЦ"
#define RU_PSX_PAL "PAL 50 ГЦ"

/* Remastered: заголовки и пункты меню — прописными, подсказки — обычным регистром. */

/* Настройки и их значения */
#define RU_YES "ДА"
#define RU_NO "НЕТ"
#define RU_ON "ВКЛ"
#define RU_OFF "ВЫКЛ"
#define RU_AUTO "АВТО"
#define RU_NONE "НЕТ"
#define RU_UNASSIGNED "НЕ НАЗНАЧЕНО"
#define RU_BACK "НАЗАД"
#define RU_MISC "ПРОЧЕЕ"
#define RU_LEGACY "НАСТРОЙКИ ПОРТА"
#define RU_CONTROLS "УПРАВЛЕНИЕ"
#define RU_CONTROLLERS "КОНТРОЛЛЕРЫ"
#define RU_PLAYER_1 "УПРАВЛЕНИЕ ИГРОКА 1"
#define RU_PLAYER_2 "УПРАВЛЕНИЕ ИГРОКА 2"
#define RU_BIND_KEYS "КЛАВИАТУРА"
#define RU_BIND_DIGITAL "КНОПКИ"
#define RU_BIND_PAD "КНОПКИ ГЕЙМПАДА"
#define RU_BIND_AXIS "ОСИ ГЕЙМПАДА"
#define RU_MAP_1 "УПРАВЛЕНИЕ: ИГРОК 1"
#define RU_MAP_2 "УПРАВЛЕНИЕ: ИГРОК 2"
#define RU_HOTKEYS "ГОРЯЧИЕ КЛАВИШИ"
#define RU_MENU_CONTROLS "УПРАВЛЕНИЕ В МЕНЮ"
#define RU_MAPPINGS "НАЗНАЧЕНИЕ КНОПОК"
#define RU_INPUT_DEVICE "УСТРОЙСТВО ВВОДА"
#define RU_KEYBOARD "КЛАВИАТУРА"
#define RU_CONTROLLER "ГЕЙМПАД"
#define RU_GAMEPAD "ГЕЙМПАД"
#define RU_BUTTON "КНОПКА"
#define RU_KEY "КЛАВИША"
#define RU_RESET_KEYS "СБРОСИТЬ КЛАВИШИ"
#define RU_NAME_1 "ИМЯ ИГРОКА 1"
#define RU_NAME_2 "ИМЯ ИГРОКА 2"
#define RU_CHARACTER "БУКВА"
#define RU_PRESET "ПРОФИЛЬ"
#define RU_RENDERER "ГРАФИКА"
#define RU_PRESENTATION "ГРАФИКА"
#define RU_FULLSCREEN "ПОЛНЫЙ ЭКРАН"
#define RU_WINDOWED "В ОКНЕ"
#define RU_DISPLAY_MODE "РЕЖИМ ЭКРАНА"
#define RU_SCALE "МАСШТАБ ОКНА"
#define RU_ASPECT "ФОРМАТ ЭКРАНА"
#define RU_WINDOW_SHAPE "ФОРМАТ ОКНА"
#define RU_PSX_COLOR "ЦВЕТА PSX"
#define RU_COLOR "ЦВЕТ"
#define RU_RESOLUTION "РАЗРЕШЕНИЕ"
#define RU_DOWNSAMPLE "УМЕНЬШИТЬ ДО"
#define RU_BOX_OUTPUT "ПОСЛЕ ФИЛЬТРА"
#define RU_DISTANCE "ДАЛЬНОСТЬ ОБЗОРА"
#define RU_FPS_LIMIT "ЛИМИТ FPS"
#define RU_VSYNC "ВЕРТ. СИНХР."
#define RU_ADAPTER "ВИДЕОКАРТА"
#define RU_SIM_RATE "ЧАСТОТА ФИЗИКИ"
#define RU_INPUT_LAG "ЗАДЕРЖКА ВВОДА"
#define RU_SPLIT_LAYOUT "РАЗДЕЛЕНИЕ ЭКРАНА"
#define RU_RACE_ASPECT "ФОРМАТ В ГОНКЕ"
#define RU_OFFSET_X "СДВИГ ПО ГОРИЗОНТАЛИ"
#define RU_OFFSET_Y "СДВИГ ПО ВЕРТИКАЛИ"
#define RU_RESET_POSITION "ПО ЦЕНТРУ"
#define RU_CLASSIC "КЛАССИКА"
#define RU_IMPROVED "УЛУЧШЕННЫЙ"
#define RU_MODERN "СОВРЕМЕННЫЙ"
#define RU_REMASTERED "РЕМАСТЕР"
#define RU_RIDICULOUS "ЗАПРЕДЕЛЬНЫЙ"
#define RU_CUSTOM "СВОЙ"
#define RU_FREE "СВОБОДНЫЙ"
#define RU_STRETCH "РАСТЯНУТЬ"
#define RU_NO_DITHER "БЕЗ ДИЗЕРИНГА"
#define RU_DITHER "С ДИЗЕРИНГОМ"
#define RU_RGB "ПОЛНЫЙ RGB"
#define RU_BITS_16 "16 БИТ"
#define RU_BITS_DITHER "16 БИТ С ДИЗЕРИНГОМ"
#define RU_BITS_32 "32 БИТ"
#define RU_NA "Н/Д"
#define RU_FULL "МАКСИМУМ"
#define RU_ALL "ВСЯ ТРАССА"
#define RU_DISPLAY "ПО МОНИТОРУ"
#define RU_UNCAPPED "БЕЗ ЛИМИТА"
#define RU_STOCK_PAL "СТАНДАРТ PAL"
#define RU_LAG_ORIGINAL "ИСХОДНАЯ"
#define RU_REDUCED "СНИЖЕННАЯ"
#define RU_TURBO "ТУРБО"
#define RU_OSD "СТАТИСТИКА"
#define RU_OVERLAY "СТАТИСТИКА"
#define RU_CONFIG "НАСТРОЙКИ"
#define RU_FPS "FPS"
#define RU_GRAPH "ГРАФИК"
#define RU_DETAILED "ПОДРОБНО"
#define RU_TOUCH_OVERLAY "ЭКРАННЫЕ КНОПКИ"
#define RU_TOUCH_STEERING "СЕНСОРНЫЙ РУЛЬ"
#define RU_DIGITAL "КНОПКИ"
#define RU_ANALOG "АНАЛОГОВЫЙ"
#define RU_RECORDING "ЗАПИСЬ ПОВТОРОВ"
#define RU_AUTO_RECORD "АВТОЗАПИСЬ"
#define RU_UNAVAILABLE "НЕДОСТУПНО"
#define RU_AUTOSAVED "АВТОСОХРАНЕНИЕ"
#define RU_ENABLED "ВКЛ"
#define RU_SKIP_MOVIES "ПРОПУСК ЗАСТАВОК"
#define RU_STARTUP_UPDATES "ОБНОВЛЕНИЯ ПРИ ЗАПУСКЕ"
#define RU_LANGUAGE "ЯЗЫК"
#define RU_ANALOG_BRAKES "АНАЛОГОВЫЕ АЭРОТОРМОЗА"
#define RU_ADAPTIVE_BRAKES "АДАПТИВНЫЕ АЭРОТОРМОЗА"
#define RU_FEEDBACK "ОТДАЧА КУРКОВ"
#define RU_RUMBLE "ВИБРАЦИЯ"
#define RU_LIGHT "СЛАБАЯ"
#define RU_STRONG "СИЛЬНАЯ"
#define RU_EXTRACT "ИЗВЛЕЧЬ ФАЙЛЫ ИГРЫ"
#define RU_EXTRACTING "ИЗВЛЕЧЕНИЕ ФАЙЛОВ"
#define RU_CANCELLING "ОТМЕНА ИЗВЛЕЧЕНИЯ"
#define RU_EXTRACTED "ФАЙЛЫ ИЗВЛЕЧЕНЫ"
#define RU_CLEANUP_NEXT "ОЧИСТКА ЗАПЛАНИРОВАНА"
#define RU_CONFIRM_CLEANUP "ПОДТВЕРДИТЕ ОЧИСТКУ"
#define RU_CLEANUP "УДАЛИТЬ ИЗВЛЕЧЁННЫЕ ФАЙЛЫ"

/* Подсказки */
#define RU_H_CLASSIC "Графика и частота кадров как на PSX"
#define RU_H_IMPROVED "Плавнее движение / Исходная физика"
#define RU_H_MODERN "Высокое разрешение / Быстрый отклик"
#define RU_H_REMASTERED "Видна вся трасса / Исходная физика"
#define RU_H_RIDICULOUS "Максимум деталей / Частота физики 8x"
#define RU_H_CUSTOM "Ваш набор настроек"
#define RU_H_PRESENTATION "Исходная или улучшенная графика"
#define RU_H_ADAPTER "Видеокарта для отрисовки игры"
#define RU_H_WINDOW "Развернуть игру на весь экран"
#define RU_H_RESOLUTION "Внутреннее разрешение игры"
#define RU_H_BOX "Уменьшить изображение для сглаживания"
#define RU_H_ASPECT "Соотношение ширины и высоты экрана"
#define RU_H_DITHER "Глубина цвета и дизеринг"
#define RU_H_DISTANCE "Как далеко видно трассу"
#define RU_H_FPS "Максимум кадров в секунду"
#define RU_H_VSYNC "Устранить разрывы изображения"
#define RU_H_SIM_RATE "Частота расчёта физики"
#define RU_H_INPUT_LAG "Время от нажатия до отклика"
#define RU_H_SCALE "Размер окна игры"
#define RU_H_SPLIT_LAYOUT "Разделение экрана для двух игроков"
#define RU_H_MUSIC_VOLUME "Громкость музыки"
#define RU_H_SFX_VOLUME "Громкость звуковых эффектов"
#define RU_H_AUDIO_MODE "Стерео или моно"
#define RU_H_MUSIC_TRACK "Выбор музыки для гонки"
#define RU_H_MUSIC "Включить фоновую музыку"
#define RU_H_ADD_MUSIC "Добавить свою музыку"
#define RU_H_REMOVE_MUSIC "Управление добавленной музыкой"
#define RU_H_VIEW "Начальное положение камеры"
#define RU_H_OPPONENTS "Число кораблей на старте"
#define RU_H_WEAPONS "Разрешить оружие в гонках"
#define RU_H_CHECKPOINTS "Ограничить время до контрольных точек"
#define RU_H_FLIP_TRACKS "Зеркально отразить трассу"
#define RU_H_NAME_1 "Имя первого игрока по умолчанию"
#define RU_H_NAME_2 "Имя второго игрока по умолчанию"
#define RU_H_PLAYER_1 "Настроить управление первого игрока"
#define RU_H_PLAYER_2 "Настроить управление второго игрока"
#define RU_H_MAPPINGS "Назначить кнопки для гонки"
#define RU_H_HOTKEYS "Назначить горячие клавиши"
#define RU_H_MENU_CONTROLS "Назначить кнопки навигации по меню"
#define RU_H_ANALOG_BRAKES "Торможение зависит от силы нажатия"
#define RU_H_FEEDBACK "Сопротивление курков с обратной связью"
#define RU_H_RUMBLE "Вибрация геймпада во время гонки"
#define RU_H_TOUCH_OVERLAY "Коснитесь экрана трижды для вызова кнопок"
#define RU_H_TOUCH_STEERING "Аналоговый руль или кнопки"
#define RU_H_RECORDS "Посмотреть лучшее время в гонках"
#define RU_H_LOAD_SAVE "Управление данными карты памяти"
#define RU_H_OVERLAY "Показать FPS и данные о производительности"
#define RU_H_RECORDING "Как сохранять повторы гонок"
#define RU_H_SKIP_MOVIES "Пропустить ролики при запуске"
#define RU_H_UPDATES "Искать новые версии при запуске"
#define RU_H_DONE "Вернуться в предыдущее меню"
#define RU_H_ASSIGN "Подтвердите выбор"
#define RU_H_CONTROLLER "Влево / вправо - выбрать геймпад"
#define RU_H_CHANGE "Влево / вправо - изменить"
#define RU_H_LOCKED "При записи профиль и частота физики фиксированы"
#define RU_H_STOP_EXTRACT "Подтвердите отмену извлечения"
#define RU_H_EXTRACTED "Файлы будут доступны после перезапуска"
#define RU_H_CLEANUP_NEXT "Перед очисткой игра проверит образ диска"
#define RU_H_CONFIRM_CLEANUP "Ещё раз для удаления файлов при запуске"
#define RU_H_CLEANUP_FAILED "Не удалось запланировать очистку"
#define RU_H_EXTRACT_FAILED "Ошибка извлечения. Подтвердите для повтора"

/* Музыка и выбор папок */
#define RU_AUDIO_MODE "ВЫВОД ЗВУКА"
#define RU_MUSIC_TRACK "ТРЕК"
#define RU_MUSIC "МУЗЫКА"
#define RU_LEGACY_MUSIC "МУЗЫКА"
#define RU_ADD_MUSIC "ДОБАВИТЬ МУЗЫКУ"
#define RU_REMOVE_MUSIC "УБРАТЬ МУЗЫКУ"
#define RU_ORIGINAL "ОРИГИНАЛ"
#define RU_NO_TRACKS "НЕТ ТРЕКОВ"
#define RU_RANDOM_GLOBAL "СЛУЧАЙНО ИЗ ВСЕХ"
#define RU_RANDOM_FOLDER "СЛУЧАЙНО ИЗ ПАПКИ"
#define RU_TRACK "ТРЕК"
#define RU_MUSIC_BUSY "ВЫБОР МУЗЫКИ"
#define RU_MUSIC_ADDED "МУЗЫКА ДОБАВЛЕНА"
#define RU_MUSIC_EMPTY "НЕТ ПОДХОДЯЩИХ ТРЕКОВ"
#define RU_MUSIC_BAD_ZIP "ОШИБКА ЧТЕНИЯ ZIP"
#define RU_MUSIC_ERROR "ОШИБКА ДОБАВЛЕНИЯ"
#define RU_MUSIC_ZIP_EMPTY "ZIP: НЕТ ПОДХОДЯЩИХ ТРЕКОВ"
#define RU_MUSIC_REMOVING "УДАЛЕНИЕ МУЗЫКИ"
#define RU_MUSIC_REMOVED "МУЗЫКА УДАЛЕНА"
#define RU_MUSIC_NONE_ADDED "НЕТ ДОБАВЛЕННОЙ МУЗЫКИ"
#define RU_MUSIC_REMOVE_ERROR "ОШИБКА УДАЛЕНИЯ"
#define RU_READING "ЧТЕНИЕ ПАПОК..."
#define RU_SOURCE "ИСТОЧНИК МУЗЫКИ"
#define RU_DELETE_FILES "УДАЛИТЬ КОПИИ ФАЙЛОВ"
#define RU_UNLINK "УБРАТЬ ИЗ ПЛЕЙЛИСТА"
#define RU_COPY_ZIP "СКОПИРОВАТЬ ИЗ ZIP"
#define RU_MUSIC_FOLDER "ПАПКА С МУЗЫКОЙ"
#define RU_PLAY_IN_PLACE "ИГРАТЬ БЕЗ КОПИРОВАНИЯ"
#define RU_COPY "СКОПИРОВАТЬ"
#define RU_USE_FOLDER "ВЫБРАТЬ ЭТУ ПАПКУ"
#define RU_REMOVE_FOLDER "УБРАТЬ ЭТУ ПАПКУ"
#define RU_H_OPEN "Выбор - открыть / L1 R1 - страницы"
#define RU_H_SOURCE "Выберите папку или ZIP с музыкой"
#define RU_H_COPY "Копировать или играть из этой папки"
#define RU_H_DELETE_FILES "Копии файлов будут удалены"
#define RU_H_UNLINK "Исходные файлы останутся на месте"
#define RU_SHUFFLE "перемешать папку"
#define RU_FOLDERS "папки"

/* Правила гонки и управление */
#define RU_INPUT_GAME_VIEW "КАМЕРА"
#define RU_INPUT_OPPONENTS "СОПЕРНИКИ"
#define RU_INPUT_WEAPONS "ОРУЖИЕ"
#define RU_INPUT_CHECKPOINTS "КОНТРОЛЬНЫЕ ТОЧКИ"
#define RU_INPUT_FLIP_TRACKS "ЗЕРКАЛЬНЫЕ ТРАССЫ"
#define RU_INPUT_PITCH_UP "ПОДНЯТЬ НОС"
#define RU_INPUT_PITCH_DOWN "ОПУСТИТЬ НОС"
#define RU_INPUT_STEER_LEFT "ПОВОРОТ ВЛЕВО"
#define RU_INPUT_STEER_RIGHT "ПОВОРОТ ВПРАВО"
#define RU_INPUT_PAUSE "ПАУЗА"
#define RU_INPUT_ACCELERATE "ГАЗ"
#define RU_INPUT_FIRE "ОГОНЬ"
#define RU_INPUT_FIRE_WEAPON "ОГОНЬ"
#define RU_INPUT_CHANGE_VIEW "СМЕНА ВИДА"
#define RU_INPUT_DROP "СБРОС ОРУЖИЯ"
#define RU_INPUT_DROP_WEAPON "СБРОС ОРУЖИЯ"
#define RU_INPUT_BRAKE_LEFT "ЛЕВЫЙ ТОРМОЗ"
#define RU_INPUT_BRAKE_RIGHT "ПРАВЫЙ ТОРМОЗ"
#define RU_INPUT_HYPERTHRUST "ГИПЕРТЯГА"
#define RU_INPUT_BOOSTER "УСКОРИТЕЛЬ"
#define RU_INPUT_REAR_VIEW "ВИД НАЗАД"
#define RU_INPUT_BACK_VIEW "ВИД НАЗАД"
#define RU_INPUT_STEERING_AXIS "ОСЬ РУЛЯ"
#define RU_INPUT_ANALOG_PITCH "ОСЬ ТАНГАЖА"
#define RU_INPUT_ANALOG_STEER "ОСЬ ПОВОРОТА"
#define RU_INPUT_TRIANGLE "ТРЕУГОЛЬНИК"
#define RU_INPUT_CROSS "КРЕСТ"
#define RU_INPUT_SQUARE "КВАДРАТ"
#define RU_INPUT_CIRCLE "КРУГ"
#define RU_INPUT_PAD_START "START"
#define RU_INPUT_PAD_SELECT "SELECT"
#define RU_INPUT_L1 "L1"
#define RU_INPUT_L2 "L2"
#define RU_INPUT_R1 "R1"
#define RU_INPUT_R2 "R2"
#define RU_INPUT_UP "ВВЕРХ"
#define RU_INPUT_DOWN "ВНИЗ"
#define RU_INPUT_LEFT "ВЛЕВО"
#define RU_INPUT_RIGHT "ВПРАВО"
#define RU_INPUT_CONFIRM "ВЫБОР"
#define RU_INPUT_START "СТАРТ"
#define RU_INPUT_CANCEL "ОТМЕНА"
#define RU_INPUT_DELETE "УДАЛИТЬ"
#define RU_INPUT_ALTERNATE "ДОП. ДЕЙСТВИЕ"
#define RU_INPUT_PREVIOUS "ПРЕДЫДУЩИЙ"
#define RU_INPUT_NEXT "СЛЕДУЮЩИЙ"
#define RU_INPUT_LEFT_TRIGGER "ЛЕВЫЙ КУРОК"
#define RU_INPUT_RIGHT_TRIGGER "ПРАВЫЙ КУРОК"
#define RU_INPUT_UNBOUND "НЕ НАЗНАЧЕНО"
#define RU_INPUT_DISCONNECTED "ОТКЛЮЧЁН"
#define RU_INPUT_RESET_DEFAULTS "СБРОСИТЬ"
#define RU_INPUT_PAUSE_EMULATION "ПАУЗА ЭМУЛЯЦИИ"
#define RU_INPUT_FRAME_ADVANCE "ШАГ НА КАДР"
#define RU_INPUT_FAST_FORWARD "ПРОМОТКА"
#define RU_INPUT_SWITCH_RENDERER "СМЕНА РЕНДЕРА"
#define RU_INPUT_CYCLE_OSD "СМЕНА СТАТИСТИКИ"
#define RU_INPUT_SCREENSHOT "СНИМОК ЭКРАНА"
#define RU_INPUT_REPLAY_CAMERA "КАМЕРА ПОВТОРА"
#define RU_INPUT_TOGGLE_HUD "ИНТЕРФЕЙС"
#define RU_INPUT_CYCLE_BOX "СМЕНА СГЛАЖИВАНИЯ"
#define RU_INPUT_RESOLUTION_DOWN "СНИЗИТЬ РАЗРЕШЕНИЕ"
#define RU_INPUT_RESOLUTION_UP "ПОВЫСИТЬ РАЗРЕШЕНИЕ"
#define RU_INPUT_QUICK_SAVE "БЫСТРОЕ СОХРАНЕНИЕ"
#define RU_INPUT_QUICK_LOAD "БЫСТРАЯ ЗАГРУЗКА"
#define RU_INPUT_REWIND "ПЕРЕМОТКА НАЗАД"
#define RU_INPUT_REWIND_FAST "УСКОРИТЬ ПЕРЕМОТКУ"
#define RU_INPUT_STEP_BACK "ШАГ НАЗАД"
#define RU_INPUT_STEP_FORWARD "ШАГ ВПЕРЁД"
#define RU_INPUT_STATE_SLOT "СЛЕДУЮЩИЙ СЛОТ"
#define RU_INPUT_STATE_RATE "СМЕНИТЬ ЧАСТОТУ ФИЗИКИ"
#define RU_INPUT_CONFLICT "Уже назначено. Переназначить?"
#define RU_INPUT_STICK_RIGHT "Отклоните стик вправо"
#define RU_INPUT_STICK_VERTICAL "Отклоните стик вверх или вниз"
#define RU_INPUT_STICK_HORIZONTAL "Отклоните стик влево или вправо"
#define RU_INPUT_BUTTON_OR_AXIS "Нажмите кнопку или сдвиньте ось"
#define RU_INPUT_PRESS_KEY "Нажмите клавишу"
#define RU_INPUT_MOVE_AXIS "Сдвиньте ось"
#define RU_INPUT_PRESS_BUTTON "Нажмите кнопку"
#define RU_INPUT_CANCEL_BACKSPACE "Отмена - ESC или Backspace"
#define RU_INPUT_CANCEL_GAMEPAD "Отмена - ESC или Back на геймпаде"
#define RU_INPUT_CANCEL_ESC "Отмена - ESC"
#define RU_INPUT_CANCEL_CUSTOM "Отмена - ESC или %s"
#define RU_INPUT_NO_GAMEPAD "Геймпад не выбран"
#define RU_INPUT_CLEAR_SQUARE "Выбор - назначить / Сброс - A или Квадрат"
#define RU_INPUT_CLEAR_KEY "Выбор - назначить / Сброс - клавиша A"
#define RU_INPUT_CLEAR_CUSTOM "Выбор - назначить / Сброс - A или %s"
#define RU_INPUT_MAP_STICK "ОТКЛОНИТЕ СТИК"
#define RU_INPUT_MAP_BUTTON "НАЖМИТЕ КЛАВИШУ ИЛИ КНОПКУ"
#define RU_INPUT_MAP_CANCEL "ESC ОТМЕНА"
#define RU_INPUT_HOLD "УДЕРЖИВАЙТЕ"
#define RU_INPUT_TO_CLEAR "ДЛЯ СБРОСА"

/* Меню, повторы, сохранения и обновления */
#define RU_FE_PLAY_RECORDING "ПРОСМОТР ЗАПИСИ"
#define RU_FE_EXIT "ВЫХОД"
#define RU_FE_QUIT_GAME "ВЫЙТИ ИЗ ИГРЫ"
#define RU_FE_CONTINUE "ПРОДОЛЖИТЬ"
#define RU_FE_WATCH_AGAIN "СМОТРЕТЬ СНОВА"
#define RU_FE_SAVE_REPLAY "СОХРАНИТЬ ПОВТОР"
#define RU_FE_REPLAY_SAVED "ПОВТОР СОХРАНЁН"
#define RU_FE_SAVE_FAILED "ОШИБКА ЗАПИСИ"
#define RU_FE_INSTALL_UPDATE "УСТАНОВИТЬ V%d И ПЕРЕЗАПУСТИТЬ ИГРУ"
#define RU_FE_UPDATE_CONSENT "ИСКАТЬ ОБНОВЛЕНИЯ ПРИ ЗАПУСКЕ"
#define RU_FE_INSTALLING "УСТАНОВКА ОБНОВЛЕНИЯ"
#define RU_FE_UPDATE_FAILED "СБОЙ ОБНОВЛЕНИЯ"
#define RU_FE_CHECKING "ПОИСК ОБНОВЛЕНИЙ"
#define RU_FE_OR "ИЛИ"
#define RU_FE_SELECT "ВЫБРАТЬ"
#define RU_FE_BACK "НАЗАД"
#define RU_FE_CONFIRM "ПОДТВЕРДИТЬ"
#define RU_FE_CANCEL "ОТМЕНА"
#define RU_FE_DELETE "УДАЛИТЬ"
#define RU_FE_OVERWRITE "ПЕРЕЗАПИСАТЬ"
#define RU_FE_NO "[НЕТ]"
#define RU_FE_YES "[ДА]"
#define RU_FE_GAME_LOADED "Игра загружена"
#define RU_FE_GAME_SAVED "Игра сохранена"
#define RU_FE_GAME_MISSING "Нет сохранённой игры"
#define RU_FE_CARD_ERROR "Ошибка карты памяти"
#define RU_FE_OVERWRITE_GAME "Перезаписать игру?"
#define RU_FE_CHALLENGE "ИСПЫТАНИЕ"
#define RU_FE_DELETE_RECORDING "Удалить запись?"
#define RU_FE_NO_RECORDINGS "Нет сохранённых записей"
#define RU_FE_INVALID_RECORDING "Неверная запись"
#define RU_FE_RECORDING_LIST_ERROR "Не удалось показать все записи"
#define RU_FE_RECORDING_DELETED "Запись удалена"
#define RU_FE_RECORDING_DELETE_ERROR "Не удалось удалить запись"
#define RU_FE_LOAD_TRIAL "ЗАГРУЗКА ЗАЕЗДА"
#define RU_FE_DELETE_TRIAL "Удалить все копии заезда?"
#define RU_FE_NO_TRIALS "Нет сохранённых заездов"
#define RU_FE_INVALID_TRIAL "Неверный файл заезда"
#define RU_FE_INVALID_GHOST "Неверная запись призрака"
#define RU_FE_TRIAL_DELETED "Заезд удалён"
#define RU_FE_TRIAL_DELETE_ERROR "Не удалось удалить все копии"
#define RU_FE_TRIAL_SAVE_ERROR "Не удалось сохранить файл заезда"
#define RU_FE_TRIAL_FILE_ONLY "Файл сохранён / карта недоступна"
#define RU_FE_TRIAL_SAVED "Заезд сохранён"

#endif
