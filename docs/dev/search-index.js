window.FORMA_SEARCH_INDEX = [
  {
    "title": "forma_box_direction_is_set",
    "text": "forma_box_direction_is_set static inline ⓘ bool forma_box_direction_is_set(FormaBoxDirectionValue direction); Что делает Проверяет, указано ли направление Box явно. Что передать direction — Значение направления Box. Что вернёт true , если значение было задано явно; иначе false . Технические подробности Проверка Функция читает только поле set и не проверяет само значение.",
    "kind": "API",
    "url": "api-containers.html#forma_box_direction_is_set"
  },
  {
    "title": "forma_box_direction",
    "text": "forma_box_direction static inline ⓘ FormaBoxDirectionValue forma_box_direction(FormaBoxDirection value); Что делает Подготавливает направление для поля direction в настройках Box. Что передать value — Направление размещения дочерних элементов. Что вернёт Значение FormaBoxDirectionValue , готовое для поля direction . Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-containers.html#forma_box_direction"
  },
  {
    "title": "forma_box_justify_is_set",
    "text": "forma_box_justify_is_set static inline ⓘ bool forma_box_justify_is_set(FormaBoxJustifyValue justify); Что делает Сообщает, задано ли значение justify (поле set обёртки FormaBoxJustifyValue ). Что передать justify — Проверяемая обёртка. Что вернёт true , если обёртка построена конструктором forma_box_justify ; false для нулевой структуры («не задано»). Технические подробности Проверка Функция читает только поле set и не проверяет само значение.",
    "kind": "API",
    "url": "api-containers.html#forma_box_justify_is_set"
  },
  {
    "title": "forma_box_justify",
    "text": "forma_box_justify static inline ⓘ FormaBoxJustifyValue forma_box_justify(FormaBoxJustify value); Что делает Подготавливает режим распределения свободного места для поля justify в настройках Box. Что передать value — Режим из FormaBoxJustify . Что вернёт Значение FormaBoxJustifyValue , готовое для поля justify . Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет. Смысл Действует вдоль главной оси и виден только когда содержимое меньше области; по умолчанию START — историческое поведение. Подробности — в руководстве по компоновке .",
    "kind": "API",
    "url": "api-containers.html#forma_box_justify"
  },
  {
    "title": "forma_box_create",
    "text": "forma_box_create FORMA_API ⓘ FormaWidget *forma_box_create(FormaWindow *window, const FormaBoxConfig *config); Что делает Создаёт контейнер Box с указанными настройками. Его можно назначить root Window или присоединить к уже присоединённому контейнеру. Что передать window — Окно, для которого создаётся объект. config — Начальные настройки контейнера Box; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Box принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL.",
    "kind": "API",
    "url": "api-containers.html#forma_box_create"
  },
  {
    "title": "forma_box_set",
    "text": "forma_box_set FORMA_API ⓘ bool forma_box_set(FormaWidget *widget, const FormaBoxConfig *config); Что делает Меняет настройки Box, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданный контейнер Box. config — Настройки контейнера Box, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет.",
    "kind": "API",
    "url": "api-containers.html#forma_box_set"
  },
  {
    "title": "forma_box_get",
    "text": "forma_box_get FORMA_API ⓘ bool forma_box_get(const FormaWidget *widget, FormaBoxConfig *config); Что делает Записывает текущие настройки Box в переданную структуру. Что передать widget — Ранее созданный контейнер Box. config — Структура, куда будут записаны настройки контейнера Box; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-containers.html#forma_box_get"
  },
  {
    "title": "forma_float_create",
    "text": "forma_float_create FORMA_API ⓘ FormaWidget *forma_float_create(FormaWindow *window, const FormaFloatConfig *config); Что делает Создаёт контейнер Float с указанными настройками. Его можно назначить root Window или присоединить к уже присоединённому контейнеру. Что передать window — Окно, для которого создаётся объект. config — Начальные настройки контейнера Float; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Float принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL.",
    "kind": "API",
    "url": "api-containers.html#forma_float_create"
  },
  {
    "title": "forma_float_set",
    "text": "forma_float_set FORMA_API ⓘ bool forma_float_set(FormaWidget *widget, const FormaFloatConfig *config); Что делает Меняет настройки Float, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданный контейнер Float. config — Настройки контейнера Float, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет.",
    "kind": "API",
    "url": "api-containers.html#forma_float_set"
  },
  {
    "title": "forma_float_get",
    "text": "forma_float_get FORMA_API ⓘ bool forma_float_get(const FormaWidget *widget, FormaFloatConfig *config); Что делает Записывает текущие настройки Float в переданную структуру. Что передать widget — Ранее созданный контейнер Float. config — Структура, куда будут записаны настройки контейнера Float; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-containers.html#forma_float_get"
  },
  {
    "title": "forma_effect_gauss_backdrop",
    "text": "forma_effect_gauss_backdrop static inline ⓘ FormaEffect forma_effect_gauss_backdrop(FormaMetric radius); Что делает Собирает единственный поддерживаемый эффект — гауссово размытие области, уже нарисованной под виджетом. Ничего не проверяет и не выделяет память: валидность радиуса проверяет виджет при create / set . Что передать radius — FormaMetric в логических GUI-пикселях: заданный, конечный, от 0 до 64 . Радиус 0 допустим и означает «не размывать». Что вернёт Значение FormaEffect с type == FORMA_EFFECT_GAUSS_BACKDROP ; обернуть его в список нужно макросом forma_effects(...) . Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет. Хранение Виджет копирует только разобранные значения: признак эффекта и радиус. Собственного массива эффектов у виджета нет, потому что набор ограничен одним Gaussian. Действие Во время отрисовки виджет добавляет в очередь кадра метку с своими границами и радиусом; backend размывает захваченную область кадра и пишет результат обратно в границы виджета с учётом clipping. Нулевые или отрицательные границы, а также неудачная аллокация метки — эффект молча пропускается, кадр не портится.",
    "kind": "API",
    "url": "api-containers.html#forma_effect_gauss_backdrop"
  },
  {
    "title": "forma_effects_clear",
    "text": "forma_effects_clear static inline ⓘ FormaEffects forma_effects_clear(void); Что делает Явно удаляет все эффекты виджета. Нужен именно он, а не нулевая структура: (FormaEffects){0} имеет set == false и при set() означает «не менять», поэтому текущий Gaussian остался бы на месте. Что передать Ничего. Что вернёт FormaEffects с set == true , items == NULL и count == 0 — корректный «список пуст». Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет. Проверка Пара set == true , count == 0 проходит валидацию и обнуляет сохранённый радиус; следующий кадр метку уже не ставит. Прочие поля Остальные поля конфигурации вызов не трогает: в FormaXConfig занулены все кроме effects , а set() применяет только поля с set == true .",
    "kind": "API",
    "url": "api-containers.html#forma_effects_clear"
  },
  {
    "title": "Контейнеры и эффекты",
    "text": "Контейнеры и эффекты",
    "kind": "Раздел",
    "url": "api-containers.html#api-containers-title"
  },
  {
    "title": "forma_box.h",
    "text": "forma_box.h",
    "kind": "Раздел",
    "url": "api-containers.html#header-forma_box"
  },
  {
    "title": "forma_float.h",
    "text": "forma_float.h",
    "kind": "Раздел",
    "url": "api-containers.html#header-forma_float"
  },
  {
    "title": "forma_effect.h",
    "text": "forma_effect.h",
    "kind": "Раздел",
    "url": "api-containers.html#header-forma_effect"
  },
  {
    "title": "forma_label_create",
    "text": "forma_label_create FORMA_API ⓘ FormaWidget *forma_label_create(FormaWindow *window, const FormaLabelConfig *config); Что делает Создаёт надпись Label с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки надписи Label; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Label принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL. Переполнение Из FormaTextOverflow принимаются только UNSET, CLIP и ELLIPSIS: с WRAP или VISIBLE функция вернёт NULL . Текст Строка копируется виджетом, поэтому исходный массив можно освобождать сразу. text == NULL допустим и даёт пустую надпись.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_label_create"
  },
  {
    "title": "forma_label_set",
    "text": "forma_label_set FORMA_API ⓘ bool forma_label_set(FormaWidget *widget, const FormaLabelConfig *config); Что делает Меняет настройки Label, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданная надпись Label. config — Настройки надписи Label, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет. Переполнение WRAP допустим и включает построчный перенос по словам; недопустим только VISIBLE : set() с ним вернёт false и ничего не изменит. Строка text == NULL означает «не менять текст», а не «очистить». Снять цвет текста можно только forma_label_clear_text_color .",
    "kind": "API",
    "url": "api-controls-basic.html#forma_label_set"
  },
  {
    "title": "forma_label_get",
    "text": "forma_label_get FORMA_API ⓘ bool forma_label_get(const FormaWidget *widget, FormaLabelConfig *config); Что делает Записывает текущие настройки Label в переданную структуру. Что передать widget — Ранее созданная надпись Label. config — Структура, куда будут записаны настройки надписи Label; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатели на строки в результате принадлежат виджету. Не освобождайте их и не храните после следующего изменения или удаления виджета.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_label_get"
  },
  {
    "title": "forma_label_clear_text_color",
    "text": "forma_label_clear_text_color FORMA_API ⓘ bool forma_label_clear_text_color(FormaWidget *widget); Что делает Убирает явно заданный цвет текста, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданная надпись Label. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_label_clear_text_color"
  },
  {
    "title": "forma_button_create",
    "text": "forma_button_create FORMA_API ⓘ FormaWidget *forma_button_create(FormaWindow *window, const FormaButtonConfig *config); Что делает Создаёт кнопку Button с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки кнопки Button; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Button принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL. Переполнение Как у Label: принимаются только UNSET, CLIP и ELLIPSIS, WRAP и VISIBLE дают NULL . Обработчик Поля on_click и userdata читаются только здесь; позже их меняет forma_button_set_on_click .",
    "kind": "API",
    "url": "api-controls-basic.html#forma_button_create"
  },
  {
    "title": "forma_button_set",
    "text": "forma_button_set FORMA_API ⓘ bool forma_button_set(FormaWidget *widget, const FormaButtonConfig *config); Что делает Меняет настройки Button, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданная кнопка Button. config — Настройки кнопки Button, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет. Переполнение WRAP и VISIBLE недопустимы и отклоняются проверкой конфигурации. Состояния Поля hover и active используются только когда заданы явно; иначе берётся обычный фон и цвет текста. Невостребованные overrides снимаются функциями forma_button_clear_* .",
    "kind": "API",
    "url": "api-controls-basic.html#forma_button_set"
  },
  {
    "title": "forma_button_get",
    "text": "forma_button_get FORMA_API ⓘ bool forma_button_get(const FormaWidget *widget, FormaButtonConfig *config); Что делает Записывает текущие настройки Button в переданную структуру. Что передать widget — Ранее созданная кнопка Button. config — Структура, куда будут записаны настройки кнопки Button; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатели на строки в результате принадлежат виджету. Не освобождайте их и не храните после следующего изменения или удаления виджета.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_button_get"
  },
  {
    "title": "forma_button_clear_text_color",
    "text": "forma_button_clear_text_color FORMA_API ⓘ bool forma_button_clear_text_color(FormaWidget *widget); Что делает Убирает явно заданный цвет текста, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданная кнопка Button. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_button_clear_text_color"
  },
  {
    "title": "forma_button_clear_hover_background",
    "text": "forma_button_clear_hover_background FORMA_API ⓘ bool forma_button_clear_hover_background(FormaWidget *widget); Что делает Убирает явно заданный фон при наведении, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданная кнопка Button. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_button_clear_hover_background"
  },
  {
    "title": "forma_button_clear_active_background",
    "text": "forma_button_clear_active_background FORMA_API ⓘ bool forma_button_clear_active_background(FormaWidget *widget); Что делает Убирает явно заданный фон при нажатии, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданная кнопка Button. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_button_clear_active_background"
  },
  {
    "title": "forma_button_clear_hover_text_color",
    "text": "forma_button_clear_hover_text_color FORMA_API ⓘ bool forma_button_clear_hover_text_color(FormaWidget *widget); Что делает Убирает явно заданный цвет текста при наведении, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданная кнопка Button. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_button_clear_hover_text_color"
  },
  {
    "title": "forma_button_clear_active_text_color",
    "text": "forma_button_clear_active_text_color FORMA_API ⓘ bool forma_button_clear_active_text_color(FormaWidget *widget); Что делает Убирает явно заданный цвет текста при нажатии, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданная кнопка Button. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_button_clear_active_text_color"
  },
  {
    "title": "forma_button_set_on_click",
    "text": "forma_button_set_on_click FORMA_API ⓘ bool forma_button_set_on_click(FormaWidget *widget, FormaButtonClickFn on_click, void *userdata); Что делает Назначает кнопке обработчик нажатия. Передача NULL отключает обработчик. Что передать widget — Ранее созданная кнопка Button. on_click — Функция-обработчик или NULL , чтобы удалить ранее назначенный обработчик. userdata — Необязательный указатель, который будет передан обработчику без изменений. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатель на обработчик и userdata не копируются. Приложение должно сохранять их действительными до замены обработчика или удаления виджета. Повторный вход Обработчик выполняется внутри кадра. Для удаления добавленного виджета используйте forma_widget_delete.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_button_set_on_click"
  },
  {
    "title": "forma_checkbox_create",
    "text": "forma_checkbox_create FORMA_API ⓘ FormaWidget *forma_checkbox_create(FormaWindow *window, const FormaCheckboxConfig *config); Что делает Создаёт флажок Checkbox с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки флажка Checkbox; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Checkbox принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_checkbox_create"
  },
  {
    "title": "forma_checkbox_set",
    "text": "forma_checkbox_set FORMA_API ⓘ bool forma_checkbox_set(FormaWidget *widget, const FormaCheckboxConfig *config); Что делает Меняет настройки Checkbox, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданный флажок Checkbox. config — Настройки флажка Checkbox, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_checkbox_set"
  },
  {
    "title": "forma_checkbox_get",
    "text": "forma_checkbox_get FORMA_API ⓘ bool forma_checkbox_get(const FormaWidget *widget, FormaCheckboxConfig *config); Что делает Записывает текущие настройки Checkbox в переданную структуру. Что передать widget — Ранее созданный флажок Checkbox. config — Структура, куда будут записаны настройки флажка Checkbox; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_checkbox_get"
  },
  {
    "title": "forma_checkbox_set_on_change",
    "text": "forma_checkbox_set_on_change FORMA_API ⓘ bool forma_checkbox_set_on_change(FormaWidget *widget, FormaCheckboxChangeFn callback, void *userdata); Что делает Назначает обработчик изменения состояния флажка. Передача NULL отключает обработчик. Что передать widget — Ранее созданный флажок Checkbox. callback — Функция-обработчик или NULL , чтобы удалить ранее назначенный обработчик. userdata — Необязательный указатель, который будет передан обработчику без изменений. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатель на обработчик и userdata не копируются. Приложение должно сохранять их действительными до замены обработчика или удаления виджета. Повторный вход Обработчик выполняется внутри кадра. Для удаления добавленного виджета используйте forma_widget_delete.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_checkbox_set_on_change"
  },
  {
    "title": "forma_switch_create",
    "text": "forma_switch_create FORMA_API ⓘ FormaWidget *forma_switch_create(FormaWindow *window, const FormaSwitchConfig *config); Что делает Создаёт переключатель Switch с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки переключателя Switch; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Switch принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_switch_create"
  },
  {
    "title": "forma_switch_set",
    "text": "forma_switch_set FORMA_API ⓘ bool forma_switch_set(FormaWidget *widget, const FormaSwitchConfig *config); Что делает Меняет настройки Switch, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданный переключатель Switch. config — Настройки переключателя Switch, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_switch_set"
  },
  {
    "title": "forma_switch_get",
    "text": "forma_switch_get FORMA_API ⓘ bool forma_switch_get(const FormaWidget *widget, FormaSwitchConfig *config); Что делает Записывает текущие настройки Switch в переданную структуру. Что передать widget — Ранее созданный переключатель Switch. config — Структура, куда будут записаны настройки переключателя Switch; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_switch_get"
  },
  {
    "title": "forma_switch_set_on_change",
    "text": "forma_switch_set_on_change FORMA_API ⓘ bool forma_switch_set_on_change(FormaWidget *widget, FormaSwitchChangeFn callback, void *userdata); Что делает Назначает обработчик изменения состояния переключателя. Передача NULL отключает обработчик. Что передать widget — Ранее созданный переключатель Switch. callback — Функция-обработчик или NULL , чтобы удалить ранее назначенный обработчик. userdata — Необязательный указатель, который будет передан обработчику без изменений. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатель на обработчик и userdata не копируются. Приложение должно сохранять их действительными до замены обработчика или удаления виджета. Повторный вход Обработчик выполняется внутри кадра. Для удаления добавленного виджета используйте forma_widget_delete.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_switch_set_on_change"
  },
  {
    "title": "forma_progress_create",
    "text": "forma_progress_create FORMA_API ⓘ FormaWidget *forma_progress_create(FormaWindow *window, const FormaProgressConfig *config); Что делает Создаёт индикатор выполнения Progress с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки индикатора Progress; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Progress принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL. Диапазон Конечные значения, max > min ; value вне диапазона ограничивается им, а не отбрасывается.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_progress_create"
  },
  {
    "title": "forma_progress_set",
    "text": "forma_progress_set FORMA_API ⓘ bool forma_progress_set(FormaWidget *widget, const FormaProgressConfig *config); Что делает Меняет настройки Progress, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданный индикатор Progress. config — Настройки индикатора Progress, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_progress_set"
  },
  {
    "title": "forma_progress_get",
    "text": "forma_progress_get FORMA_API ⓘ bool forma_progress_get(const FormaWidget *widget, FormaProgressConfig *config); Что делает Записывает текущие настройки Progress в переданную структуру. Что передать widget — Ранее созданный индикатор Progress. config — Структура, куда будут записаны настройки индикатора Progress; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_progress_get"
  },
  {
    "title": "forma_separator_create",
    "text": "forma_separator_create FORMA_API ⓘ FormaWidget *forma_separator_create(FormaWindow *window, const FormaSeparatorConfig *config); Что делает Создаёт разделитель Separator с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки разделителя Separator; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Separator принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_separator_create"
  },
  {
    "title": "forma_separator_set",
    "text": "forma_separator_set FORMA_API ⓘ bool forma_separator_set(FormaWidget *widget, const FormaSeparatorConfig *config); Что делает Меняет настройки Separator, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданный разделитель Separator. config — Настройки разделителя Separator, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_separator_set"
  },
  {
    "title": "forma_separator_get",
    "text": "forma_separator_get FORMA_API ⓘ bool forma_separator_get(const FormaWidget *widget, FormaSeparatorConfig *config); Что делает Записывает текущие настройки Separator в переданную структуру. Что передать widget — Ранее созданный разделитель Separator. config — Структура, куда будут записаны настройки разделителя Separator; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-controls-basic.html#forma_separator_get"
  },
  {
    "title": "Базовые контролы",
    "text": "Базовые контролы",
    "kind": "Раздел",
    "url": "api-controls-basic.html#api-controls-basic-title"
  },
  {
    "title": "forma_label.h",
    "text": "forma_label.h",
    "kind": "Раздел",
    "url": "api-controls-basic.html#header-forma_label"
  },
  {
    "title": "forma_button.h",
    "text": "forma_button.h",
    "kind": "Раздел",
    "url": "api-controls-basic.html#header-forma_button"
  },
  {
    "title": "forma_checkbox.h",
    "text": "forma_checkbox.h",
    "kind": "Раздел",
    "url": "api-controls-basic.html#header-forma_checkbox"
  },
  {
    "title": "forma_switch.h",
    "text": "forma_switch.h",
    "kind": "Раздел",
    "url": "api-controls-basic.html#header-forma_switch"
  },
  {
    "title": "forma_progress.h",
    "text": "forma_progress.h",
    "kind": "Раздел",
    "url": "api-controls-basic.html#header-forma_progress"
  },
  {
    "title": "forma_separator.h",
    "text": "forma_separator.h",
    "kind": "Раздел",
    "url": "api-controls-basic.html#header-forma_separator"
  },
  {
    "title": "forma_input_create",
    "text": "forma_input_create FORMA_API ⓘ FormaWidget *forma_input_create( FormaWindow *window, const FormaInputConfig *config ); Что делает Создаёт поле ввода Input с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки поля Input; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Input принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL. Фильтр UNSET трактуется как TEXT; набор пропускаемых символов описан в FormaInputFilter . Длина max_length == 0 при create означает по умолчанию 1024; верхняя граница — INT_MAX - 1 , и текущий text обязан в неё помещаться. Обработчики on_change , on_submit и userdata читаются только здесь.",
    "kind": "API",
    "url": "api-controls-input.html#forma_input_create"
  },
  {
    "title": "forma_input_set",
    "text": "forma_input_set FORMA_API ⓘ bool forma_input_set( FormaWidget *widget, const FormaInputConfig *config ); Что делает Меняет настройки Input, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданное поле Input. config — Настройки поля Input, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет. Длина max_length == 0 — «не менять». Уменьшение лимита ниже уже набранной длины отклоняется. Фильтр UNSET сохраняет прежний фильтр; смена фильтра не перефильтровывает уже набранный текст. Снимок forma_input_get не возвращает обработчики: поля on_change , on_submit и userdata в снимке нулевые.",
    "kind": "API",
    "url": "api-controls-input.html#forma_input_set"
  },
  {
    "title": "forma_input_get",
    "text": "forma_input_get FORMA_API ⓘ bool forma_input_get( const FormaWidget *widget, FormaInputConfig *config ); Что делает Записывает текущие настройки Input в переданную структуру. Что передать widget — Ранее созданное поле Input. config — Структура, куда будут записаны настройки поля Input; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатели на строки в результате принадлежат виджету. Не освобождайте их и не храните после следующего изменения или удаления виджета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_input_get"
  },
  {
    "title": "forma_input_set_on_change",
    "text": "forma_input_set_on_change FORMA_API ⓘ bool forma_input_set_on_change( FormaWidget *widget, FormaInputChangeFn callback, void *userdata ); Что делает Назначает обработчик, вызываемый после изменения текста. Передача NULL отключает обработчик. Что передать widget — Ранее созданное поле Input. callback — Функция-обработчик или NULL , чтобы удалить ранее назначенный обработчик. userdata — Необязательный указатель, который будет передан обработчику без изменений. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатель на обработчик и userdata не копируются. Приложение должно сохранять их действительными до замены обработчика или удаления виджета. Повторный вход Обработчик выполняется внутри кадра. Для удаления добавленного виджета используйте forma_widget_delete.",
    "kind": "API",
    "url": "api-controls-input.html#forma_input_set_on_change"
  },
  {
    "title": "forma_input_set_on_submit",
    "text": "forma_input_set_on_submit FORMA_API ⓘ bool forma_input_set_on_submit( FormaWidget *widget, FormaInputSubmitFn callback, void *userdata ); Что делает Назначает обработчик подтверждения ввода. Передача NULL отключает обработчик. Что передать widget — Ранее созданное поле Input. callback — Функция-обработчик или NULL , чтобы удалить ранее назначенный обработчик. userdata — Необязательный указатель, который будет передан обработчику без изменений. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатель на обработчик и userdata не копируются. Приложение должно сохранять их действительными до замены обработчика или удаления виджета. Повторный вход Обработчик выполняется внутри кадра. Для удаления добавленного виджета используйте forma_widget_delete.",
    "kind": "API",
    "url": "api-controls-input.html#forma_input_set_on_submit"
  },
  {
    "title": "forma_slider_create",
    "text": "forma_slider_create FORMA_API ⓘ FormaWidget *forma_slider_create(FormaWindow *window, const FormaSliderConfig *config); Что делает Создаёт ползунок Slider с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки ползунка Slider; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Slider принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL. Диапазон Нужны конечные значения, max > min и step > 0 ; value ограничивается диапазоном и округляется до сетки шага. Значения по умолчанию: 0, 1, 0, 0.01. thumb thumb_width и thumb_height строго положительны, остальные метрики — ≥ 0.",
    "kind": "API",
    "url": "api-controls-input.html#forma_slider_create"
  },
  {
    "title": "forma_slider_set",
    "text": "forma_slider_set FORMA_API ⓘ bool forma_slider_set(FormaWidget *widget, const FormaSliderConfig *config); Что делает Меняет настройки Slider, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданный ползунок Slider. config — Настройки ползунка Slider, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет. Норма Проверяется итоговое состояние целиком: несовместимые min/max/step отклоняются, а успешно принятый value после применения диапазона и шага может отличаться от переданного.",
    "kind": "API",
    "url": "api-controls-input.html#forma_slider_set"
  },
  {
    "title": "forma_slider_get",
    "text": "forma_slider_get FORMA_API ⓘ bool forma_slider_get(const FormaWidget *widget, FormaSliderConfig *config); Что делает Записывает текущие настройки Slider в переданную структуру. Что передать widget — Ранее созданный ползунок Slider. config — Структура, куда будут записаны настройки ползунка Slider; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-controls-input.html#forma_slider_get"
  },
  {
    "title": "forma_slider_set_on_change",
    "text": "forma_slider_set_on_change FORMA_API ⓘ bool forma_slider_set_on_change(FormaWidget *widget, FormaSliderChangeFn callback, void *userdata); Что делает Назначает обработчик изменения положения ползунка. Передача NULL отключает обработчик. Что передать widget — Ранее созданный ползунок Slider. callback — Функция-обработчик или NULL , чтобы удалить ранее назначенный обработчик. userdata — Необязательный указатель, который будет передан обработчику без изменений. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатель на обработчик и userdata не копируются. Приложение должно сохранять их действительными до замены обработчика или удаления виджета. Повторный вход Обработчик выполняется внутри кадра. Для удаления добавленного виджета используйте forma_widget_delete.",
    "kind": "API",
    "url": "api-controls-input.html#forma_slider_set_on_change"
  },
  {
    "title": "forma_spinner_values",
    "text": "forma_spinner_values static inline ⓘ FormaSpinnerValues forma_spinner_values(const char *const *items, size_t count); Что делает Подготавливает массив строк для списка Spinner. Что передать items — Массив указателей на строки с вариантами списка. count — Количество элементов в массиве items . Что вернёт Структуру FormaSpinnerValues со ссылкой на массив и числом элементов. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет. Время жизни Вспомогательная функция не копирует массив. Spinner копирует массив и строки при успешном create/set.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_values"
  },
  {
    "title": "forma_spinner_values_empty",
    "text": "forma_spinner_values_empty static inline ⓘ FormaSpinnerValues forma_spinner_values_empty(void); Что делает Явно заменяет варианты Spinner пустым списком. Что передать Нет. Что вернёт Значение FormaSpinnerValues с нулевым числом элементов и признаком явного задания. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_values_empty"
  },
  {
    "title": "forma_spinner_selection",
    "text": "forma_spinner_selection static inline ⓘ FormaSpinnerSelection forma_spinner_selection(size_t index); Что делает Указывает выбранный пункт Spinner по номеру, начиная с нуля. Что передать index — Номер выбираемого пункта, начиная с нуля. Что вернёт Значение FormaSpinnerSelection с указанным индексом и признаком выбора. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_selection"
  },
  {
    "title": "forma_spinner_no_selection",
    "text": "forma_spinner_no_selection static inline ⓘ FormaSpinnerSelection forma_spinner_no_selection(void); Что делает Снимает выбор со всех пунктов Spinner. Что передать Нет. Что вернёт Значение FormaSpinnerSelection , обозначающее отсутствие выбранного пункта. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_no_selection"
  },
  {
    "title": "forma_spinner_create",
    "text": "forma_spinner_create FORMA_API ⓘ FormaWidget *forma_spinner_create(FormaWindow *window, const FormaSpinnerConfig *config); Что делает Создаёт выпадающий список Spinner с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки списка Spinner; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Spinner принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL. Значения Строки копируются, массив items после вызова не нужен. Пара items / count обязана быть согласована — см. FormaSpinnerValues . Выбор selected проверяется по количеству значений; forma_spinner_no_selection() легален. Метрики indicator_size и item_height строго больше нуля, остальные — ≥ 0.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_create"
  },
  {
    "title": "forma_spinner_set",
    "text": "forma_spinner_set FORMA_API ⓘ bool forma_spinner_set(FormaWidget *widget, const FormaSpinnerConfig *config); Что делает Меняет настройки Spinner, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданный список Spinner. config — Настройки списка Spinner, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет. Последствие для выбора Если конфигурация задаёт values , выбор сбрасывается в «ничего не выбрано», даже когда поле selected не задано. Чтобы сохранить выбор, передайте его этим же вызовом — индекс проверится по новому количеству. Значения Строки копируются, прежний массив внутри виджета освобождается.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_set"
  },
  {
    "title": "forma_spinner_get",
    "text": "forma_spinner_get FORMA_API ⓘ bool forma_spinner_get(const FormaWidget *widget, FormaSpinnerConfig *config); Что делает Записывает текущие настройки Spinner в переданную структуру. Что передать widget — Ранее созданный список Spinner. config — Структура, куда будут записаны настройки списка Spinner; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатели на строки в результате принадлежат виджету. Не освобождайте их и не храните после следующего изменения или удаления виджета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_get"
  },
  {
    "title": "forma_spinner_clear_placeholder_color",
    "text": "forma_spinner_clear_placeholder_color FORMA_API ⓘ bool forma_spinner_clear_placeholder_color(FormaWidget *widget); Что делает Убирает явно заданный цвет подсказки, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_placeholder_color"
  },
  {
    "title": "forma_spinner_clear_hover_background",
    "text": "forma_spinner_clear_hover_background FORMA_API ⓘ bool forma_spinner_clear_hover_background(FormaWidget *widget); Что делает Убирает явно заданный фон при наведении, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_hover_background"
  },
  {
    "title": "forma_spinner_clear_active_background",
    "text": "forma_spinner_clear_active_background FORMA_API ⓘ bool forma_spinner_clear_active_background(FormaWidget *widget); Что делает Убирает явно заданный фон при нажатии, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_active_background"
  },
  {
    "title": "forma_spinner_clear_open_background",
    "text": "forma_spinner_clear_open_background FORMA_API ⓘ bool forma_spinner_clear_open_background(FormaWidget *widget); Что делает Убирает явно заданный фон открытого Spinner, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_open_background"
  },
  {
    "title": "forma_spinner_clear_popup_background",
    "text": "forma_spinner_clear_popup_background FORMA_API ⓘ bool forma_spinner_clear_popup_background(FormaWidget *widget); Что делает Убирает явно заданный фон раскрывающегося списка, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_popup_background"
  },
  {
    "title": "forma_spinner_clear_item_hover_background",
    "text": "forma_spinner_clear_item_hover_background FORMA_API ⓘ bool forma_spinner_clear_item_hover_background(FormaWidget *widget); Что делает Убирает явно заданный фон пункта при наведении, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_item_hover_background"
  },
  {
    "title": "forma_spinner_clear_item_active_background",
    "text": "forma_spinner_clear_item_active_background FORMA_API ⓘ bool forma_spinner_clear_item_active_background(FormaWidget *widget); Что делает Убирает явно заданный фон нажатого пункта, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_item_active_background"
  },
  {
    "title": "forma_spinner_clear_selected_item_background",
    "text": "forma_spinner_clear_selected_item_background FORMA_API ⓘ bool forma_spinner_clear_selected_item_background(FormaWidget *widget); Что делает Убирает явно заданный фон выбранного пункта, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_selected_item_background"
  },
  {
    "title": "forma_spinner_clear_item_hover_text_color",
    "text": "forma_spinner_clear_item_hover_text_color FORMA_API ⓘ bool forma_spinner_clear_item_hover_text_color(FormaWidget *widget); Что делает Убирает явно заданный цвет текста пункта при наведении, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_item_hover_text_color"
  },
  {
    "title": "forma_spinner_clear_selected_item_text_color",
    "text": "forma_spinner_clear_selected_item_text_color FORMA_API ⓘ bool forma_spinner_clear_selected_item_text_color(FormaWidget *widget); Что делает Убирает явно заданный цвет текста выбранного пункта, чтобы снова использовать обычное оформление. Что передать widget — Ранее созданный список Spinner. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_clear_selected_item_text_color"
  },
  {
    "title": "forma_spinner_set_on_select",
    "text": "forma_spinner_set_on_select FORMA_API ⓘ bool forma_spinner_set_on_select(FormaWidget *widget, FormaSpinnerSelectFn on_select, void *userdata); Что делает Назначает обработчик выбора пункта списка. Передача NULL отключает обработчик. Что передать widget — Ранее созданный список Spinner. on_select — Функция-обработчик или NULL , чтобы удалить ранее назначенный обработчик. userdata — Необязательный указатель, который будет передан обработчику без изменений. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Время жизни Указатель на обработчик и userdata не копируются. Приложение должно сохранять их действительными до замены обработчика или удаления виджета. Повторный вход Обработчик выполняется внутри кадра. Для удаления добавленного виджета используйте forma_widget_delete.",
    "kind": "API",
    "url": "api-controls-input.html#forma_spinner_set_on_select"
  },
  {
    "title": "Ввод и значения",
    "text": "Ввод и значения",
    "kind": "Раздел",
    "url": "api-controls-input.html#api-controls-input-title"
  },
  {
    "title": "forma_input.h",
    "text": "forma_input.h",
    "kind": "Раздел",
    "url": "api-controls-input.html#header-forma_input"
  },
  {
    "title": "forma_slider.h",
    "text": "forma_slider.h",
    "kind": "Раздел",
    "url": "api-controls-input.html#header-forma_slider"
  },
  {
    "title": "forma_spinner.h",
    "text": "forma_spinner.h",
    "kind": "Раздел",
    "url": "api-controls-input.html#header-forma_spinner"
  },
  {
    "title": "forma_ui_build",
    "text": "forma_ui_build FORMA_API ⓘ FormaUIResult forma_ui_build(FormaWindow *window, const FormaUINode *root); Что делает Собирает интерфейс окна из декларативных дескрипторов FormaUINode (макросы FUI_* ): материализует поддерево через обычные конструкторы виджетов и устанавливает его корнем через forma_window_set_root . Прежний корень окна заменяется в момент установки; повторный вызов rebuild'ит интерфейс. Что передать window — Окно, корень которого устанавливается. root — Дескриптор корневого узла: только BOX или FLOAT , иначе FORMA_UI_ERR_ROOT_KIND . Что вернёт FormaUIResult : при успехе root указывает на построенный виджет; при отказе — диагностика первого отказа ( kind / depth / child_index ), поддерево удалено целиком, заполненные .out очищены. Технические подробности Порядок материализации Узел: создание виджета, установка корня, свойства узла (pos/weight/font/font_size/tooltip/draggable/meta_titlebar_self), подписки .events , заполнение .out , затем дети рекурсивно. Компонент-функции вызываются в точке соответствующего узла и достраивают содержимое сами. Отказ и старое дерево При видимой неудаче старое дерево уже заменено — сохраняйте его самостоятельно, если потеря недопустима (например, стройте в отдельное окно и переносите императивно). Все заполненные по ходу .out очищаются в NULL. Во время кадра Вызов из callback отклоняется с FORMA_UI_ERR_ROOT_INSTALL : установка корня в середине dispatch запрещена, как и forma_window_set_root . Глубина Дерево глубже 64 узлов отклоняется ( FORMA_UI_ERR_DEPTH ) с откатом построенного. См. также: forma_ui_add , forma_ui_popup , руководство по декларативному UI .",
    "kind": "API",
    "url": "api-declarative.html#forma_ui_build"
  },
  {
    "title": "forma_ui_add",
    "text": "forma_ui_add FORMA_API ⓘ FormaUIResult forma_ui_add(FormaWidget *parent, const FormaUINode *node); Что делает Материализует декларативное поддерево под произвольного живого parent в дереве окна — контейнер Box / Float , корень содержимого popup и т.п. Декларативный аналог forma_widget_add для целого поддерева: построенное — обычные виджеты. Что передать parent — Живой контейнер дерева окна, принимающий детей. node — Дескриптор корневого узла поддерева (любой FUI_* -макрос). Что вернёт FormaUIResult : при успехе root — корень добавленного поддерева (для component-узла NULL); при отказе — диагностика первого отказа, созданное этим вызовом поддерево удалено, более раннее содержимое parent не тронуто, .out очищены. Технические подробности Откат Неудача в глубине (ошибка свойства, конструктора, подписки или превышение глубины) удаляет всё поддерево этого вызова: ни частично прикреплённых виджетов, ни висячих подписок, ни заполненных .out не остаётся. Во время кадра Паритет с forma_widget_add : во время кадра разрешён add под staged-поддерево (композиция произвольной глубины), add под активный родитель отклоняется с FORMA_UI_ERR_ADD ; исключение — fill-колбэк Recycler. Root-install ( forma_ui_build / forma_ui_set_root ) в кадре отклоняется независимо от parent. Паттерн для интерфейсов: callback выставляет флаг, добавление выполняется между кадрами. Смешение слоёв Поддерево добавляется последним ребёнком parent; родительский порядок и существующие дети не меняются. Дальнейшее управление — любые императивные setters. См. также: forma_ui_build , forma_widget_add , динамические изменения .",
    "kind": "API",
    "url": "api-declarative.html#forma_ui_add"
  },
  {
    "title": "forma_ui_popup",
    "text": "forma_ui_popup FORMA_API ⓘ FormaPopup *forma_ui_popup(FormaWindow *window, const FormaPopupConfig *config, const FormaUINode *content, FormaUIResult *out_error); Что делает Создаёт popup по конфигурации FormaPopupConfig и наполняет его содержимое из декларативного дескриптора: единый шаг вместо forma_popup_create + серии forma_widget_add . Панель НЕ открывается: позиционирование и открытие ( forma_popup_set_bounds / forma_popup_set_anchor / forma_popup_open ) — через обычный popup API. Что передать window — Окно, к которому привязывается popup. config — Конфигурация popup (модальность, закрытие по клику вне/Escape, фон). content — Единственный корневой узел содержимого; несколько виджетов оборачивайте в FUI_BOX . out_error — Необязательный приёмник диагностики ( NULL допустим). Что вернёт FormaPopup* при успехе (закрытая панель, контент построен); NULL при отказе — popup уничтожен вместе с частичным содержимым, .out очищены, при переданном out_error туда пишется диагностика (исключение — вызов из чужого потока: отказ до разыменования аргументов, out_error не трогается, см. потоковую модель ). Технические подробности Владение Popup владеет поддеревом контента и уничтожает его в forma_popup_destroy ; владение не передаётся. RecyclerView-шаблоны регистрируются обычным forma_recycler_add_template после построения — у виджета, полученного через .out . Типовой порядок forma_ui_popup → forma_popup_set_anchor / forma_popup_set_bounds → forma_popup_open . Панель открывается только после первого успешного set_bounds . Во время кадра Вызов из callback вернёт NULL: материализация содержимого отклоняется как forma_widget_add . Создавайте popup между кадрами по флагу из обработчика. См. также: forma_popup_create , forma_popup_open , popup декларативно .",
    "kind": "API",
    "url": "api-declarative.html#forma_ui_popup"
  },
  {
    "title": "forma_ui_error_name",
    "text": "forma_ui_error_name FORMA_API ⓘ const char *forma_ui_error_name(FormaUIError error); Что делает Переводит код FormaUIError в читаемое имя вида FORMA_UI_ERR_… для диагностических сообщений и логов. Что передать error — Любое значение кода, включая FORMA_UI_OK и неизвестные числа. Что вернёт Ненулевая строка: каноническое имя кода либо FORMA_UI_ERR_UNKNOWN для значения вне перечисления. Технические подробности Стабильность Строка статическая, владение не передаётся, время жизни — время работы процесса. Полезна в паре с kind / depth / child_index из FormaUIResult : «FORMA_UI_ERR_CREATE (kind=BUTTON depth=1 index=1)» точно указывает узел отказа.",
    "kind": "API",
    "url": "api-declarative.html#forma_ui_error_name"
  },
  {
    "title": "forma_ui_ok",
    "text": "forma_ui_ok static inline ⓘ bool forma_ui_ok(FormaUIResult result); Что делает Проверяет, что материализация завершилась успешно ( error == FORMA_UI_OK ). Что передать result — Значение FormaUIResult от build/add. Что вернёт true при успехе; в этом случае у результата заполнен root (кроме component-узлов). Технические подробности Inline Символа в DLL нет — функция разворачивается в месте вызова. Для component-функций, которым нужен успешный FormaUIResult , есть конструктор forma_ui_success .",
    "kind": "API",
    "url": "api-declarative.html#forma_ui_ok"
  },
  {
    "title": "forma_ui_success",
    "text": "forma_ui_success static inline ⓘ FormaUIResult forma_ui_success(void); Что делает Строит успешный FormaUIResult ( error == FORMA_UI_OK ) — предназначен для возврата из компонент-функций FormaUIComponentFn . Что передать Нет. Что вернёт Значение с error = FORMA_UI_OK ; остальные поля нулевые ( root == NULL — нормально: component-узел и не возвращает корень). Технические подробности Зачем отдельная функция Ходовой конструктор слоя статичен внутри реализации; публичный inline-хелпер позволяет компонент-функции вернуть успех без доступа к внутренностям: return forma_ui_success(); .",
    "kind": "API",
    "url": "api-declarative.html#forma_ui_success"
  },
  {
    "title": "Декларативный UI",
    "text": "Декларативный UI",
    "kind": "Раздел",
    "url": "api-declarative.html#api-declarative-title"
  },
  {
    "title": "forma_ui.h",
    "text": "forma_ui.h",
    "kind": "Раздел",
    "url": "api-declarative.html#header-forma_ui"
  },
  {
    "title": "forma_diag_set_level",
    "text": "forma_diag_set_level FORMA_API ⓘ void forma_diag_set_level(FormaDiagLevel level); Что делает Устанавливает уровень диагностики: OFF — выработка отключена, ERRORS — пишутся ERROR/CAUSE/SECONDARY (по умолчанию), FULL — все виды, включая STEP/INFO. Что передать level — значение FormaDiagLevel ; недопустимые значения трактуются как ERRORS. Что вернёт Ничего. Технические подробности Поток Process-global, потокобезопасно; допустимо до forma_runtime_start и после shutdown. OFF — полная выработка отключена: записи не создаются, op_id не расходуются, счётчики не двигаются; error-cursor и чтение кольца продолжают обслуживать накопленное до OFF.",
    "kind": "API",
    "url": "api-diagnostics.html#forma_diag_set_level"
  },
  {
    "title": "forma_diag_get_level",
    "text": "forma_diag_get_level FORMA_API ⓘ FormaDiagLevel forma_diag_get_level(void); Что делает Возвращает текущий уровень диагностики. Что передать Аргументов нет. Что вернёт Значение FormaDiagLevel , установленное последним forma_diag_set_level (по умолчанию ERRORS). Технические подробности Поток Process-global, потокобезопасно, работает без активного runtime; не сбрасывается restart'ом.",
    "kind": "API",
    "url": "api-diagnostics.html#forma_diag_get_level"
  },
  {
    "title": "forma_diag_error_last",
    "text": "forma_diag_error_last FORMA_API ⓘ bool forma_diag_error_last(FormaDiagError *out); Что делает Читает последнюю ошибку текущего потока: полную копию 48-байтовой записи ( FormaDiagRecord ) и признак detail_available — жива ли запись в кольце. Что передать out — буфер FormaDiagError ; NULL — отказ. Что вернёт true и заполненный out ; false — ошибки нет (не было записи, был clear, либо per-thread состояние недоступно). Ошибка не очищается успешными вызовами API — только следующей ERROR-записью потока или явным forma_diag_error_clear . Технические подробности Гарантии record — копия: данные гарантированы независимо от вытеснения в кольце. Переживает shutdown/restart runtime. ERROR-записи вне кольца (pre-runtime, после shutdown, деградация хранилища) попадают в курсор с detail_available == false ; при живой записи полный контекст — forma_diag_op_report по record.op_id . Для FORMA_DIAG_REASON_WRONG_THREAD поле object_id несёт идентификатор потока-нарушителя, а не ObjectId.",
    "kind": "API",
    "url": "api-diagnostics.html#forma_diag_error_last"
  },
  {
    "title": "forma_diag_error_clear",
    "text": "forma_diag_error_clear FORMA_API ⓘ void forma_diag_error_clear(void); Что делает Явно сбрасывает последнюю ошибку текущего потока. Что передать Аргументов нет. Что вернёт Ничего. Технические подробности Поток Влияет только на курсор вызывающего потока; работает без активного runtime, при любом уровне диагностики.",
    "kind": "API",
    "url": "api-diagnostics.html#forma_diag_error_clear"
  },
  {
    "title": "forma_diag_error_describe",
    "text": "forma_diag_error_describe FORMA_API ⓘ size_t forma_diag_error_describe(char *buffer, size_t capacity); Что делает Пишет читаемое описание последней ошибки текущего потока: Result: <REASON> и строку с op / obj / value ; для структурных отказов value печатается как cause=<ИМЯ_FORMA_DIAG_CAUSE> . Что передать buffer — буфер для текста (UTF-8, строки завершаются \\n ); NULL или capacity == 0 — запрос размера. capacity — ёмкость буфера в байтах. Что вернёт Полный размер описания без завершающего NUL; 0 — ошибки нет, буфер не изменяется. ret > capacity - 1 — содержимое усечено (при capacity > 0 всегда NUL-терминировано); выделите capacity >= ret + 1 . Технические подробности Поток Читает per-thread курсор без кольца журнала: работает до forma_runtime_start , после shutdown и при деградации хранилища. heap-аллокаций нет; метка NO_DETAIL означает, что запись не отражена в кольце. Уровень OFF не влияет.",
    "kind": "API",
    "url": "api-diagnostics.html#forma_diag_error_describe"
  },
  {
    "title": "forma_diag_journal_snapshot",
    "text": "forma_diag_journal_snapshot FORMA_API ⓘ size_t forma_diag_journal_snapshot(FormaDiagRecord *buffer, size_t capacity); Что делает Копирует живые записи кольца журнала от старейшей к новейшей, не более capacity . Что передать buffer — массив FormaDiagRecord ; NULL или capacity == 0 — отказ. capacity — сколько записей помещается в буфер. Что вернёт Число скопированных записей; 0 — кольцо отсутствует (до forma_runtime_start , после shutdown), записей нет или аргументы некорректны. При capacity меньше live копируются старейшие capacity записей. Технические подробности Консистентность Копирование под внутренним мьютексом: порядок seq возрастает, разрывов нет. heap-аллокаций нет. Записи самодостаточны (без указателей и строк) и переживают вытеснение соседей.",
    "kind": "API",
    "url": "api-diagnostics.html#forma_diag_journal_snapshot"
  },
  {
    "title": "forma_diag_op_report",
    "text": "forma_diag_op_report FORMA_API ⓘ size_t forma_diag_op_report(uint64_t op_id, char *buffer, size_t capacity); Что делает Строит читаемый отчёт по одной операции: записи кольца с op_id == op_id (плюс записи её самостоятельных дочерних операций), в порядке seq ; заголовок с признаком TRUNCATED и итоговый Result: <REASON> либо INCOMPLETE . Что передать op_id — идентификатор операции из record.op_id (например, из forma_diag_error_last ). buffer — буфер для текста; NULL или capacity == 0 — запрос размера. capacity — ёмкость буфера в байтах. Что вернёт Полный размер отчёта без завершающего NUL; 0 — op_id == 0 , операция не найдена или кольцо отсутствует, буфер не изменяется. ret > capacity - 1 — усечённо (всегда NUL-терминировано при capacity > 0 ). Технические подробности Консистентность Размер advisory — кольцо меняется конкурентно. Форматирование выполняется вне пользовательских callback'ов; heap-аллокаций нет. TRUNCATED означает, что первая запись операции вытеснена (ни у одной записи цепочки нет флага FORMA_DIAG_FLAG_FIRST_OF_OP ).",
    "kind": "API",
    "url": "api-diagnostics.html#forma_diag_op_report"
  },
  {
    "title": "forma_diag_print",
    "text": "forma_diag_print FORMA_API ⓘ void forma_diag_print(FILE *stream); Что делает Печатает состояние журнала (статистика и все живые записи) в поток. Что передать stream — поток FILE * (например, stderr ); NULL — no-op. Что вернёт Ничего. Технические подробности Назначение Отладочное удобство: одно heap-выделение под снимок записей, при отказе печатает только статистику. Для программной обработки используйте forma_diag_journal_snapshot , для одной операции — forma_diag_op_report .",
    "kind": "API",
    "url": "api-diagnostics.html#forma_diag_print"
  },
  {
    "title": "Диагностика",
    "text": "Диагностика",
    "kind": "Раздел",
    "url": "api-diagnostics.html#api-diagnostics-title"
  },
  {
    "title": "forma_diag.h",
    "text": "forma_diag.h",
    "kind": "Раздел",
    "url": "api-diagnostics.html#header-forma_diag"
  },
  {
    "title": "Коды причин и событий",
    "text": "Коды причин и событий",
    "kind": "Раздел",
    "url": "api-diagnostics.html#diagnostics-codes"
  },
  {
    "title": "forma_font_load",
    "text": "forma_font_load FORMA_API ⓘ FormaFont *forma_font_load(FormaWindow *window, const char *path, float size); Что делает Загружает файл шрифта и делает его доступным виджетам данного окна. Эквивалентно forma_font_load_glyphs с FORMA_FONT_GLYPHS_TEXT : иконочные диапазоны в атлас не запёкываются. Что передать window — Окно, для которого создаётся объект. path — Путь к файлу шрифта. size — Высота шрифта в логических пикселях. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Font принадлежит Window; путь копируется. Побочный эффект После загрузки перестраивается атлас шрифтов. Когда запрещён Во время кадра и при destroy_pending возвращает NULL : загрузку планируйте вне forma_window_render . Размер size — высота в логических GUI-пикселях, конечная и больше нуля. Растрирование учитывает масштаб DPI, поэтому на другом экране шрифт становится чётче, а не крупнее. Путь Не может быть пустым; строка копируется.",
    "kind": "API",
    "url": "api-media.html#forma_font_load"
  },
  {
    "title": "forma_font_load_glyphs",
    "text": "forma_font_load_glyphs FORMA_API ⓘ FormaFont *forma_font_load_glyphs(FormaWindow *window, const char *path, float size, FormaFontGlyphs glyphs); Что делает Загружает файл шрифта, явно выбирая набор глифов для запекания в атлас. Что передать window — Окно, для которого создаётся объект. path — Путь к файлу шрифта. size — Высота шрифта в логических пикселях. glyphs — FORMA_FONT_GLYPHS_TEXT (латиница, кириллица, punctuation) или FORMA_FONT_GLYPHS_ICONS (текст плюс иконочные диапазоны). Что вернёт Указатель на созданный объект или NULL , если создать его не удалось или glyphs не является допустимым значением. Технические подробности Стоимость FORMA_FONT_GLYPHS_ICONS запекает более 12 тысяч глифов и заметно дороже TEXT-набора; применяйте его только к иконочным шрифтам. Текстовые шрифты в том же окне при этом остаются дешевыми. Владение Font принадлежит Window; путь копируется. Остальные правила — как у forma_font_load . Неполная упаковка Если глифы не помещаются в атлас, загрузка честно завершается ошибкой ( NULL ), а не молчаливой потерей части глифов; действующий атлас остаётся прежним.",
    "kind": "API",
    "url": "api-media.html#forma_font_load_glyphs"
  },
  {
    "title": "forma_font_destroy",
    "text": "forma_font_destroy FORMA_API ⓘ bool forma_font_destroy(FormaFont *font); Что делает Удаляет загруженный шрифт и пересобирает атлас окна без него. Ссылки окна и виджетов на шрифт обнуляются. Что передать font — Ранее загруженный шрифт; NULL недопустим. Что вернёт true , если шрифт удалён; false , если указатель неверен. Технические подробности Отказ перестроения Не удерживает шрифт: он удаляется логически даже если пересобрать атлас не удалось (например, файл шрифта недоступен). Текущее поколение атласа остаётся без изменений до следующего успешного перестроения (например, forma_font_set_size ), поэтому окно не блокируется «неудаляемым» шрифтом. Когда запрещён Во время кадра, при destroy_pending и для NULL — false . Побочный эффект Шрифт удаляется из реестра окна и атлас перестраивается. Ссылки При успехе указатель обнуляется и в окне, и во всех виджетах, которые на него ссылались; они переходят на шрифт окна.",
    "kind": "API",
    "url": "api-media.html#forma_font_destroy"
  },
  {
    "title": "forma_font_load_many",
    "text": "forma_font_load_many FORMA_API ⓘ bool forma_font_load_many(FormaWindow *window, const FormaFontDesc *descs, size_t count, FormaFont **out_fonts); Что делает Загружает пакет шрифтов за один проход: полный набор регистрируется, а атлас перестраивается один раз на весь пакет, а не на каждый шрифт отдельно. Что передать window — Окно, для которого создаются шрифты. descs — Массив из count описателей FormaFontDesc : путь, размер и покрытие, выбираемое первым непустым полем — spans , затем ranges , затем glyphs ; семантика каждого совпадает с forma_font_load_glyphs , forma_font_load_ranges и forma_font_load_spans . count — Число описателей; 0 — успешный no-op. out_fonts — Массив из count указателей FormaFont * , куда записываются загруженные шрифты. Что вернёт true , если весь пакет загружен и out_fonts заполнен; false при невалидном описателе, отказе пересборки атласа или нехватке памяти. Технические подробности Транзакционность При ошибке ни один шрифт пакета не остаётся зарегистрированным; ранее загруженные шрифты Window сохраняют действительные handles, out_fonts не записывается. Покрытие Для каждого описателя выбирается первое непустое поле: spans (при span_count > 0 ), затем ranges (при != 0 ), затем glyphs . Невалидный описатель (в том числе NULL / 0 у выбранной формы диапазонов) отвергает весь пакет без перестроения атласа. Стоимость Один rebuild атласа на весь пакет: загрузка двенадцати шрифтов по одному перестраивает атлас двенадцать раз, пакетом — один. Когда запрещён Во время кадра и при destroy_pending возвращает false : загрузку планируйте вне forma_window_render . Владение Шрифты принадлежат Window, пути копируются; освобождение — forma_font_destroy или очистка Window.",
    "kind": "API",
    "url": "api-media.html#forma_font_load_many"
  },
  {
    "title": "forma_font_load_ranges",
    "text": "forma_font_load_ranges FORMA_API ⓘ FormaFont *forma_font_load_ranges(FormaWindow *window, const char *path, float size, unsigned ranges); Что делает Загружает шрифт, запекая в атлас только глифы выбранных предустановленных диапазонов Unicode — маску FormaFontRange (латиница, кириллица, греческий, CJK и другие; пресеты комбинируются побитовым OR). Что передать window — Окно, для которого создаётся объект. path — Путь к файлу шрифта. size — Высота шрифта в логических пикселях. ranges — Битовая маска пресетов FormaFontRange ; 0 и неизвестные биты недопустимы. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось или маска невалидна. Технические подробности Валидация Маска 0 или с неизвестными битами возвращает NULL и не перестраивает атлас. Отсутствующие глифы Валидный диапазон, которого нет в файле шрифта (например, CJK для латинского шрифта), не ошибка: недостающие глифы не запекаются, текст из них рисуется fallback-глифом ? . Стоимость Пресеты заметно различаются: TEXT-набор даёт атлас порядка 64 КБ, MULTILINGUAL с CJK — единицы мегабайт и сотни миллисекунд bake. Выбирайте наименьшее покрытие, нужное приложению. Владение Font принадлежит Window; путь копируется. Остальные правила — как у forma_font_load . Когда запрещён Во время кадра и при destroy_pending возвращает NULL .",
    "kind": "API",
    "url": "api-media.html#forma_font_load_ranges"
  },
  {
    "title": "forma_font_load_spans",
    "text": "forma_font_load_spans FORMA_API ⓘ FormaFont *forma_font_load_spans(FormaWindow *window, const char *path, float size, const FormaFontRangeSpan *spans, size_t count); Что делает Загружает шрифт с пользовательским покрытием — набором диапазонов Unicode FormaFontRangeSpan вместо предустановленных пресетов. Что передать window — Окно, для которого создаётся объект. path — Путь к файлу шрифта. size — Высота шрифта в логических пикселях. spans — Массив span'ов; копируется, поэтому входной массив можно освободить сразу после загрузки. count — Число span'ов; 0 и NULL -массив недопустимы. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось, массив невалиден или хотя бы один span вне допустимого диапазона. Технические подробности Нормализация Span'ы сортируются и сливаются: перекрывающиеся и соприкасающиеся ({0x20-0xFF} и {0x100-0x150}) превращаются в один непрерывный. Порядок входного массива не важен. Валидация Каждый span обязан удовлетворять 0x20 <= first <= last <= 0x10FFFF ; NULL / count == 0 возвращает NULL и не перестраивает атлас. Отсутствующие глифы Диапазоны, которых нет в файле шрифта, не ошибка — см. forma_font_load_ranges . Владение Font принадлежит Window; массив span'ов копируется внутрь. Остальные правила — как у forma_font_load . Когда запрещён Во время кадра и при destroy_pending возвращает NULL .",
    "kind": "API",
    "url": "api-media.html#forma_font_load_spans"
  },
  {
    "title": "forma_font_set_size",
    "text": "forma_font_set_size FORMA_API ⓘ bool forma_font_set_size(FormaFont *font, float size); Что делает Меняет размер шрифта без пересоздания: FormaFont * сохраняет идентичность, атлас перестраивается транзакционно, измерения виджетов пересчитываются начиная со следующего кадра. Что передать font — Ранее загруженный шрифт; NULL недопустим. size — Новая высота шрифта в логических пикселях; конечная и больше нуля. Что вернёт true , если размер применён (или отложен до следующего кадра) либо вызов — no-op; false при невалидных аргументах или отказе перестроения атласа (прежний размер сохраняется). Технические подробности Идентичность Указатель FormaFont * и все ссылки виджетов остаются действительными; пересоздавать шрифт и перепривязывать виджеты не нужно. Момент применения Вне render-прохода изменение применяется синхронно. Вызов из колбэка кадра (событие или настройка виджета во время forma_window_render ) откладывает перестроение атласа до начала следующего кадра и возвращает true ; до применения виджеты измеряются прежним размером. Инвалидация Кэш измерений виджетов и высоты строк RecyclerView пересчитываются со следующего кадра автоматически. Транзакционность При отказе bake (например, файл шрифта недоступен) прежнее поколение атласа остаётся действительным, размер откатывается, функция возвращает false . Стоимость Полный bake атласа всех шрифтов окна, как у загрузки. Атлас перестраивается только по явному вызову — никогда по кадру; повторный вызов с тем же размером — no-op с true .",
    "kind": "API",
    "url": "api-media.html#forma_font_set_size"
  },
  {
    "title": "forma_font_set_ranges",
    "text": "forma_font_set_ranges FORMA_API ⓘ bool forma_font_set_ranges(FormaFont *font, unsigned ranges); Что делает Меняет Unicode-покрытие уже загруженного шрифта по маске предустановленных диапазонов FormaFontRange с теми же гарантиями, что forma_font_set_size . Что передать font — Ранее загруженный шрифт; NULL недопустим. ranges — Битовая маска пресетов FormaFontRange ; 0 и неизвестные биты недопустимы. Что вернёт true , если покрытие применено (или отложено) либо вызов — no-op; false при невалидных аргументах или отказе перестроения атласа. Технические подробности Гарантии Идентичность указателя, отложенное применение внутри кадра, транзакционный rollback и no-op при неизменном покрытии — как у forma_font_set_size . Валидация Маска 0 или с неизвестными битами возвращает false и не меняет покрытие. Инвалидация Кэш измерений и RecyclerView-высоты пересчитываются со следующего кадра.",
    "kind": "API",
    "url": "api-media.html#forma_font_set_ranges"
  },
  {
    "title": "forma_font_set_spans",
    "text": "forma_font_set_spans FORMA_API ⓘ bool forma_font_set_spans(FormaFont *font, const FormaFontRangeSpan *spans, size_t count); Что делает Меняет Unicode-покрытие уже загруженного шрифта на пользовательский набор span'ов FormaFontRangeSpan с теми же гарантиями, что forma_font_set_size . Что передать font — Ранее загруженный шрифт; NULL недопустим. spans — Массив span'ов; копируется. NULL и count == 0 недопустимы. count — Число span'ов. Что вернёт true , если покрытие применено (или отложено) либо вызов — no-op; false при невалидных аргументах или отказе перестроения атласа. Технические подробности Гарантии Идентичность указателя, отложенное применение внутри кадра, транзакционный rollback и no-op при неизменном покрытии — как у forma_font_set_size . Валидация Span'ы нормализуются (сортировка, слияние соприкасающихся) и проверяются на 0x20 <= first <= last <= 0x10FFFF ; невалидный набор возвращает false и не меняет покрытие. Инвалидация Кэш измерений и RecyclerView-высоты пересчитываются со следующего кадра.",
    "kind": "API",
    "url": "api-media.html#forma_font_set_spans"
  },
  {
    "title": "forma_image_load",
    "text": "forma_image_load FORMA_API ⓘ FormaImage *forma_image_load(FormaWindow *window, const char *path); Что делает Загружает изображение из файла для последующего показа в Image. Что передать window — Окно, для которого создаётся объект. path — Путь к файлу изображения. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Image принадлежит Window и автоматически освобождается вместе с ним. Когда возвращает NULL При NULL окне, окне без платформы, пустом или NULL пути, а также если файл не читается или его сторона больше GL_MAX_TEXTURE_SIZE . Фазу кадра функция не проверяет: в отличие от forma_image_destroy и forma_font_load , она не отклоняет вызов во время рендера, но загрузка растра и текстуры выполняется сразу — безопасный паттерн держать до forma_window_render . Что загружается Растр из файла; путь не сохраняется. Форматы — те, что читает backend (через stb_image).",
    "kind": "API",
    "url": "api-media.html#forma_image_load"
  },
  {
    "title": "forma_image_destroy",
    "text": "forma_image_destroy FORMA_API ⓘ bool forma_image_destroy(FormaImage *image); Что делает Освобождает изображение и очищает его у виджетов, которые его показывали. Что передать image — Ранее загруженное изображение; NULL недопустим. Что вернёт true , если изображение освобождено; false для неверного указателя. Технические подробности Время жизни После успеха указатель недействителен. Ссылки виджетов Image на этот ресурс очищаются. Когда запрещён Во время кадра и при destroy_pending — false . Ссылки Все виджеты Image, ссылавшиеся на ресурс, получают source == NULL и продолжают работать, просто ничего не рисуют. После успеха указатель использовать нельзя.",
    "kind": "API",
    "url": "api-media.html#forma_image_destroy"
  },
  {
    "title": "forma_image_get_width",
    "text": "forma_image_get_width FORMA_API ⓘ int forma_image_get_width(const FormaImage *image); Что делает Возвращает исходную ширину изображения в пикселях. Что передать image — Загруженное изображение или NULL . Что вернёт Ширину в пикселях; для NULL возвращается 0. Технические подробности Проверка Для нулевого или недействительного указателя возвращается нулевое значение.",
    "kind": "API",
    "url": "api-media.html#forma_image_get_width"
  },
  {
    "title": "forma_image_get_height",
    "text": "forma_image_get_height FORMA_API ⓘ int forma_image_get_height(const FormaImage *image); Что делает Возвращает исходную высоту изображения в пикселях. Что передать image — Загруженное изображение или NULL . Что вернёт Высоту в пикселях; для NULL возвращается 0. Технические подробности Проверка Для нулевого или недействительного указателя возвращается нулевое значение.",
    "kind": "API",
    "url": "api-media.html#forma_image_get_height"
  },
  {
    "title": "forma_image_create",
    "text": "forma_image_create FORMA_API ⓘ FormaWidget *forma_image_create(FormaWindow *window, const FormaImageConfig *config); Что делает Создаёт виджет изображения Image с указанными настройками. Виджет создаётся неприсоединённым: forma_widget_add . Что передать window — Окно, для которого создаётся объект. config — Начальные настройки виджета Image; допустим NULL : тогда применяются значения по умолчанию реализации. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Владение Новый Image принадлежит Window, но ещё не добавлен в дерево виджетов. Ошибка При неверной конфигурации, нехватке памяти или недоступном окне возвращается NULL.",
    "kind": "API",
    "url": "api-media.html#forma_image_create"
  },
  {
    "title": "forma_image_set",
    "text": "forma_image_set FORMA_API ⓘ bool forma_image_set(FormaWidget *widget, const FormaImageConfig *config); Что делает Меняет настройки Image, перечисленные в переданной структуре. Остальные настройки сохраняются. Что передать widget — Ранее созданный виджет Image. config — Настройки виджета Image, которые нужно изменить; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Обновление Сначала проверяется новое состояние целиком; при ошибке прежние настройки сохраняются. События Назначенные обработчики эта функция не меняет.",
    "kind": "API",
    "url": "api-media.html#forma_image_set"
  },
  {
    "title": "forma_image_get",
    "text": "forma_image_get FORMA_API ⓘ bool forma_image_get(const FormaWidget *widget, FormaImageConfig *config); Что делает Записывает текущие настройки Image в переданную структуру. Что передать widget — Ранее созданный виджет Image. config — Структура, куда будут записаны настройки виджета Image; указатель не может быть NULL . Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Владение Указатель source остаётся собственностью Window.",
    "kind": "API",
    "url": "api-media.html#forma_image_get"
  },
  {
    "title": "forma_image_clear_source",
    "text": "forma_image_clear_source FORMA_API ⓘ bool forma_image_clear_source(FormaWidget *widget); Что делает Удаляет изображение из виджета Image. Что передать widget — Ранее созданный виджет Image. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета.",
    "kind": "API",
    "url": "api-media.html#forma_image_clear_source"
  },
  {
    "title": "FormaFontRangeSpan struct",
    "text": "FormaFontRangeSpan struct Диапазон Unicode-кодовых точек [first, last] , запекаемый в атлас шрифта. Используется в forma_font_load_spans , forma_font_set_spans и поле spans описателя FormaFontDesc . first Нижняя граница включительно; не ниже 0x20 (пробел). last Верхняя граница включительно; не выше 0x10FFFF ; last >= first . Кодовые точки за пределами покрытия шрифта не ошибка: недостающие глифы не запекаются, текст рисуется fallback-глифом ? .",
    "kind": "Тип",
    "url": "api-media.html#t-FormaFontRangeSpan"
  },
  {
    "title": "FormaFontRange enum",
    "text": "FormaFontRange enum Битовая маска предустановленных диапазонов Unicode (значения комбинируются побитовым OR): FORMA_FONT_RANGE_LATIN 0x20-0xFF: Basic Latin (печати) + Latin-1 Supplement. FORMA_FONT_RANGE_LATIN_EXTENDED 0x100-0x24F и 0x1E00-0x1EFF: расширения латиницы, вьетнамский и пр. FORMA_FONT_RANGE_GREEK 0x370-0x3FF (греческий и коптский) и 0x1F00-0x1FFF (политонический). FORMA_FONT_RANGE_CYRILLIC 0x400-0x52F: кириллица + Cyrillic Supplement. FORMA_FONT_RANGE_CYRILLIC_EXTENDED 0x2DE0-0x2DFF и 0xA640-0xA69F: расширения кириллицы. FORMA_FONT_RANGE_HEBREW 0x590-0x5FF. Направление письма (BiDi) не реализовано. FORMA_FONT_RANGE_ARABIC 0x600-0x6FF и 0x750-0x77F. Shaping (соединение букв) не реализован: текст рисуется изолированными формами. FORMA_FONT_RANGE_PUNCTUATION 0x2000-0x206F General Punctuation: тире, кавычки, многоточие. FORMA_FONT_RANGE_SYMBOLS Валюты, letterlike, стрелки, математика, геометрия, символы (0x20A0-0x26FF, с пропусками). FORMA_FONT_RANGE_CJK CJK-иероглифы, хангыль, кана, совместимость (0x3000-0xFFEF, с пропусками). Требует шрифт с покрытием (например, системные CJK-шрифты); атлас и bake заметно дороже. FORMA_FONT_RANGE_ICONS Диапазоны иконочных шрифтов: Seti-UI, Devicons, Codicons, Font Awesome, Octicons, Weather, Material Design. FORMA_FONT_RANGE_TEXT Комбинированный пресет: латиница + punctuation + кириллица (включён в FORMA_FONT_GLYPHS_TEXT ). FORMA_FONT_RANGE_ICONS_FULL TEXT + ICONS (эквивалент FORMA_FONT_GLYPHS_ICONS ). FORMA_FONT_RANGE_EUROPEAN TEXT + латиница расширенная + греческий + символы. FORMA_FONT_RANGE_MULTILINGUAL EUROPEAN + расширенная кириллица + иврит + арабский + CJK. Самый дорогой пресет — используйте по необходимости. Формы без маски: forma_font_load_spans — произвольные диапазоны, forma_font_load_glyphs — компактный выбор TEXT/ICONS.",
    "kind": "Тип",
    "url": "api-media.html#t-FormaFontRange"
  },
  {
    "title": "Шрифты и изображения",
    "text": "Шрифты и изображения",
    "kind": "Раздел",
    "url": "api-media.html#api-media-title"
  },
  {
    "title": "forma_font.h",
    "text": "forma_font.h",
    "kind": "Раздел",
    "url": "api-media.html#header-forma_font"
  },
  {
    "title": "forma_image.h",
    "text": "forma_image.h",
    "kind": "Раздел",
    "url": "api-media.html#header-forma_image"
  },
  {
    "title": "forma_recycler_create",
    "text": "forma_recycler_create FORMA_API ⓘ FormaWidget *forma_recycler_create(FormaWindow *window, const FormaRecyclerConfig *config); Что делает Создаёт RecyclerView — виртуализированный список, обычный widget для Box/FloatLayout. Внутри viewport физически существуют только экземпляры видимой области (плюс overscan); логические записи физическим виджетам не равны. Что передать window — Окно, в котором создаётся список. config — Начальные настройки ( FormaRecyclerConfig ); допустим NULL : тогда применяются значения по умолчанию. Что вернёт Указатель на несоединённый виджет RecyclerView или NULL . Технические подробности Подключение Виджет не прикреплён к дереву: разместите его forma_widget_add в Box/FloatLayout или сделайте root Window. Viewport и служебные виджеты создаются при первом traversal. Ошибка NULL возвращается при нулевом окне или недопустимой конфигурации (например, отрицательной высоте записи).",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_create"
  },
  {
    "title": "forma_recycler_set",
    "text": "forma_recycler_set FORMA_API ⓘ bool forma_recycler_set(FormaWidget *recycler, const FormaRecyclerConfig *config); Что делает Частично обновляет конфигурацию RecyclerView: unset-поля сохраняют прежние значения. Имя виджета обновляется по общим правилам forma_widget_set_name . Что передать recycler — Виджет, созданный forma_recycler_create . config — Новые настройки; NULL-поле конфигурации трактуется как «не менять». Что вернёт true , если конфигурация применена. Технические подробности Высоты записей Изменение default_item_height / height_fn само по себе не перестраивает префикс высот — вызовите forma_recycler_refresh .",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_set"
  },
  {
    "title": "forma_recycler_add_template",
    "text": "forma_recycler_add_template FORMA_API ⓘ bool forma_recycler_add_template(FormaWidget *recycler, const FormaRecyclerTemplate *template_); Что делает Регистрирует шаблон экземпляров: фабрику create и обязательную привязку bind . Шаблон — обычная фабрика поддерева; формат записей RecyclerView не навязывает. Что передать recycler — Виджет, созданный forma_recycler_create . template_ — FormaRecyclerTemplate : template_id > 0, уникальный в пределах списка; create и bind обязательны; unbind и fill опциональны — FormaRecyclerFillFn достраивает композитное поддерево публичным API после attach корня. Что вернёт true , если шаблон зарегистрирован; повторный template_id — false . Технические подробности Экземпляры create создаёт корень поддерева экземпляра; прикреплять к дереву не нужно. Экземпляры переиспользуются только между записями одного template_id. Записи без шаблона template_fn == NULL означает, что все записи используют первый зарегистрированный шаблон; неизвестный template_id — запись не отображается. Двухстадийный шаблон fill ( FormaRecyclerFillFn ) вызывается после attach корня экземпляра и может пользоваться публичным API; удаление корня внутри fill эквивалентно отказу создания — запись пропускается до появления свободного экземпляра.",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_add_template"
  },
  {
    "title": "forma_recycler_set_count",
    "text": "forma_recycler_set_count FORMA_API ⓘ bool forma_recycler_set_count(FormaWidget *recycler, uint64_t count); Что делает Задаёт число логических записей. Экземпляры записей за новым пределом отвязываются и уходят в pool; высоты существующих записей сохраняются, height_fn вызывается только для новых записей (при росте); после смены height_fn через forma_recycler_set высоты перечитываются целиком. Что передать recycler — Виджет, созданный forma_recycler_create . count — Новое число записей (0 — пустой список). Что вернёт true , если число записей применено. Технические подробности Данные RecyclerView данные не владеет и не копирует: bind-функция читает запись по индексу из пользовательского хранилища.",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_set_count"
  },
  {
    "title": "forma_recycler_get_count",
    "text": "forma_recycler_get_count FORMA_API ⓘ uint64_t forma_recycler_get_count(const FormaWidget *recycler); Что делает Возвращает текущее число логических записей, заданное forma_recycler_set_count . Что передать recycler — Виджет, созданный forma_recycler_create . Что вернёт Число записей; для NULL — 0. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается 0.",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_get_count"
  },
  {
    "title": "forma_recycler_notify_inserted",
    "text": "forma_recycler_notify_inserted FORMA_API ⓘ bool forma_recycler_notify_inserted(FormaWidget *recycler, uint64_t index, uint64_t count); Что делает Сообщает о вставке записей [index, index + count) : индексы записей от index сдвигаются вверх, высоты сдвинувшихся записей переносятся, height_fn вызывается только для вставленного диапазона, отображение сместившихся записей обновляется к следующему кадру. Что передать recycler — Виджет, созданный forma_recycler_create . index , count — Диапазон вставленных записей. Что вернёт true , если вставка применена. Технические подробности Точечные изменения Для локальных правок содержимого без сдвига индексов дешевле forma_recycler_notify_changed ; полный пересбор данных — forma_recycler_refresh .",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_notify_inserted"
  },
  {
    "title": "forma_recycler_notify_removed",
    "text": "forma_recycler_notify_removed FORMA_API ⓘ bool forma_recycler_notify_removed(FormaWidget *recycler, uint64_t index, uint64_t count); Что делает Сообщает об удалении записей [index, index + count) : индексы записей за диапазоном сдвигаются вниз, экземпляры удалённого диапазона отвязываются, высоты сдвинувшихся записей переносятся без вызовов height_fn. Что передать recycler — Виджет, созданный forma_recycler_create . index , count — Диапазон удалённых записей. Что вернёт true , если удаление применено. Технические подробности Unbind Перед переводом экземпляра в pool вызывается unbind шаблона; при уничтожении самого RecyclerView — не вызывается (см. forma_recycler_destroy ).",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_notify_removed"
  },
  {
    "title": "forma_recycler_notify_changed",
    "text": "forma_recycler_notify_changed FORMA_API ⓘ bool forma_recycler_notify_changed(FormaWidget *recycler, uint64_t index, uint64_t count); Что делает Сообщает об изменении содержимого записей [index, index + count) — возможно, и высоты: видимые экземпляры диапазона перепривязываются (unbind + bind), высоты диапазона перечитываются, позиции записей за диапазоном пересчитываются. Что передать recycler — Виджет, созданный forma_recycler_create . index , count — Диапазон изменённых записей. Что вернёт true , если изменение применено. Технические подробности Массовые правки Для изменений высот вне диапазона дешевле forma_recycler_refresh , чем покрывать всё серией notify_changed.",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_notify_changed"
  },
  {
    "title": "forma_recycler_refresh",
    "text": "forma_recycler_refresh FORMA_API ⓘ bool forma_recycler_refresh(FormaWidget *recycler); Что делает Полностью перестраивает префикс высот за O(n) и перепривязывает видимые экземпляры. Вызывайте после произвольного изменения данных, влияющего на height_fn . Что передать recycler — Виджет, созданный forma_recycler_create . Что вернёт true , если перестроение выполнено. Технические подробности Поиск диапазона Диапазон видимых записей находится бинарным поиском по префиксным суммам — линейного обхода записей на кадр нет.",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_refresh"
  },
  {
    "title": "forma_recycler_scroll_to",
    "text": "forma_recycler_scroll_to FORMA_API ⓘ bool forma_recycler_scroll_to(FormaWidget *recycler, uint64_t index); Что делает Прокручивает список так, чтобы запись index оказалась у верхней границы viewport (клампится в допустимый диапазон). Что передать recycler — Виджет, созданный forma_recycler_create . index — Индекс записи. Что вернёт true , если прокрутка применена. Технические подробности Момент действия Действует с текущего кадра, если recycler уже в дереве, иначе применяется при первом traversal.",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_scroll_to"
  },
  {
    "title": "forma_recycler_destroy",
    "text": "forma_recycler_destroy FORMA_API ⓘ bool forma_recycler_destroy(FormaWidget *recycler); Что делает Удаляет RecyclerView вместе с viewport, служебными виджетами и всеми экземплярами. Сам RecyclerView — обычный виджет дерева: работает и forma_widget_delete . Что передать recycler — Виджет, созданный forma_recycler_create . Что вернёт true , если RecyclerView удалён. Технические подробности Unbind unbind экземпляров при уничтожении не вызывается; подписки экземпляров освобождаются общим путём уничтожения дерева.",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_destroy"
  },
  {
    "title": "forma_recycler_item_set_height",
    "text": "forma_recycler_item_set_height FORMA_API ⓘ bool forma_recycler_item_set_height(FormaWidget *item, FormaMetric height); Что делает Задаёт явную высоту логической записи, отображаемой экземпляром item — корнем, полученным в bind() . Высота принадлежит логической записи, а не физическому widget'у: переиспользование экземпляра для другой записи её не наследует. Эффективная высота записи — по приоритету override > height_fn > default_item_height . Вызов разрешён в любой момент, включая bind() ; в create() , fill() и unbind() возвращает false . Что передать item — Корень привязанного экземпляра, как получен в bind() (не child, не сам RecyclerView, не pool-экземпляр без привязки). height — Конечная неотрицательная высота (unset-метрика — отказ). Что вернёт true , если высота записи применена; false — item не корень привязанного экземпляра, вызов из create() / fill() / unbind() либо значение недопустимо. Технические подробности Вызов из bind() Разрешён внутри bind() и колбэков RecyclerView: значение высоты применяется сразу, геометрия (позиции записей за диапазоном, scroll extent) — после завершения колбэка автоматически, без forma_recycler_refresh или повторного bind. В create() , fill() и unbind() вызов отклоняется ( false ). Жизненный цикл Override сохраняется при forma_recycler_refresh , forma_recycler_notify_changed и повторном bind (переиспользовании экземпляра той же записью) и отбрасывается вместе с записью: forma_recycler_notify_removed , усечение forma_recycler_set_count , уничтожение списка. Публичного механизма сброса override пока нет — он заменяется следующим set_height той же записи. Повторный вызов с той же высотой — no-op по геометрии. Прокрутка Изменение высоты записи выше верхней границы viewport сохраняет числовое значение scroll offset — видимый контент может сместиться визуально (scroll anchoring не выполняется). Ошибка false : item — не корень привязанного экземпляра, вызов из create() / fill() / unbind() , RecyclerView погибает, значение недопустимо (unset/NaN/бесконечность/отрицательное) либо выделение памяти не удалось — частичные изменения не применяются.",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_item_set_height"
  },
  {
    "title": "forma_recycler_item_get_height",
    "text": "forma_recycler_item_get_height FORMA_API ⓘ bool forma_recycler_item_get_height(const FormaWidget *item, float *out_height); Что делает Возвращает текущую высоту логической записи, отображаемой экземпляром item , — по цепочке приоритетов override > height_fn > default_item_height . Успешный forma_recycler_item_set_height виден здесь немедленно, включая вызов из bind() до завершения колбэка. Как и setter, разрешён внутри bind() ; в create() , fill() и unbind() возвращает false . Что передать item — Корень привязанного экземпляра, как получен в bind() . out_height — Выходная высота записи; NULL — отказ. Что вернёт true и высота в *out_height ; false , если item — не корень привязанного экземпляра. Технические подробности Источники Читает эффективную высоту записи: явный override из forma_recycler_item_set_height , затем height_fn , затем default_item_height ; после сдвигов записей (notify_inserted/notify_removed) высота следует за содержимым по текущему индексу записи. Ограничения вызова Как и setter, разрешён внутри bind() ; в create() , fill() и unbind() возвращает false .",
    "kind": "API",
    "url": "api-recycler.html#forma_recycler_item_get_height"
  },
  {
    "title": "RecyclerView",
    "text": "RecyclerView",
    "kind": "Раздел",
    "url": "api-recycler.html#api-recycler-title"
  },
  {
    "title": "forma_recycler.h",
    "text": "forma_recycler.h",
    "kind": "Раздел",
    "url": "api-recycler.html#header-forma_recycler"
  },
  {
    "title": "forma_screen_manager_create",
    "text": "forma_screen_manager_create FORMA_API ⓘ FormaScreenManager *forma_screen_manager_create(FormaWindow *window); Что делает Создаёт для окна менеджер переключаемых экранов. Что передать window — Окно, для которого создаётся объект. Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Проверка Для нулевого или недействительного указателя возвращается NULL .",
    "kind": "API",
    "url": "api-screens.html#forma_screen_manager_create"
  },
  {
    "title": "forma_screen_manager_destroy",
    "text": "forma_screen_manager_destroy FORMA_API ⓘ bool forma_screen_manager_destroy(FormaScreenManager *manager); Что делает Удаляет менеджер и его список экранов. Сами виджеты экранов остаются в окне. Что передать manager — Ранее созданный менеджер экранов. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-screens.html#forma_screen_manager_destroy"
  },
  {
    "title": "forma_screen_manager_register",
    "text": "forma_screen_manager_register FORMA_API ⓘ bool forma_screen_manager_register(FormaScreenManager *manager, const char *name, FormaWidget *layout_root); Что делает Добавляет экран под уникальным именем. Первый добавленный экран сразу становится активным. Что передать manager — Ранее созданный менеджер экранов. name — Непустое уникальное имя экрана. layout_root — Layout-контейнер экрана из того же окна, уже находящийся внутри пользовательского root. Что вернёт true , если экран зарегистрирован; false , если имя занято, контейнер не подходит, является Window root или памяти недостаточно. Технические подробности Условия Screen root должен быть уже добавлен в дерево, принадлежать тому же Window, поддерживать роль корневого контейнера (layout root), не совпадать с root окна и не принадлежать другому ScreenManager. Экраны одного manager должны быть детьми одного контейнера и образовывать непрерывную группу соседних элементов. Имя Имя копируется и должно быть непустым и уникальным внутри manager.",
    "kind": "API",
    "url": "api-screens.html#forma_screen_manager_register"
  },
  {
    "title": "forma_screen_manager_unregister",
    "text": "forma_screen_manager_unregister FORMA_API ⓘ bool forma_screen_manager_unregister(FormaScreenManager *manager, const char *name); Что делает Убирает имя и экран из менеджера, не удаляя сам виджет. Что передать manager — Ранее созданный менеджер экранов. name — Имя экрана; строка должна оставаться доступной до отмены регистрации или уничтожения менеджера. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-screens.html#forma_screen_manager_unregister"
  },
  {
    "title": "forma_screen_manager_switch",
    "text": "forma_screen_manager_switch FORMA_API ⓘ bool forma_screen_manager_switch(FormaScreenManager *manager, const char *name); Что делает Показывает экран с указанным именем и скрывает остальные. Во время отрисовки переключение завершается после текущего кадра. Что передать manager — Ранее созданный менеджер экранов. name — Имя экрана; строка должна оставаться доступной до отмены регистрации или уничтожения менеджера. Что вернёт true , если запрос принят; false , если выполнить его нельзя. Технические подробности Отложенное действие Во время кадра сохраняется последний запрошенный экран; видимость меняется после завершения обхода.",
    "kind": "API",
    "url": "api-screens.html#forma_screen_manager_switch"
  },
  {
    "title": "forma_screen_manager_get_active",
    "text": "forma_screen_manager_get_active FORMA_API ⓘ const char *forma_screen_manager_get_active(const FormaScreenManager *manager); Что делает Возвращает имя активного экрана. Если активного экрана нет, возвращает NULL . Что передать manager — Ранее созданный менеджер экранов. Что вернёт Имя активного экрана или NULL , если активного экрана нет либо менеджер недействителен. Технические подробности Время жизни Строка принадлежит manager и может стать недействительной после unregister или destroy.",
    "kind": "API",
    "url": "api-screens.html#forma_screen_manager_get_active"
  },
  {
    "title": "forma_popup_create",
    "text": "forma_popup_create FORMA_API ⓘ FormaPopup *forma_popup_create(FormaWindow *window, const FormaPopupConfig *config); Что делает Создаёт Popup-компонент — плавающую панель поверх основного дерева. Один тип покрывает popup, context menu ( forma_popup_open_at ) и модальный Dialog ( modal ). Панель закрыта до forma_popup_open . Что передать window — Окно, к которому привязывается панель; живёт до forma_popup_destroy . config — Начальные настройки ( FormaPopupConfig ); допустим NULL : тогда применяются значения по умолчанию. Что вернёт Указатель на созданный popup или NULL , если создать его не удалось. Технические подробности Владение Popup владеет поддеревом контента и уничтожает его в forma_popup_destroy ; владение не передаётся. Content host прикрепляется отдельным корнем дерева окна и главным traversal не обходится. Ошибка NULL возвращается при нулевом окне или нехватке памяти; дерево окна при отказе не меняется.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_create"
  },
  {
    "title": "forma_popup_get_content",
    "text": "forma_popup_get_content FORMA_API ⓘ FormaWidget *forma_popup_get_content(const FormaPopup *popup); Что делает Возвращает корневой Box контента панели (вертикальный, FILLxFILL). Дети добавляются forma_widget_add — контент состоит из обычных Forma-виджетов. Что передать popup — Popup, созданный forma_popup_create . Что вернёт Указатель на корневой Box контента или NULL . Технические подробности Время жизни Хост живёт до forma_popup_destroy вместе с всем поддеревом контента; уничтожать его forma_widget_destroy / forma_widget_delete не нужно.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_get_content"
  },
  {
    "title": "forma_popup_set_bounds",
    "text": "forma_popup_set_bounds FORMA_API ⓘ bool forma_popup_set_bounds(FormaPopup *popup, float x, float y, float width, float height); Что делает Задаёт позицию и размер панели в координатах клиентской области окна. С заданным anchor ( forma_popup_set_anchor ) x / y трактуются как смещение от bounds anchor-виджета, без — как абсолютные координаты. Что передать popup — Popup, созданный forma_popup_create . x , y — Позиция (абсолютная либо смещение от anchor). width , height — Размер панели. Что вернёт true , если bounds приняты. Технические подробности Условие открытия Панель открывается только после первого успешного set_bounds; forma_popup_open_at тоже требует предварительных размеров. Момент применения Значения читаются при открытии и в каждом кадре (смещение относительно anchor пересчитывается по свежим bounds).",
    "kind": "API",
    "url": "api-screens.html#forma_popup_set_bounds"
  },
  {
    "title": "forma_popup_set_anchor",
    "text": "forma_popup_set_anchor FORMA_API ⓘ bool forma_popup_set_anchor(FormaPopup *popup, const FormaWidget *anchor); Что делает Привязывает панель к виджету: позиция берётся из bounds anchor'а текущего кадра плюс последнее смещение forma_popup_set_bounds . Невидимый или удалённый anchor закрывает панель. Что передать popup — Popup, созданный forma_popup_create . anchor — Присоединённый виджет окна; NULL отвязывает (эквивалент forma_popup_clear_anchor ). Что вернёт true , если anchor принят. Технические подробности Момент чтения Bounds берутся traversal'а текущего кадра; до первого прохода anchor-виджета панель ждёт, а не позиционируется по нулям. Автозакрытие Удаление, отсоединение или скрытие anchor'а закрывает панель автоматически.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_set_anchor"
  },
  {
    "title": "forma_popup_clear_anchor",
    "text": "forma_popup_clear_anchor FORMA_API ⓘ bool forma_popup_clear_anchor(FormaPopup *popup); Что делает Отвязывает панель от anchor-виджета; последующие bounds трактуются как абсолютные координаты клиентской области. Что передать popup — Popup, созданный forma_popup_create . Что вернёт true , если anchor снят (отсутствие anchor'а — тоже успех). Технические подробности Проверка Для нулевого указателя возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_clear_anchor"
  },
  {
    "title": "forma_popup_set_placement_area",
    "text": "forma_popup_set_placement_area FORMA_API ⓘ bool forma_popup_set_placement_area(FormaPopup *popup, const FormaWidget *area); Что делает Ограничивает позиционирование панели bounds'ами виджета-области: у краёв области панель переворачивается и клампится внутрь, при нехватке места по оси ужимается размер, а переполневший контент остаётся доступным прокруткой. NULL возвращает поведение по умолчанию — границы окна. Что передать popup — Popup, созданный forma_popup_create . area — Виджет-область того же окна; NULL снимает область. Что вернёт true , если область принята. Технические подробности Пересчёт Позиция и размер пересчитываются в каждом кадре по свежим bounds области и anchor'а — resize, перемещение anchor'а и повторное открытие умещают панель заново. Когда задавать Для context menu — виджет, на котором меню вызывается; для anchored popup — контейнер, внутри которого панель должна оставаться. Без области anchored-панель позиционируется относительно anchor'а в пределах окна.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_set_placement_area"
  },
  {
    "title": "forma_popup_open",
    "text": "forma_popup_open FORMA_API ⓘ bool forma_popup_open(FormaPopup *popup); Что делает Открывает панель с текущими bounds/anchor. Модальный popup (Dialog) сбрасывает фокус, находящийся вне контента, и ограничивает Tab-порядок содержимым панели. Повторный open — no-op. Что передать popup — Popup, созданный forma_popup_create . Что вернёт true , если панель открыта (или была открыта). Технические подробности Условие Требуется хотя бы один успешный forma_popup_set_bounds ; иначе открытие отклоняется. Модальность Для modal -панели fullscreen-щит перехватывает click/hover/wheel вне панели, а основное дерево блокируется площадью панели.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_open"
  },
  {
    "title": "forma_popup_open_at",
    "text": "forma_popup_open_at FORMA_API ⓘ bool forma_popup_open_at(FormaPopup *popup, float x, float y); Что делает Открывает панель с origin в точке (x, y) и последними заданными размерами — sugar для context menu у курсора. Требует предварительного forma_popup_set_bounds . Что передать popup — Popup, созданный forma_popup_create . x , y — Точка открытия в координатах клиентской области (например, позиция из right-click-события ). Что вернёт true , если панель открыта. Технические подробности Типичное применение Context menu: close_on_outside_click + открытие в позиции курсора из события MOUSE_BUTTON_DOWN правой кнопки.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_open_at"
  },
  {
    "title": "forma_popup_close",
    "text": "forma_popup_close FORMA_API ⓘ bool forma_popup_close(FormaPopup *popup); Что делает Закрывает панель: содержимое и настройки сохраняются, повторный forma_popup_open показывает панель снова. Закрытие несуществующей панели — no-op с true . Что передать popup — Popup, созданный forma_popup_create . Что вернёт true , если панель закрыта (или была закрыта). Технические подробности Проверка Для нулевого указателя возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_close"
  },
  {
    "title": "forma_popup_is_open",
    "text": "forma_popup_is_open FORMA_API ⓘ bool forma_popup_is_open(const FormaPopup *popup); Что делает Сообщает, открыта ли панель в текущий момент, включая автоматические закрытия (удаление anchor'а, close_on_escape , клик вне панели). Что передать popup — Popup, созданный forma_popup_create . Что вернёт true , если панель открыта; для NULL — false . Технические подробности Момент истины Состояние меняется в момент автоматического закрытия кадра; чтение из callback отражает состояние на текущий шаг кадра.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_is_open"
  },
  {
    "title": "forma_popup_set_close_on_outside_click",
    "text": "forma_popup_set_close_on_outside_click FORMA_API ⓘ bool forma_popup_set_close_on_outside_click(FormaPopup *popup, bool value); Что делает Включает или выключает закрытие по клику вне открытой панели (MOUSE_DOWN; built-in press под кликом отменяется). Значение по умолчанию задаётся конфигом ( close_on_outside_click ). Что передать popup — Popup, созданный forma_popup_create . value — true — закрывать по клику вне панели. Что вернёт true , если настройка применена. Технические подробности Проверка Для нулевого указателя возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_set_close_on_outside_click"
  },
  {
    "title": "forma_popup_set_close_on_escape",
    "text": "forma_popup_set_close_on_escape FORMA_API ⓘ bool forma_popup_set_close_on_escape(FormaPopup *popup, bool value); Что делает Включает или выключает закрытие по KEY_DOWN Escape (SDLK_ESCAPE). Значение по умолчанию задаётся конфигом ( close_on_escape ). Что передать popup — Popup, созданный forma_popup_create . value — true — закрывать по Escape. Что вернёт true , если настройка применена. Технические подробности Проверка Для нулевого указателя возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_set_close_on_escape"
  },
  {
    "title": "forma_popup_destroy",
    "text": "forma_popup_destroy FORMA_API ⓘ bool forma_popup_destroy(FormaPopup *popup); Что делает Уничтожает popup: отписки окна, overlay и всё поддерево контента. Сама FormaWindow не уничтожается. Открытая панель закрывается. Что передать popup — Popup, созданный forma_popup_create . Что вернёт true , если popup уничтожен. Технические подробности Из callback Уничтожение поддерева контента откладывается до конца кадра (deferred), как и обычное удаление виджетов; unbind-логики нет — подписки экземпляров освобождаются общим путём.",
    "kind": "API",
    "url": "api-screens.html#forma_popup_destroy"
  },
  {
    "title": "Экраны и Popup",
    "text": "Экраны и Popup",
    "kind": "Раздел",
    "url": "api-screens.html#api-screens-title"
  },
  {
    "title": "forma_screen.h",
    "text": "forma_screen.h",
    "kind": "Раздел",
    "url": "api-screens.html#header-forma_screen"
  },
  {
    "title": "forma_popup.h",
    "text": "forma_popup.h",
    "kind": "Раздел",
    "url": "api-screens.html#header-forma_popup"
  },
  {
    "title": "forma_app_dir",
    "text": "forma_app_dir FORMA_API ⓘ const char *forma_app_dir(void); Что делает Возвращает каталог, из которого запущено приложение: абсолютный путь, UTF-8, заканчивается разделителем каталогов. На macOS — каталог Resources внутри .app bundle. Что передать Аргументов нет. Что вернёт Указатель, принадлежащий платформе: освобождать не требуется и запрещено, действителен всё время работы процесса. NULL — платформа не смогла определить путь. Технические подробности Поток Требуется активный runtime FormaGUI и вызов из потока-владельца (тот же гейт, что у остального UI API). Для буферов, которые освобождает приложение, есть отдельный forma_free — результат этой функции к ним не относится.",
    "kind": "API",
    "url": "api-system.html#forma_app_dir"
  },
  {
    "title": "forma_pref_dir",
    "text": "forma_pref_dir FORMA_API ⓘ char *forma_pref_dir(const char *org, const char *app); Что делает Возвращает каталог настроек приложения: уникальный для пользователя и пары (org, app), создаётся при необходимости. Windows: %APPDATA%\\<org>\\<app> ; Linux: ~/.local/share/<app> (XDG). Что передать org — имя организации; NULL или пустая строка — отказ. app — имя приложения; NULL или пустая строка — отказ. Что вернёт Строку, освобождаемую forma_free ; NULL — отказ (неверные аргументы, нехватка памяти, платформа не поддерживает). Технические подробности Владение Caller-owned: результат обязан быть освобождён forma_free , иначе утечка. Поток — только владелец runtime, несмотря на потокобезопасность самого forma_free.",
    "kind": "API",
    "url": "api-system.html#forma_pref_dir"
  },
  {
    "title": "forma_user_dir",
    "text": "forma_user_dir FORMA_API ⓘ const char *forma_user_dir(FormaUserFolder folder); Что делает Возвращает абсолютный путь к стандартному каталогу пользователя (UTF-8, заканчивается разделителем каталогов) по значению FormaUserFolder . Что передать folder — значение FormaUserFolder ; прочие значения отклоняются. Что вернёт Указатель, принадлежащий платформе: освобождать не требуется и запрещено, действителен всё время работы процесса. NULL — каталог недоступен на платформе, неизвестное значение либо отказ. Технические подробности Платформы Не на каждой платформе есть все каталоги: неподдерживаемый возвращается как NULL — проверяйте результат, а не полагайтесь на конкретное значение enum.",
    "kind": "API",
    "url": "api-system.html#forma_user_dir"
  },
  {
    "title": "forma_open_url",
    "text": "forma_open_url FORMA_API ⓘ bool forma_open_url(const char *url); Что делает Открывает URL/URI системным обработчиком: браузер для http(s), файловый менеджер для file:// и каталогов. Что передать url — строка URL/URI, UTF-8; передаётся платформе как есть. Что вернёт true при запуске обработчика (не факт загрузки); false — NULL /пустой URL либо платформа не поддерживает. Технические подробности Семантика успеха Успех означает запуск системного обработчика, но не результат его работы. Поток — только владелец runtime.",
    "kind": "API",
    "url": "api-system.html#forma_open_url"
  },
  {
    "title": "forma_free",
    "text": "forma_free FORMA_API ⓘ void forma_free(void *memory); Что делает Освобождает буферы, возвращённые FormaGUI как caller-owned: forma_pref_dir , forma_clipboard_get_text , forma_clipboard_get_data , forma_clipboard_get_mime_types . Что передать memory — указатель, ранее возвращённый одной из перечисленных функций; NULL безопасен (no-op). Что вернёт Ничего. Технические подробности Поток Единственная потокобезопасная функция этого заголовка: вызывается из любого потока. Передача указателя, который не был возвращён FormaGUI для освобождения, не определена — используйте только для caller-owned результатов.",
    "kind": "API",
    "url": "api-system.html#forma_free"
  },
  {
    "title": "forma_clipboard_set_text",
    "text": "forma_clipboard_set_text FORMA_API ⓘ bool forma_clipboard_set_text(const char *text); Что делает Записывает UTF-8 текст в системный буфер обмена. Что передать text — UTF-8 строка; NULL — отказ, пустая строка эквивалентна очистке текста. Что вернёт true при записи; false — NULL аргумент либо платформа не поддерживает. Технические подробности Поток SDL требует main thread: все функции буфера обмена требуют активного runtime FormaGUI и вызова из потока-владельца. Строка копируется при вызове.",
    "kind": "API",
    "url": "api-system.html#forma_clipboard_set_text"
  },
  {
    "title": "forma_clipboard_get_text",
    "text": "forma_clipboard_get_text FORMA_API ⓘ char *forma_clipboard_get_text(void); Что делает Читает UTF-8 текст из буфера обмена. Что передать Аргументов нет. Что вернёт Строку, освобождаемую forma_free . Пустая строка — буфер пуст либо отказ (различить можно через forma_clipboard_has_text ). Технические подробности Владение Caller-owned: результат освобождается forma_free , а не free() приложения — аллокатор может отличаться.",
    "kind": "API",
    "url": "api-system.html#forma_clipboard_get_text"
  },
  {
    "title": "forma_clipboard_has_text",
    "text": "forma_clipboard_has_text FORMA_API ⓘ bool forma_clipboard_has_text(void); Что делает Возвращает true , если буфер обмена содержит непустой текст. Что передать Аргументов нет. Что вернёт Признак наличия текста. Технические подробности Смысл Позволяет отличить «пусто/отказ» от «пустая строка» при чтении forma_clipboard_get_text .",
    "kind": "API",
    "url": "api-system.html#forma_clipboard_has_text"
  },
  {
    "title": "forma_clipboard_set_data",
    "text": "forma_clipboard_set_data FORMA_API ⓘ bool forma_clipboard_set_data(FormaClipboardDataCallback callback, FormaClipboardCleanupCallback cleanup, void *userdata, const char *const *mime_types, size_t mime_type_count); Что делает Публикует данные произвольного MIME-типа лениво (SDL-модель): сами данные при записи не передаются — их отдаёт FormaClipboardDataCallback , когда внешнее приложение запрашивает тип. Что передать callback — отдача данных по запросу; NULL — отказ. cleanup — FormaClipboardCleanupCallback : освобождение буфера при очистке/замене/завершении runtime. userdata — контекст, передаётся обоим callback'ам без копирования. mime_types — список MIME-типов; пустой список — отказ. mime_type_count — число типов в списке. Что вернёт true при успешной публикации; false — отказ ( NULL callback, пустой список mime_types, платформа не поддерживает). Технические подробности Единственность Активен один набор данных: повторный set_data или forma_clipboard_clear_data заменяет предыдущий (cleanup предыдущего вызывается). Владение callback/cleanup/mime_types не копируются — набор должен оставаться действительным до cleanup. Поток callback'ов — только владелец runtime.",
    "kind": "API",
    "url": "api-system.html#forma_clipboard_set_data"
  },
  {
    "title": "forma_clipboard_clear_data",
    "text": "forma_clipboard_clear_data FORMA_API ⓘ bool forma_clipboard_clear_data(void); Что делает Снимает публикацию данных собственного приложения с буфера обмена. Текст, записанный forma_clipboard_set_text , снимается той же функцией. Что передать Аргументов нет. Что вернёт true при очистке; false — платформа не поддерживает либо публиковать было нечего. Технические подробности Cleanup При очистке синхронно вызывается FormaClipboardCleanupCallback активного набора: по нему приложение освобождает свои данные.",
    "kind": "API",
    "url": "api-system.html#forma_clipboard_clear_data"
  },
  {
    "title": "forma_clipboard_get_data",
    "text": "forma_clipboard_get_data FORMA_API ⓘ void *forma_clipboard_get_data(const char *mime_type, size_t *size); Что делает Читает данные запрошенного MIME-типа из буфера обмена; размер записывается в *size (для текстовых данных терминатор не включён в size, но данные завершены NUL). Что передать mime_type — строка MIME-типа, например \"text/plain;charset=utf-8\" . size — выходной размер в байтах; может быть NULL . Что вернёт Буфер, освобождаемый forma_free ; NULL — mime-типа нет либо отказ. Технические подробности Провайдер Если данные публикует собственное приложение, чтение синхронно вызывает FormaClipboardDataCallback в потоке-владельце и копирует результат.",
    "kind": "API",
    "url": "api-system.html#forma_clipboard_get_data"
  },
  {
    "title": "forma_clipboard_has_data",
    "text": "forma_clipboard_has_data FORMA_API ⓘ bool forma_clipboard_has_data(const char *mime_type); Что делает Возвращает true , если буфер обмена содержит данные указанного MIME-типа. Что передать mime_type — строка MIME-типа; NULL — отказ. Что вернёт Признак наличия данных. Технические подробности Список типов Доступные типы целиком перечисляет forma_clipboard_get_mime_types .",
    "kind": "API",
    "url": "api-system.html#forma_clipboard_has_data"
  },
  {
    "title": "forma_clipboard_get_mime_types",
    "text": "forma_clipboard_get_mime_types FORMA_API ⓘ char **forma_clipboard_get_mime_types(size_t *count); Что делает Возвращает список MIME-типов, доступных в буфере обмена, завершённый NULL-элементом. Что передать count — выходное число типов без терминатора; может быть NULL . Что вернёт Одна аллокация (массив и строки в одном блоке), освобождается одним forma_free ; NULL — буфер пуст либо отказ. Технические подробности Владение Caller-owned: освобождается ровно одним вызовом forma_free — обходить строки отдельными free нельзя, они в том же блоке.",
    "kind": "API",
    "url": "api-system.html#forma_clipboard_get_mime_types"
  },
  {
    "title": "forma_window_show_file_dialog",
    "text": "forma_window_show_file_dialog FORMA_API ⓘ bool forma_window_show_file_dialog(FormaWindow *window, const FormaFileDialogConfig *config); Что делает Запускает нативный диалог выбора файла/каталога и немедленно возвращается: результат доставляется в FormaFileDialogCallbackFn позже, в UI-потоке (в начале очереди задач следующего forma_window_render , как forma_window_post ). Что передать window — окно, к которому привязывается диалог. config — конфигурация FormaFileDialogConfig : режим FormaFileDialogKind , заголовок, фильтры, множественный выбор и callback; строки копируются при вызове. Что вернёт true , если диалог запущен (результат придёт в callback, включая платформенный отказ — files == NULL ); false — немедленный отказ: NULL window/config/callback, неизвестный kind, пустые name/pattern фильтров, окно уничтожается, OOM (callback не вызывается). Технические подробности Поток Только поток-владелец runtime. Во время render/callback открытие диалога разрешено — результат придёт в последующем кадре. Время жизни Диалог переживает скрытие окна ( forma_window_hide ). Уничтожение окна до завершения диалога безопасно: пользовательский callback после destroy не вызывается, ресурсы освобождаются автоматически.",
    "kind": "API",
    "url": "api-system.html#forma_window_show_file_dialog"
  },
  {
    "title": "forma_window_tray_create",
    "text": "forma_window_tray_create FORMA_API ⓘ FormaTray *forma_window_tray_create(FormaWindow *window, const FormaTrayConfig *config); Что делает Создаёт tray, привязанный к окну: иконку в области уведомлений и плоское меню пунктов (подменю — расширение на будущее). Что передать window — окно-владелец. config — конфигурация FormaTrayConfig : путь иконки, tooltip, пункты FormaTrayEntryConfig ; строки читаются только во время вызова (SDL копирует label/tooltip). Что вернёт Указатель на FormaTray или NULL при отказе: NULL window/config, окно уничтожается, во время render/callback, неизвестный type пункта, пустой label у BUTTON/CHECKBOX, OOM, отсутствие tray-поддержки платформы. Технические подробности Владение Иконка и меню принадлежат Window: уничтожаются вместе с окном ( forma_window_destroy ); явное forma_tray_destroy разрешено в любой момент. Поток Только поток-владелец runtime. Клик по пункту доставляется не синхронно: SDL callback переводится в задачу и выполняется в начале очереди задач следующего forma_window_render ( FormaTrayEntryCallbackFn ).",
    "kind": "API",
    "url": "api-system.html#forma_window_tray_create"
  },
  {
    "title": "forma_tray_destroy",
    "text": "forma_tray_destroy FORMA_API ⓘ void forma_tray_destroy(FormaTray *tray); Что делает Уничтожает tray немедленно: SDL-иконка снимается. Что передать tray — созданный FormaTray ; NULL безопасно. Что вернёт Ничего. Технические подробности Ожидающие доставки Выполненные задачи с этим tray завершаются, не начатые — отбрасываются: callback, который уже поставлен в очередь, вызывается с живым указателем (платформенные операции по нему отклоняются). Контракт указателя После уничтожения указатель невалиден (контракт free) — повторный destroy или обращение не определены. Поток — только владелец runtime.",
    "kind": "API",
    "url": "api-system.html#forma_tray_destroy"
  },
  {
    "title": "forma_tray_entry_set_checked",
    "text": "forma_tray_entry_set_checked FORMA_API ⓘ bool forma_tray_entry_set_checked(FormaTray *tray, uint32_t entry_id, bool checked); Что делает Меняет состояние отметки checkbox-пункта меню tray. Что передать tray — созданный FormaTray . entry_id — индекс пункта в массиве конфигурации. checked — новое состояние отметки. Что вернёт true при изменении; false — неверный entry_id , пункт не CHECKBOX (для не-checkbox всегда false ), NULL tray либо поток не владелец. Технические подробности Клик Актуальное состояние отметки передаётся обработчику клика ( FormaTrayEntryCallbackFn.checked ).",
    "kind": "API",
    "url": "api-system.html#forma_tray_entry_set_checked"
  },
  {
    "title": "forma_tray_entry_set_enabled",
    "text": "forma_tray_entry_set_enabled FORMA_API ⓘ bool forma_tray_entry_set_enabled(FormaTray *tray, uint32_t entry_id, bool enabled); Что делает Меняет активность пункта меню tray. Что передать tray — созданный FormaTray . entry_id — индекс пункта в массиве конфигурации. enabled — новое состояние активности. Что вернёт true при изменении; false — неверный entry_id , пункт — SEPARATOR, NULL tray либо поток не владелец. Технические подробности Поток Только поток-владелец runtime; разрешено из callback доставки клика самого tray.",
    "kind": "API",
    "url": "api-system.html#forma_tray_entry_set_enabled"
  },
  {
    "title": "forma_version",
    "text": "forma_version FORMA_API ⓘ uint32_t forma_version(void); Что делает Возвращает версию загруженной библиотеки в упакованном виде (major << 16) | (minor << 8) | patch . Что передать Аргументов нет. Что вернёт Упакованный номер версии загруженной библиотеки; для сборки 1.0.1 совпадает с FORMA_VERSION . Технические подробности Проверка совместимости Сравнивайте с FORMA_VERSION из заголовков, с которыми собран потребитель: несовпадение major означает несовместимый ABI, отличный patch — сборку с исправлениями. Макросы FORMA_VERSION_* описывают заголовки, forma_version() — фактическую библиотеку.",
    "kind": "API",
    "url": "api-system.html#forma_version"
  },
  {
    "title": "forma_version_string",
    "text": "forma_version_string FORMA_API ⓘ const char *forma_version_string(void); Что делает Возвращает строку версии библиотеки, например \"1.0.1\" . Что передать Аргументов нет. Что вернёт Статическую строку с версией загруженной библиотеки; освобождать её не нужно, указатель живёт всё время работы процесса. Технические подробности Назначение Строка формируется из FORMA_VERSION_MAJOR.MINOR.PATCH той библиотеки, которая реально загружена, — для логов и диалогов «о программе». Для программного сравнения используйте forma_version .",
    "kind": "API",
    "url": "api-system.html#forma_version_string"
  },
  {
    "title": "Система и ОС",
    "text": "Система и ОС",
    "kind": "Раздел",
    "url": "api-system.html#api-system-title"
  },
  {
    "title": "forma_system.h",
    "text": "forma_system.h",
    "kind": "Раздел",
    "url": "api-system.html#header-forma_system"
  },
  {
    "title": "forma_clipboard.h",
    "text": "forma_clipboard.h",
    "kind": "Раздел",
    "url": "api-system.html#header-forma_clipboard"
  },
  {
    "title": "forma_dialog.h",
    "text": "forma_dialog.h",
    "kind": "Раздел",
    "url": "api-system.html#header-forma_dialog"
  },
  {
    "title": "forma_tray.h",
    "text": "forma_tray.h",
    "kind": "Раздел",
    "url": "api-system.html#header-forma_tray"
  },
  {
    "title": "forma_version.h",
    "text": "forma_version.h",
    "kind": "Раздел",
    "url": "api-system.html#header-forma_version"
  },
  {
    "title": "FormaBool value type",
    "text": "FormaBool value type typedef struct { bool value; bool set; } FormaBool; Зачем Логические поля конфигураций: scrollable , disabled , checked , read_only , select_all_on_focus . Как задать forma_bool(true) и forma_bool(false) — оба значения задаются явно; проверка задания — forma_bool_is_set . «Не задано» (FormaBool){0} . При create даёт false (это default для всех перечисленных полей), при set сохраняет текущее значение. Подвох Проверить «не задано» можно только по set : value == false само по себе ничего не означает.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaBool"
  },
  {
    "title": "FormaFloat value type",
    "text": "FormaFloat value type typedef struct { float value; bool set; } FormaFloat; Зачем Числовые поля состояний: min , max , value , step у Slider и Progress. Как задать forma_float(0.0f) ; проверка — forma_float_is_set . Ограничения Значение должно быть конечным. Slider требует max > min и step > 0 ; Progress — max > min . value вне диапазона ограничивается им, а не отбрасывается. «Не задано» значения по умолчанию: Slider — min 0, max 1, value 0, step 0.01; Progress — min 0, max 1, value 0.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaFloat"
  },
  {
    "title": "FormaMetric value type",
    "text": "FormaMetric value type typedef struct { float value; bool set; } FormaMetric; Зачем Одномерные меры в логических GUI-пикселях: padding, spacing, radius, thickness, размеры thumb, indicator, item. Как задать forma_metric(12.0f) ; проверка — forma_metric_is_set . Ограничения Всегда конечное число. Большинство метрик — неотрицательные ( ≥ 0 , ноль разрешён). Строго положительны: dash_length Separator, indicator_size и item_height Spinner, thumb_width и thumb_height Slider. Конкретику см. в описании поля на странице виджета. «Не задано» Если поле не задано, виджет оставляет своё встроенное значение по умолчанию — оно не всегда ноль: Box, Float и Label — 0; Button — border 1, padding 2×2, radius 0; Input — border 1, padding 10×4, cursor_width 4, radius 0; Separator — thickness 1, dash_length 6, gap_length 4; Checkbox — indicator_size 18, mark_inset 4, radius 0; Switch — radius 11, thumb_padding 3; Slider и Progress — track_height 4, radius 4, у Slider дополнительно thumb 16×16, thumb_radius 8, thumb_border_width 0; Spinner — border_width 1, padding 12×7, radius 7, indicator_size 12, indicator_spacing 8, popup_border_width 1, popup_padding 4, popup_offset 4, popup_radius 7, item_height 28, item_padding_x 10, item_spacing 1, item_radius 5. Значения полей по умолчанию перечислены на странице конфигураций .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaMetric"
  },
  {
    "title": "FormaPadding value type",
    "text": "FormaPadding value type typedef struct { float top, right, bottom, left; bool set; } FormaPadding; Зачем Четырёхсторонние отступы контейнеров: поле padding в FormaBoxConfig и FormaFloatConfig . Каждая сторона — логические GUI-пиксели. Как задать forma_padding(v) — все четыре стороны; forma_padding_xy(x, y) — горизонтали (left и right = x) и вертикали (top и bottom = y); forma_padding_trbl(t, r, b, l) — четыре стороны в порядке top, right, bottom, left; проверка — forma_padding_is_set . Ограничения Все стороны — конечные числа ≥ 0 ; NaN и бесконечность недопустимы. Горизонтальная вставка = left + right, вертикальная = top + bottom; реальные позиции детей учитывают именно left и top, а не половину суммарного отступа. «Не задано» (FormaPadding){0} — поле не задано: при set() текущий отступ сохраняется, при create() действует default 0. Любая фабрика выставляет set = true на всю структуру, а не на отдельные стороны. Геометрия отступов в контейнерах: Конфигурации Box и Float .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaPadding"
  },
  {
    "title": "FormaSpacing value type",
    "text": "FormaSpacing value type typedef struct { float x, y; bool set; } FormaSpacing; Зачем Зазор между соседними видимыми детьми Box по главной оси: x — горизонтальный Box, y — вертикальный Box. Поле spacing в FormaBoxConfig . Это не margin: пространство расходуется только между детьми. Как задать forma_spacing(v) — оба компонента сразу; forma_spacing_xy(x, y) — раздельно; проверка — forma_spacing_is_set . Ограничения Оба компонента — конечные числа ≥ 0 ; NaN и бесконечность недопустимы. Активен только компонент главной оси: вертикальный Box читает y , горизонтальный — x ; второй компонент на раскладку не влияет и в intrinsic-размер родителя не входит. «Не задано» (FormaSpacing){0} — поле не задано: при set() текущий интервал сохраняется, при create() действует default 0.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaSpacing"
  },
  {
    "title": "FormaColor value type",
    "text": "FormaColor value type typedef struct { uint8_t r, g, b, a; bool set; } FormaColor; Как задать forma_rgb(r,g,b) — альфа 255; forma_rgba(r,g,b,a) — все каналы вручную; проверка — forma_color_is_set . Каналы принимают значения 0…255. «Не задано» ≠ прозрачный (FormaColor){0} — поле не задано. forma_rgba(0,0,0,0) — явно назначен полностью прозрачный чёрный: виджет нарисует этот фон, просто он не виден, тогда как «не задано» означает fallback на default оформления. Снятие override только через *_clear_* ; см. forma_button_clear_text_color и аналоги.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaColor"
  },
  {
    "title": "FormaSize value type",
    "text": "FormaSize value type typedef struct { FormaSizeMode mode; float value; bool set; } FormaSize; Зачем Правило вычисления одной оси размера виджета: width и height в конфигурациях всех 12 виджетов. Как задать forma_size_auto() , forma_size_fill() , forma_size_fixed() , forma_size_percent() ; проверка — forma_size_is_set . Ограничения FIXED и PERCENT требуют конечного value ≥ 0 (ноль допустим — видимая область нулевого размера; доля больше 1 разрешена). Для AUTO и FILL поле value не читается. Важный нюанс У FormaSize нет значения «UNSET» в mode : нулевая инициализация даёт {FORMA_SIZE_AUTO, 0.0f, false} . Поэтому «не задано» и «явно AUTO» различаются только флагом set : при set() нулевая структура ничего не меняет, а forma_size_auto() сбрасывает виджет на авторазмер. Поведение режимов в контейнерах: FormaSizeMode и главная и поперечная оси .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaSize"
  },
  {
    "title": "FormaPos value type",
    "text": "FormaPos value type typedef struct { FormaPosMode mode; float value; bool set; } FormaPos; Зачем Позиционный hint виджета по одной оси относительно внутренней области родителя. Две такие оси принимает forma_widget_set_position ; у Float обе оси свободны, у Box читается только поперечная. Как задать forma_pos_px() , forma_pos_percent() , forma_pos_center() , forma_pos_end() ; проверка — forma_pos_is_set . Нулевая структура (FormaPos){0} означает «позиция не задана» и разрешается в 0 . Ограничения Значение должно быть конечным; NaN и бесконечность делают позицию недопустимой, и forma_widget_set_position вернёт false . Отрицательные величины разрешены. Для PX/PERCENT точку виджета, попадающую в разрешённую координату, задаёт пивот ; CENTER и END несут собственные фиксированные якоря и пивот игнорируют. Важный нюанс Размер и позиция независимы: FormaPos не меняет ни выделенный размер виджета, ни intrinsic-размер родителя. Позиция хранится в самом child и переживает forma_widget_detach / forma_widget_attach . Формулы разрешения и разбор case'ов: позиции в руководстве по компоновке .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaPos"
  },
  {
    "title": "FormaSizeMode enum",
    "text": "FormaSizeMode enum Используется в FormaSize . Значения (UNSET отсутствует): FORMA_SIZE_AUTO Размер по содержимому (intrinsic-размер): для Label и Button — ширина и высота текста с padding; для Box — сумма детей по главной оси и максимум по поперечной, плюс spacing и padding; для Float — максимум ширин и максимум высот детей плюс 2·padding (его координаты детей в измерении не участвуют). В Box по главной оси AUTO резервирует ровно измеряемую величину; по поперечной — виджет получает собственную ширину и центрируется, если для него не задана позиция. FORMA_SIZE_FILL Занять свободное место. Смысл зависит от оси и контейнера: в Box по главной оси FILL делит положительный остаток между всеми FILL-детьми пропорционально их весам (по умолчанию 1 — поровну), а если остатка нет, размер становится 0; по поперечной оси FILL забирает всю поперечную область. В Float FILL по любой оси равен всей доступной области контейнера и не уменьшается координатой ребёнка — позиция только сдвигает прямоугольник, при необходимости за clip. Корневой контейнер Window получает всю клиентскую область независимо от его width / height . FORMA_SIZE_FIXED Фиксированный размер в логических GUI-пикселях из поля value . Допущены конечные значения ≥ 0 ; отрицательное или бесконечное значение делает конфигурацию недопустимой. FORMA_SIZE_PERCENT Доля доступной области контейнера по этой оси: value · A , где A — доступный размер (у Box по главной оси — область до вычета содержимого, по поперечной — поперечная область, в Float — вся внутренняя область). Диапазон сверху не навязан: 1.5 — полторы области; отрицательная доля недопустима ( value ≥ 0 , как у FIXED — forma_validate_internal.h:18-28 ). При измерении виджет вносит 0 в intrinsic-размер родителя — как FILL. Ограничения min / max применяются после вычисления доли. Веса не действуют: это не FILL-ребёнок.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaSizeMode"
  },
  {
    "title": "FormaPosMode enum",
    "text": "FormaPosMode enum Используется в FormaPos . Значения (UNSET отсутствует): FORMA_POS_PX Начало виджета смещено на value логических пикселей от соответствующего края внутренней области родителя: x итог = value . Отрицательное значение законно и уводит виджет за край; с заданным пивотом в этой точке стоит не начало, а точка пивота виджета. FORMA_POS_PERCENT Начало виджета — доля от размера области: x итог = value · A , где A — доступный размер родителя по этой оси. Диапазон 0..1 не навязывается: 1.5 — это 150 % области; с пивотом сдвигается на −pivot · S . FORMA_POS_CENTER Центр виджета ставится в долю области: x итог = value · A − S / 2 , где S — собственный размер виджета по этой оси. forma_pos_center(0.5f) — классическое центрирование; Box использует именно этот вариант как default для поперечной оси. FORMA_POS_END Виджет прижимается к концу области с отступом: x итог = A − value − S . value — расстояние между краем ребёнка и краем области (0 — вплотную). Пивот виджета игнорируется: якорится именно конец, независимо от forma_widget_set_pivot . Как A и S появляются в раскладке: позиции ; проверка значения — forma_pos_is_set .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaPosMode"
  },
  {
    "title": "FormaTextOverflow enum",
    "text": "FormaTextOverflow enum Поле overflow в Label и Button. Значения: FORMA_TEXT_OVERFLOW_UNSET Не задано; default — CLIP . FORMA_TEXT_OVERFLOW_CLIP Текст обрезается по границе области, без знака переполнения. FORMA_TEXT_OVERFLOW_ELLIPSIS При переполнении в конец подставляется многоточие; буфер многоточия виджет выделяет сам (текст + 4 символа). FORMA_TEXT_OVERFLOW_WRAP Построчный перенос по словам (разделитель — пробел) в Label: строки, не влезающие по ширине, переносятся; строки за нижней границей области не рисуются. \\n в этом режиме переносом не считается. Высота Label обязана вмещать желаемое число строк. Поддерживается только Label; Button такое значение отклоняет. FORMA_TEXT_OVERFLOW_VISIBLE Объявлено, но не поддерживается — отклоняется валидаторами Label и Button. См. известные проблемы .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaTextOverflow"
  },
  {
    "title": "FormaTextAlign enum",
    "text": "FormaTextAlign enum Горизонтальное выравнивание текста внутри Label (поле alignment ): FORMA_TEXT_ALIGN_UNSET default — LEFT. FORMA_TEXT_ALIGN_LEFT Текст у левой границы области содержимого с учётом padding_x . FORMA_TEXT_ALIGN_CENTER Текст по горизонтали центрируется. FORMA_TEXT_ALIGN_RIGHT Текст прижимается к правой границе. Не путать с FormaButtonAlign и FormaSpinnerAlign : это отдельные типы, хотя набор значений совпадает.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaTextAlign"
  },
  {
    "title": "FormaTextVerticalAlign enum",
    "text": "FormaTextVerticalAlign enum Вертикальное выравнивание текста в Label (поле vertical_alignment ): FORMA_TEXT_VERTICAL_ALIGN_UNSET default — MIDDLE. FORMA_TEXT_VERTICAL_ALIGN_TOP Текст у верхнего края области. FORMA_TEXT_VERTICAL_ALIGN_MIDDLE Текст по вертикали центрируется. FORMA_TEXT_VERTICAL_ALIGN_BOTTOM Текст у нижнего края.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaTextVerticalAlign"
  },
  {
    "title": "FormaButtonAlign enum",
    "text": "FormaButtonAlign enum Горизонтальное выравнивание надписи кнопки (поле alignment ): FORMA_BUTTON_ALIGN_UNSET default — CENTER. FORMA_BUTTON_ALIGN_LEFT Надпись у левого края области содержимого кнопки. FORMA_BUTTON_ALIGN_CENTER Надпись по центру. FORMA_BUTTON_ALIGN_RIGHT Надпись у правого края. Вертикального выравнивания у Button нет: текст всегда по середине высоты.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaButtonAlign"
  },
  {
    "title": "FormaSpinnerAlign enum",
    "text": "FormaSpinnerAlign enum Выравнивание текущей строки (или placeholder) в закрывающей части Spinner (поле alignment ): FORMA_SPINNER_ALIGN_UNSET default — LEFT. FORMA_SPINNER_ALIGN_LEFT Текст прижат к левому краю текстовой области, индикатор — справа от неё. FORMA_SPINNER_ALIGN_CENTER Текст центрируется в доступной текстовой области; сдвиг применяется, только если область шире текста. FORMA_SPINNER_ALIGN_RIGHT Текст прижимается к правому краю, индикатор стрелки остаётся справа от него.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaSpinnerAlign"
  },
  {
    "title": "FormaInputFilter enum",
    "text": "FormaInputFilter enum Фильтр вводимых символов Input (поле filter ). Проверка пропускает TEXT…HEXADECIMAL; UNSET при create даёт TEXT. FORMA_INPUT_FILTER_UNSET «Не менять» при set() ; при create() — TEXT. FORMA_INPUT_FILTER_TEXT Ограничений по символам нет (фильтр пропускает всё); действует только max_length . FORMA_INPUT_FILTER_ASCII Отклоняются символы с кодом больше 128. Символы 0…128, включая управляющие, допускаются. FORMA_INPUT_FILTER_INTEGER Разрешены 0 – 9 и - . Знак не проверяется на позицию и количество, так что строка вида --1 или - возможна; число парсится приложением. FORMA_INPUT_FILTER_DECIMAL Разрешены цифры, - и . . Точка не обязана быть единственной: фильтр посимвольный и не анализирует структуру числа. FORMA_INPUT_FILTER_HEXADECIMAL Разрешены 0 – 9 , a – f , A – F ; префикс 0x вводить нельзя. Названия INTEGER и DECIMAL не обещают целость или корректную десятичную дробь — это посимвольные наборы. Подробности: известные проблемы .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaInputFilter"
  },
  {
    "title": "FormaInputCaret enum",
    "text": "FormaInputCaret enum Визуальный стиль каретки Input (поле caret ). Стиль не влияет на логику редактирования: вставка, замена, выделение и автопрокрутка работают одинаково в обоих режимах. FORMA_INPUT_CARET_UNSET «Не менять» при set() ; при create() — LINE. FORMA_INPUT_CARET_LINE Тонкая вертикальная линия шириной cursor_width и высотой строки текста. Стиль по умолчанию. FORMA_INPUT_CARET_BLOCK Прямоугольный курсор по ширине символа с инверсией цвета глифа под курсором. Поле конфигурации: Input .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaInputCaret"
  },
  {
    "title": "FormaImageFit enum",
    "text": "FormaImageFit enum Как изображение вписывается в область виджета (поле fit ): FORMA_IMAGE_FIT_UNSET default — CONTAIN. FORMA_IMAGE_FIT_FILL Растягивает изображение по обеим осям на всю область; пропорции не сохраняются. FORMA_IMAGE_FIT_CONTAIN Масштаб сохраняется, изображение целиком помещается в область; свободное место распределяется по выравниванию. FORMA_IMAGE_FIT_COVER Масштаб сохраняется, но изображение заполняет область целиком, а лишнее обрезается. FORMA_IMAGE_FIT_NONE Без масштабирования: изображение рисуется в пикселях источника и обрезается по границе области. FORMA_IMAGE_FIT_SCALE_DOWN Как CONTAIN, но без увеличения: если источник меньше области, он рисуется в своём исходном размере. Если одна ось AUTO, а вторая FIXED, виджет сохраняет пропорции источника; см. Image .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaImageFit"
  },
  {
    "title": "FormaImageHorizontalAlign enum",
    "text": "FormaImageHorizontalAlign enum FORMA_IMAGE_HORIZONTAL_ALIGN_UNSET default — CENTER. FORMA_IMAGE_HORIZONTAL_ALIGN_LEFT Отображаемая часть прижата к левому краю области. FORMA_IMAGE_HORIZONTAL_ALIGN_CENTER Центрируется по горизонтали. FORMA_IMAGE_HORIZONTAL_ALIGN_RIGHT Прижата к правому краю. Смысл имеет только когда отрисовываемое изображение уже области, то есть при CONTAIN, NONE и SCALE_DOWN.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaImageHorizontalAlign"
  },
  {
    "title": "FormaImageVerticalAlign enum",
    "text": "FormaImageVerticalAlign enum FORMA_IMAGE_VERTICAL_ALIGN_UNSET default — MIDDLE. FORMA_IMAGE_VERTICAL_ALIGN_TOP Верх области. FORMA_IMAGE_VERTICAL_ALIGN_MIDDLE Центр по вертикали. FORMA_IMAGE_VERTICAL_ALIGN_BOTTOM Низ области.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaImageVerticalAlign"
  },
  {
    "title": "FormaBoxDirection enum",
    "text": "FormaBoxDirection enum Направление раскладки детей Box. UNSET отсутствует — «не задано» выражено через FormaBoxDirectionValue.set . Значения: FORMA_BOX_VERTICAL default. Дети идут столбцом: главная ось — высота, поперечная — ширина. FORMA_BOX_HORIZONTAL Дети идут строкой: главная ось — ширина, поперечная — высота. Смена направления меняет, какая ось является главной, а значит и поведение FILL у всех детей.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaBoxDirection"
  },
  {
    "title": "FormaSeparatorStyle enum",
    "text": "FormaSeparatorStyle enum FORMA_SEPARATOR_STYLE_UNSET default — SOLID. FORMA_SEPARATOR_STYLE_SOLID Сплошная линия толщиной thickness . FORMA_SEPARATOR_STYLE_DASHED Штрихи длиной dash_length с промежутками gap_length . FORMA_SEPARATOR_STYLE_DOTTED Квадратные точки со стороной min(thickness, длина) и промежутком gap_length ; dash_length игнорируется. Узор не рисуется, если длина линии или толщина равны нулю; если thickness больше поперечного размера, он ограничивается им.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaSeparatorStyle"
  },
  {
    "title": "FormaSeparatorOrientation enum",
    "text": "FormaSeparatorOrientation enum FORMA_SEPARATOR_ORIENTATION_UNSET default — HORIZONTAL. FORMA_SEPARATOR_HORIZONTAL Горизонтальная линия: intrinsic-размер — ширина 0 (то есть FILL по умолчанию не даёт ширины), высота равна thickness . FORMA_SEPARATOR_VERTICAL Вертикальная линия: ширина равна thickness , высота 0. Чтобы линия была видна, задайте хотя бы одну ось через FIXED или FILL .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaSeparatorOrientation"
  },
  {
    "title": "FormaEffectType enum",
    "text": "FormaEffectType enum Поле type в FormaEffect . Значений два, variant *_UNSET отсутствует: «поле не менять» выражает FormaEffects.set , а не отдельный перечислитель. FORMA_EFFECT_NONE Нулевое значение перечисления и единственное, которое ни к чему не обязывает. Переданное как единственный элемент списка ( count == 1 ) оно делает конфигурацию недопустимой: валидация принимает только FORMA_EFFECT_GAUSS_BACKDROP . Чтобы удалить уже назначенный эффект, нужен forma_effects_clear() , а не это значение. FORMA_EFFECT_GAUSS_BACKDROP Гауссово размытие фона: размывается та область кадра, которая была нарисована до этого виджета, то есть содержимое с более низким z-порядком. Радиус берётся из value.gauss_backdrop.radius и задаётся в логических GUI-пикселях.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaEffectType"
  },
  {
    "title": "FormaUIKind enum",
    "text": "FormaUIKind enum Вид узла декларативного описания ( FormaUINode.kind ). Каждому значению соответствует свой дескриптор FormaUI<Kind>Node в union и свой макрос FUI_* ; COMPONENT строит содержимое через компонент-функцию , а не через дескриптор виджета. FORMA_UI_NONE Не указан. В FormaUIResult.kind означает «вне контекста ошибки» (например, отказ по NULL-аргументам). FORMA_UI_BOX Контейнер Box ( .box , макрос FUI_BOX ). Единственный допустимый корень forma_ui_build вместе с FLOAT. FORMA_UI_FLOAT Контейнер FloatLayout ( .fbox , макрос FUI_FLOAT ). FORMA_UI_LABEL Метка Label ( .label , макрос FUI_LABEL ). Детей не принимает: поддерево под ней — ошибка FORMA_UI_ERR_ADD . FORMA_UI_BUTTON Кнопка Button ( .button , макрос FUI_BUTTON ). FORMA_UI_INPUT Поле ввода Input ( .input , макрос FUI_INPUT ). FORMA_UI_CHECKBOX Флажок Checkbox ( .checkbox , макрос FUI_CHECKBOX ). FORMA_UI_SWITCH Переключатель Switch ( .switch_cfg , макрос FUI_SWITCH ). FORMA_UI_SLIDER Ползунок Slider ( .slider , макрос FUI_SLIDER ). FORMA_UI_SPINNER Счётчик Spinner ( .spinner , макрос FUI_SPINNER ). FORMA_UI_PROGRESS Индикатор прогресса Progress ( .progress , макрос FUI_PROGRESS ). FORMA_UI_IMAGE Изображение Image ( .image , макрос FUI_IMAGE ). FORMA_UI_SEPARATOR Разделитель Separator ( .separator , макрос FUI_SEPARATOR ). FORMA_UI_RECYCLER Список RecyclerView ( .recycler , макрос FUI_RECYCLER ). Шаблоны регистрируются обычным forma_recycler_add_template после построения — у полученного через .out виджета. FORMA_UI_COMPONENT Компонент-функция ( .component , макрос FUI_COMPONENT ): walker вызывает её в точке узла, и она достраивает содержимое под текущий parent сама. В FormaUIResult.root для такого узла возвращается NULL.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaUIKind"
  },
  {
    "title": "FormaUIError enum",
    "text": "FormaUIError enum Код исхода материализации. Диагностика отказа — тройка kind / depth / child_index в FormaUIResult : вид узла, глубина от корня вызова (0 — сам корень вызова) и индекс узла в children родителя. Читаемое имя кода даёт forma_ui_error_name . FORMA_UI_OK Материализация завершилась успешно; root результата указывает на построенное поддерево (для component-узлов — NULL). FORMA_UI_ERR_NULL NULL window/parent/node либо конфигурация вызова; kind результата — FORMA_UI_NONE . FORMA_UI_ERR_KIND Неизвестное значение FormaUIKind (не результат ни одного макроса FUI_* ). FORMA_UI_ERR_CONFIG_MISSING Для kind не задана конфигурация: узел без поля .box / .label /… или компонент без build . FORMA_UI_ERR_PROPERTY Свойство узла отклонено setter'ом: weight ≤ 0 или не число, нечисловая pos_x / pos_y , font чужого Window, узел .meta_titlebar_self = true скрыт (скрытый предок) или не в дереве в момент назначения. FORMA_UI_ERR_CREATE Конструктор виджета вернул NULL: OOM или невалидная конфигурация (например, недопустимое имя). Частично построенное поддерево откатывается вызывающей функцией. FORMA_UI_ERR_ADD forma_widget_add отклонил добавление: parent не принимает детей, виджет уже в дереве — либо вызов сделан во время dispatch событий (см. forma_ui_add ). FORMA_UI_ERR_EVENT Подписка .events отклонена (нехватка памяти). FORMA_UI_ERR_DEPTH Глубина дерева превысила установленный предел — 64 узла. FORMA_UI_ERR_ROOT_KIND forma_ui_build : корень не BOX и не FLOAT. FORMA_UI_ERR_ROOT_INSTALL forma_ui_build : forma_window_set_root отклонён — окно в кадре, уничтожается либо дерево отказало; старый корень при этом уже заменён. FORMA_UI_ERR_COMPONENT Компонент-функция вернула неудачу; её диагностика пробрасывается как есть. Откат остального дерева выполняет вызывающая функция. FORMA_UI_ERR_THREAD Вызов сделан из потока, не являющегося владельцем runtime (см. потоковую модель ). Материализация не начата: ни один узел не построен, root результата — NULL, kind — FORMA_UI_NONE. FORMA_UI_ERR_META Два и более узла одного декларативного описания несут .meta_titlebar_self = true — конфликтующая «последняя победа» исключена: диагностика приходит до создания каких-либо виджетов, окно не затронуто, заполненные .out очищены. Диагностика ( kind / depth / child_index ) указывает на второй конфликтующий узел. Назначения в разных вызовах (build/add/popup, содержимое компонент) не считаются конфликтом — они перекрываются по replace-семантике forma_window_set_custom_titlebar .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaUIError"
  },
  {
    "title": "FormaLayout value type",
    "text": "FormaLayout value type typedef struct { FormaSize width; FormaSize height; } FormaLayout; Зачем Пары правил размеров, передаваемые в forma_widget_set_layout и возвращаемые forma_widget_get_layout . В конфигурациях виджетов поля width / height имеют тип FormaSize напрямую, а не FormaLayout. Ограничения set_layout требует, чтобы обе оси были заданы ( set == true ) и допустимы; частичного обновления нет. get_layout(NULL) возвращает AUTO/AUTO. Частичное изменение Прочитайте компоновку функцией чтения, измените нужную ось и запишите пару обратно.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaLayout"
  },
  {
    "title": "FormaBoxDirectionValue value type",
    "text": "FormaBoxDirectionValue value type typedef struct { FormaBoxDirection value; bool set; } FormaBoxDirectionValue; Как задать forma_box_direction(FORMA_BOX_HORIZONTAL) ; проверка — forma_box_direction_is_set . «Не задано» (FormaBoxDirectionValue){0} → value == FORMA_BOX_VERTICAL и set == false . Поэтому «не менять» и «сделать вертикальным» различаются только флагом: при set() нулевая структура оставит текущее направление.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaBoxDirectionValue"
  },
  {
    "title": "FormaBoxJustify enum",
    "text": "FormaBoxJustify enum Распределение свободного места вдоль главной оси Box, когда содержимое меньше области. UNSET отсутствует — «не задано» выражено через FormaBoxJustifyValue.set ; поле justify есть в FormaBoxConfig . Значения: FORMA_BOX_JUSTIFY_START default. Дети идут подряд от начала главной оси; свободное место остаётся в конце. Повторяет историческое поведение Box. FORMA_BOX_JUSTIFY_CENTER Блок детей целиком сдвигается на половину свободного места. FORMA_BOX_JUSTIFY_END Блок детей прижимается к концу главной оси. FORMA_BOX_JUSTIFY_SPACE_BETWEEN Свободное место делится на равные промежутки между детьми; перед первым и после последнего промежутка нет. При одном ребёнке ведёт себя как START. FORMA_BOX_JUSTIFY_SPACE_EVENLY Свободное место делится на n + 1 равных промежутков — в том числе перед первым и после последнего ребёнка. Свободное место считается после вычета содержимого (размеров детей, их spacing ) и существует только при положительном остатке: режимы FILL -детей по главной оси и переполнение (дефицит) не оставляют места, и justify не действует. Подсвеченный вариант не влияет на поперечную ось — там работают позиционные hint'ы. Пространство между детьми добавляется к spacing и учитывается в раскладке, но не меняет intrinsic-размер Box.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaBoxJustify"
  },
  {
    "title": "FormaBoxJustifyValue value type",
    "text": "FormaBoxJustifyValue value type typedef struct { FormaBoxJustify value; bool set; } FormaBoxJustifyValue; Как задать forma_box_justify(FORMA_BOX_JUSTIFY_SPACE_BETWEEN) ; проверка — forma_box_justify_is_set . «Не задано» (FormaBoxJustifyValue){0} → value == FORMA_BOX_JUSTIFY_START и set == false : при set() нулевая структура оставит текущее значение, при create() возьмётся default START.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaBoxJustifyValue"
  },
  {
    "title": "FormaWidgetReorder enum",
    "text": "FormaWidgetReorder enum Целевая позиция widget среди siblings для forma_widget_reorder . Значения: FORMA_WIDGET_REORDER_TO_FRONT Перенести в конец цепочки siblings: рисуется последним (поверх остальных), во ввод обрабатывается первым. FORMA_WIDGET_REORDER_TO_BACK Перенести в начало цепочки: рисуется первым (под остальными), во ввод — последним. FORMA_WIDGET_REORDER_FORWARD Сдвинуть на одну позицию к концу цепочки. FORMA_WIDGET_REORDER_BACKWARD Сдвинуть на одну позицию к началу цепочки. Для крайнего виджета FORWARD/BACKWARD — no-op с true . Родитель и поддерево не меняются; меняется только порядок, который определяет также обход фокуса.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaWidgetReorder"
  },
  {
    "title": "FormaSpinnerValues value type",
    "text": "FormaSpinnerValues value type typedef struct { const char *const *items; size_t count; bool set; } FormaSpinnerValues; Как задать forma_spinner_values(items,count) или forma_spinner_values_empty() . Согласованность Если set == true , то count > 0 требует ненулевого items , а count == 0 — нулевого items ; каждый элемент массива обязан быть ненулевой строкой. Иначе конфигурация отклоняется. Владение Строки копируются при создании и при set() : исходный массив и строки можно освобождать сразу после вызова. Последствие Замена значений сбрасывает выбор в forma_spinner_no_selection() , даже если selected в той же конфигурации не задан.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaSpinnerValues"
  },
  {
    "title": "FormaSpinnerSelection value type",
    "text": "FormaSpinnerSelection value type typedef struct { size_t index; bool set; } FormaSpinnerSelection; Как задать forma_spinner_selection(index) или forma_spinner_no_selection() . Допустимость index должен быть меньше актуального количества значений; FORMA_SPINNER_NO_SELECTION ( SIZE_MAX ) — легальное «ничего не выбрано». При set() , задающем и values , и selected , индекс проверяется по новому количеству. «Не задано» нулевая структура ( index == 0 , set == false ) означает «не менять выбор», а не «выбрать первый элемент».",
    "kind": "Тип",
    "url": "api-types.html#t-FormaSpinnerSelection"
  },
  {
    "title": "FormaImageRegion value type",
    "text": "FormaImageRegion value type typedef struct { float x, y, width, height; bool set; } FormaImageRegion; #define forma_image_region(x_, y_, width_, height_) /* compound literal, set = true */ Координаты Нормализованные доли источника: x , y — левый верхний угол области, width , height — её размеры, все в диапазоне 0…1, а не пиксели. Ограничения Все четыре значения конечны; x , y ≥ 0; width , height > 0; x + width ≤ 1 и y + height ≤ 1 . «Не задано» set == false — используется изображение целиком. Отменить заданную область можно только передав другую область: отдельной clear_ -функции для region нет. Это макрос, а не функция: он не создаёт экспортируемого символа. См. макросы конфигураций .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaImageRegion"
  },
  {
    "title": "FormaEffect value type",
    "text": "FormaEffect value type typedef struct { FormaEffectType type; union { struct { FormaMetric radius; } gauss_backdrop; } value; } FormaEffect; Как задать Напрямую value не заполняют: используют forma_effect_gauss_backdrop(forma_metric(20.0f)) , который выбирает нужную ветку union. Read-функции возвращают ту же конструкцию, поэтому прочитанный эффект можно передать обратно. Допустимость value.gauss_backdrop.radius обязан быть задан, конечен и лежать в диапазоне 0…64 ( FORMA_GAUSS_BACKDROP_MAX_RADIUS ) логических пикселей. Любое нарушение отклоняет всю конфигурацию: create вернёт NULL , set — false , прежнее состояние сохранится. Радиус 0 Формально допустим и означает «эффект выключен»: метка размытия в очередь кадра не попадает. Отличить его от «эффекта нет» можно только по FormaEffects.count .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaEffect"
  },
  {
    "title": "FormaEffects value type",
    "text": "FormaEffects value type typedef struct { const FormaEffect *items; size_t count; bool set; } FormaEffects; Где встречается Поле effects есть в FormaBoxConfig , FormaFloatConfig , FormaLabelConfig и FormaButtonConfig . Остальные виджеты эффекта не принимают. Как задать Макрос forma_effects(...) — он собирает список из литералов; forma_effects_clear() — чтобы явно снять все эффекты. «Не задано» set == false (нулевая структура) при set() оставляет текущий эффект без изменения, а при create() означает «эффектов нет». Ограничения первой версии Поддерживается ровно один эффект: count > 1 отклоняется, как и count > 0 при нулевом items . count == 0 с set == true — легальный способ выключить эффекты, эквивалентный forma_effects_clear() . Владение Значения копируются внутрь виджета, поэтому исходный массив нужен только на время вызова. Указатель из get — заимствованный: forma_box_get и другие read-функции возвращают items , указывающее на хранилище самого виджета; оно действительно до ближайшего set() или удаления виджета и освобождается вместе с ним. См. заимствованные указатели .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaEffects"
  },
  {
    "title": "FormaRect value type",
    "text": "FormaRect value type typedef struct { float x; float y; float width; float height; } FormaRect; Где встречается Выходной параметр forma_widget_get_bounds : фактический прямоугольник виджета после layout. Конструкции пользователем не требует. Система координат x / y — logical space клиентской области окна, начало — левый верхний угол; те же единицы, что у событий FormaEvent . Для детей прокручиваемых контейнеров позиция уже включает scroll offset предков. width / height — разрешённые размеры (AUTO/FILL развёрнуты), а не hints из forma_widget_get_layout . Полный slot Прямоугольник задаёт layout slot до clipping родительских контейнеров: часть, скрытая прокруткой или границами, в него входит. Кликабельная (hit) область может быть меньше — она клипается видимой частью.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaRect"
  },
  {
    "title": "FormaConstraints value type",
    "text": "FormaConstraints value type typedef struct { FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; } FormaConstraints; Зачем Ограничения итогового размера виджета по обеим осям: min клампит снизу, max — сверху. Действуют на любой size mode: AUTO и FIXED клампятся после разрешения, FILL учитывается родителем при распределении. Задаются через forma_widget_set_constraints ; те же четыре поля есть и в конфигурациях виджетов. «Не задано» Unset поле означает «без ограничения»: unset min — ноль, unset max — отсутствие верхней границы. При set() unset-поля сохраняют прежнее значение, поэтому вызов — частичное обновление. Как задать Удобно макросом forma_constraints(...) . Допустимы и вырожденные значения: min == max фиксирует размер, max == 0 схлопывает ось. Недопустимые значения Отрицательные, NaN, бесконечные и min > max отклоняют конфигурацию целиком: false и прежнее состояние без изменений. Проверяется итоговое состояние: set-поле рассматривается как значение, unset-поле — как сохранённое ранее ограничение.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaConstraints"
  },
  {
    "title": "FormaEventType enum",
    "text": "FormaEventType enum Тип события FormaEvent . Dispatcher обрабатывает raw-события кадра один раз и доставляет их sink'у и подпискам виджета-цели; существующая Nuklear-обработка (on_click, on_change и т.п.) выполняется после dispatcher'а, в traversal, и читает флаги результата: default_prevented подписчиков отменяет built-in действия FormaGUI и нативное потребление ввода Nuklear (см. FormaEvent ). Значения: FORMA_EVENT_MOUSE_MOVE Курсор переместился; координаты в as.mouse_move , logical space. FORMA_EVENT_MOUSE_DOWN Кнопка нажата; as.mouse_button несёт номер кнопки, координаты и счётчик кликов платформы. FORMA_EVENT_MOUSE_UP Кнопка отпущена; as.mouse_button . При drag DRAG_END доставляется раньше MOUSE_UP того же события. FORMA_EVENT_MOUSE_DOUBLE_CLICK Повторный клик: счётчик кликов платформы достиг 2; as.mouse_button.clicks == 2 . FORMA_EVENT_MOUSE_WHEEL Прокрутка колеса; as.wheel несёт дельты и признак flipped (инвертированная прокрутка). FORMA_EVENT_MOUSE_ENTER Курсор вошёл в виджет-цель; производится сменой цели под курсором, отдельного raw-события платформы нет. FORMA_EVENT_MOUSE_LEAVE Курсор покинул виджет-цель; производится той же сменой цели. FORMA_EVENT_KEY_DOWN Клавиша нажата, window-level событие ( target_kind == NONE ); as.key передаёт коды SDL3 как есть: keycode/scancode/mods, down, repeat. FORMA_EVENT_KEY_UP Клавиша отпущена, window-level; as.key . FORMA_EVENT_WINDOW_FOCUS Окно получило или потеряло фокус; as.window_focus.gained . Потеря фокуса окна сбрасывает состояние drag. FORMA_EVENT_TEXT_INPUT Текстовый ввод платформы, window-level; as.text_input несёт UTF-8 строку и её длину в байтах. Указатель text валиден только внутри callback. FORMA_EVENT_WINDOW_RESIZED Клиентская область окна изменила размер, window-level; as.window_resized несёт логический размер (width, height). FORMA_EVENT_WINDOW_CLOSE_REQUESTED Платформа запросила закрытие окна, window-level. Запрос отменяется через default_prevented : окно остаётся открытым, следующий запрос доставляется заново; без отмены после ближайшего кадра forma_window_is_open возвращает false . Программное forma_window_destroy отмене не подлежит. FORMA_EVENT_DROP_FILE Пользователь перетащил файл в окно, window-level ( target_kind == NONE ). as.drop несёт путь одного файла (UTF-8) и точку drop в logical space; несколько файлов приходят отдельными событиями в порядке перечисления платформы. Подписка — forma_window_on (подписка виджета отклоняется); built-in действия нет, отмене не подлежит. FORMA_EVENT_DROP_TEXT В окно перетащен текст, window-level; as.drop.data несёт UTF-8 строку и точку drop в logical space. Строка и путь файла валидны до следующего кадра — копируйте нужные данные внутри callback. FORMA_EVENT_DRAG_START Началось перетаскивание: движение превысило FORMA_EVENT_DRAG_THRESHOLD от точки нажатия. Доставляется один раз, as.drag с нулевыми смещениями. FORMA_EVENT_DRAG_MOVE Перетаскивание продолжается; as.drag несёт текущий курсор, точку начала и смещения (dx/dy, last_dx/last_dy). FORMA_EVENT_DRAG_END Перетаскивание завершено отпусканием той же кнопки; as.drag . Отключение или удаление владельца отменяет drag без callback по невалидной цели.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaEventType"
  },
  {
    "title": "FormaEventTargetKind enum",
    "text": "FormaEventTargetKind enum Разрешение target события FormaEvent . Значения: FORMA_EVENT_TARGET_NONE Window-level событие (клавиатура, фокус) либо точка без регионов; target == NULL . Событие доступно sink'у окна и window-level подпискам. FORMA_EVENT_TARGET_BLOCKED Точка занята overlay/popup; событие не достигает лежащего под ней виджета, target == NULL . FORMA_EVENT_TARGET_WIDGET Живой виджет-цель; target указывает на него, target_enabled — доступен ли он для ввода.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaEventTargetKind"
  },
  {
    "title": "FormaEvent value type",
    "text": "FormaEvent value type typedef struct { FormaEventType type; FormaEventTargetKind target_kind; FormaWidget *target; /* WIDGET: цель; NULL иначе */ bool target_enabled; /* WIDGET: доступен ли виджет для ввода */ bool handled; /* set подписчиком: остановить доставку остальным подписчикам этого уровня */ bool default_prevented; /* set подписчиком: отменить built-in действие этого события */ union { struct { float x, y; } mouse_move; struct { int button; float x, y; uint32_t clicks; } mouse_button; struct { float x, y; bool flipped; } wheel; struct { uint32_t keycode; int32_t scancode; uint32_t mods; bool down; bool repeat; } key; struct { bool gained; } window_focus; struct { const char *text; uint32_t length; } text_input; struct { float width, height; } window_resized; struct { int button; float x, y; float start_x, start_y; float dx, dy; float last_dx, last_dy; } drag; struct { const char *data; float x, y; } drop; } as; } FormaEvent; Payload Единый объект с типизированным payload в as : интерпретация действительна для типов, указанных в FormaEventType ; остальные события payload не несут. Координаты — в logical space. Время жизни Экземпляр принадлежит dispatcher и валиден только внутри callback: сохранять указатель на событие запрещено — копируйте нужные поля. Хранить target между кадрами тоже запрещено (виджет может быть удалён) — сравнивайте с текущими виджетами или используйте имя. Клавиатура Клавиатурные поля передают числовое пространство платформенного бэкенда (SDL3) как есть: keycode/scancode/mods — коды SDL; собственная таблица кодов FormaGUI на текущем этапе не вводится. Флаги результата handled — остановить доставку текущего события оставшимся подписчикам того же уровня доставки (sink получает события независимо; bubbling между виджетами отсутствует). default_prevented — отменить built-in действие кадра: MOUSE_DOWN отменяет press-пути built-in виджетов (нажатие кнопки, toggle-arm, старт drag, scrollbar press-intercept); MOUSE_UP — release-пути (toggle активация, spinner click); MOUSE_WHEEL — маршрутизацию прокрутки; KEY_DOWN Enter/Space — клавиатурную активацию focused виджета; KEY_DOWN Tab/Shift+Tab — автоматический обход фокуса; KEY_DOWN остальных клавиш — нативное действие edit в активном Input (caret, выделение, удаление, Ctrl-комбинации); TEXT_INPUT — вставку текста в активный Input. Отмена не блокирует доставку и не влияет на handled . Момент отмены Нативное потребление Nuklear применяется после dispatcher'а и до traversal, поэтому default_prevented имеет гранулярность per-event: отменённый TEXT_INPUT не вставляется, остальные текстовые события кадра вставляются в исходном порядке; отменённый KEY_DOWN гасит кадровую активность соответствующих ключей Nuklear. Границы: отмена нативного потребления привязана к KEY_DOWN (KEY_UP не влияет); repeat маскируется наравне с нажатием; Tab нативного действия edit не имеет; Enter сохраняет commit-семантику Input; Shift/Ctrl — модификаторы состояния, отмена на них не действует. При потере raw-событий (нехватка памяти) доставка не выполняется и отмены не происходит — нативное потребление кадра штатное. Drag MOUSE_DOWN на enabled-виджете удерживает потенциальное начало перетаскивания этой кнопки; drag стартует при превышении порога ( DRAG_START ) и завершается отпусканием той же кнопки. Выход курсора за пределы виджета и проход над overlay drag не прерывают. Кнопки независимы. Автоматического перемещения виджетов нет: события дают данные as.drag , интерпретация — за подписчиком. Drop DROP_FILE и DROP_TEXT — window-level события перетаскивания: as.drop несёт UTF-8 строку (путь файла или текст) и точку drop в logical space. Строка принадлежит кадровому хранилищу и валидна до следующего кадра. Built-in действия нет: default_prevented не имеет эффекта, подписка виджетом невозможна.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaEvent"
  },
  {
    "title": "FormaEventCallbackFn callback type",
    "text": "FormaEventCallbackFn callback type typedef void (*FormaEventCallbackFn)(FormaEvent *event, void *userdata); Назначение Callback подписки forma_widget_on /cancel forma_widget_off : получает каждое событие выбранного FormaEventType для виджета-цели. Внутри callback event валиден только внутри вызова; userdata — произвольный пользовательский контекст, библиотека его не копирует и не освобождает. Событие передаётся non-const: подписчик устанавливает handled / default_prevented (см. FormaEvent ); мутировать поля payload запрещено. Разрешены forma_widget_on / forma_widget_off (в том числе самого виджета и текущего события) и отложенные мутации дерева. Повторный вход в forma_window_render запрещён — отклоняется render guard.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaEventCallbackFn"
  },
  {
    "title": "FormaUserFolder enum",
    "text": "FormaUserFolder enum Стандартные каталоги пользователя для forma_user_dir . Не на каждой платформе есть все каталоги: неподдерживаемый возвращается как NULL . Значения: FORMA_USER_FOLDER_HOME Домашний каталог пользователя. FORMA_USER_FOLDER_DESKTOP Рабочий стол. FORMA_USER_FOLDER_DOCUMENTS Документы. FORMA_USER_FOLDER_DOWNLOADS Загрузки. FORMA_USER_FOLDER_MUSIC Музыка. FORMA_USER_FOLDER_PICTURES Изображения. FORMA_USER_FOLDER_PUBLIC_SHARE Общий публичный каталог. FORMA_USER_FOLDER_SCREENSHOTS Снимки экрана. FORMA_USER_FOLDER_TEMPLATES Шаблоны. FORMA_USER_FOLDER_VIDEOS Видео.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaUserFolder"
  },
  {
    "title": "FormaProgressState enum",
    "text": "FormaProgressState enum Состояние индикатора прогресса в панели задач (для forma_window_set_progress_state ). Не все платформы рисуют различия состояний — значение передаётся платформе как есть. Значения: FORMA_PROGRESS_NONE default. Индикатор не показан. FORMA_PROGRESS_INDETERMINATE Неопределённый прогресс: занятость без измеримого хода. FORMA_PROGRESS_NORMAL Обычный прогресс: значение задаётся forma_window_set_progress_value . FORMA_PROGRESS_PAUSED Пауза (жёлтый индикатор на Windows). FORMA_PROGRESS_ERROR Ошибка (красный индикатор на Windows).",
    "kind": "Тип",
    "url": "api-types.html#t-FormaProgressState"
  },
  {
    "title": "FormaFlashOperation enum",
    "text": "FormaFlashOperation enum Операция привлечения внимания для forma_window_flash . Значения: FORMA_FLASH_CANCEL default. Остановить активное мигание. FORMA_FLASH_BRIEFLY Однократное мигание. FORMA_FLASH_UNTIL_FOCUSED Мигание до получения окном фокуса.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaFlashOperation"
  },
  {
    "title": "FormaTooltipStyle value type",
    "text": "FormaTooltipStyle value type typedef struct { bool forma_reserved; FormaColor background; FormaColor text_color; FormaFont *font; FormaMetric font_size; FormaMetric padding; FormaMetric radius; FormaMetric max_width; FormaMetric delay_ms; } FormaTooltipStyle; Назначение Стиль tooltip уровня Window для forma_window_set_tooltip_style : один стиль на окно, per-widget переопределений нет. Tooltip задаётся виджету как текст — forma_widget_set_tooltip . Панель background — unset → forma_rgb(38, 38, 38) ; text_color — unset → forma_rgb(235, 235, 235) ; padding — unset → 6; radius — unset → 3; max_width — unset → 280, текст шире переносится на несколько строк. Шрифт и задержка font — NULL → default font окна; font_size — unset/0 → собственный размер font; delay_ms — unset → 500, задержка между наведением и показом панели. Удобен макрос forma_tooltip_config(...) . Полный контракт — forma_tooltip.h .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaTooltipStyle"
  },
  {
    "title": "FormaFileDialogKind enum",
    "text": "FormaFileDialogKind enum Режим нативного диалога выбора ( FormaFileDialogConfig.kind ). Значения: FORMA_FILE_DIALOG_OPEN default. Выбор существующего файла или файлов. FORMA_FILE_DIALOG_SAVE Выбор имени для сохранения. FORMA_FILE_DIALOG_OPEN_FOLDER Выбор каталога; filters при этом игнорируются.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaFileDialogKind"
  },
  {
    "title": "FormaTrayEntryType enum",
    "text": "FormaTrayEntryType enum Тип пункта меню tray ( FormaTrayEntryConfig.type ). Значения: FORMA_TRAY_BUTTON default. Обычный пункт меню; непустой label обязателен. FORMA_TRAY_CHECKBOX Пункт с отметкой; состояние меняется forma_tray_entry_set_checked . FORMA_TRAY_SEPARATOR Разделитель; остальные поля конфигурации игнорируются.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaTrayEntryType"
  },
  {
    "title": "FormaFileDialogFilter value type",
    "text": "FormaFileDialogFilter value type typedef struct FormaFileDialogFilter { const char *name; /* отображаемое имя фильтра */ const char *pattern; /* расширения через ';': \"png;jpg\" */ } FormaFileDialogFilter; Назначение Фильтр типов файлов для диалога: передаётся в FormaFileDialogConfig.filters вместе с filter_count . Для FORMA_FILE_DIALOG_OPEN_FOLDER фильтры игнорируются. Владение Строки копируются при вызове forma_window_show_file_dialog : массив и строки могут быть разрушены сразу после возврата. name и pattern обязательны (непустые) — иначе вызов отклоняется.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaFileDialogFilter"
  },
  {
    "title": "FormaFileDialogConfig value type",
    "text": "FormaFileDialogConfig value type typedef struct { FormaFileDialogKind kind; const char *title; const char *accept; const char *cancel; const char *location; const FormaFileDialogFilter *filters; size_t filter_count; bool many; FormaFileDialogCallbackFn callback; void *userdata; } FormaFileDialogConfig; Назначение Конфигурация forma_window_show_file_dialog . Все строки копируются при вызове: конфигурация может быть разрушена сразу после возврата. NULL-строки допустимы и означают значения платформы по умолчанию. Результат Доставляется в callback ровно один раз, в UI-потоке: files == NULL — ошибка диалога; files[0] == NULL — пользователь отменил; иначе NULL-терминированный массив выбранных путей (UTF-8). Указатели валидны только внутри callback. Согласованность filters / filter_count подчиняются правилу пары items/count : при filters == NULL счётчик игнорируется. Каждый фильтр требует заполненные name и pattern . Удобен макрос forma_file_dialog_config(...) . Полный разбор полей — справочник конфигураций .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaFileDialogConfig"
  },
  {
    "title": "FormaTrayEntryConfig value type",
    "text": "FormaTrayEntryConfig value type typedef struct { FormaTrayEntryType type; const char *label; bool checked; bool disabled; FormaTrayEntryCallbackFn callback; void *userdata; } FormaTrayEntryConfig; Назначение Пункт меню tray: передаётся в FormaTrayConfig.entries . Для BUTTON/CHECKBOX label обязателен (непустая строка); для SEPARATOR остальные поля игнорируются. Обработчик callback и userdata применяются к BUTTON/CHECKBOX; callback == NULL допустим — пункт без действия. Клик доставляется в UI-потоке через очередь задач ( FormaTrayEntryCallbackFn ). Владение Строки читаются только во время вызова forma_window_tray_create (SDL копирует label); конфигурация может быть разрушена сразу после возврата.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaTrayEntryConfig"
  },
  {
    "title": "FormaTrayConfig value type",
    "text": "FormaTrayConfig value type typedef struct { const char *icon_path; const char *tooltip; const FormaTrayEntryConfig *entries; size_t entry_count; } FormaTrayConfig; Назначение Конфигурация forma_window_tray_create : плоский список пунктов (подменю — расширение на будущее). Иконка и tooltip icon_path — PNG/иное растровое изображение, декодируется stb_image; NULL — платформенная иконка по умолчанию. tooltip — текст при наведении; не поддерживается частью платформ. Пункты entries / entry_count — правило пары items/count : при entries == NULL счётчик игнорируется (иконка без меню). Удобен макрос forma_tray_config(...) . Полный разбор полей — справочник конфигураций .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaTrayConfig"
  },
  {
    "title": "FormaUIResult value type",
    "text": "FormaUIResult value type typedef struct { FormaUIError error; FormaUIKind kind; /* вид узла отказа; FORMA_UI_NONE вне контекста ошибки */ uint32_t depth; /* глубина узла отказа от корня вызова */ uint32_t child_index; /* индекс узла отказа в children родителя */ FormaWidget *root; /* OK: корень построенного поддерева (для component-узлов NULL); отказ: NULL */ } FormaUIResult; Что несёт Итог forma_ui_build / forma_ui_add и диагностику forma_ui_popup . При успехе error == FORMA_UI_OK и заполнен root ; при отказе root == NULL , а kind / depth / child_index указывают узел первого отказа. Хелперы forma_ui_ok — проверка успеха; forma_ui_success — конструктор успешного значения для возврата из компонент-функций. Диагностика текстом forma_ui_error_name переводит error в имя вида FORMA_UI_ERR_… ; удобно для статусных сообщений.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaUIResult"
  },
  {
    "title": "FormaUIEvents value type",
    "text": "FormaUIEvents value type typedef struct { FormaEventCallbackFn on_move; FormaEventCallbackFn on_down; FormaEventCallbackFn on_up; FormaEventCallbackFn on_double_click; FormaEventCallbackFn on_wheel; FormaEventCallbackFn on_enter; FormaEventCallbackFn on_leave; FormaEventCallbackFn on_drag_start; FormaEventCallbackFn on_drag_move; FormaEventCallbackFn on_drag_end; void *userdata; } FormaUIEvents; Что делает Набор подписок Event Core уровня виджета для узла (поле .events ): NULL-поля не подписываются. Эквивалент десяти вызовов forma_widget_on после создания. userdata Один userdata набора передаётся во все callback'и набора; собственный userdata конфигураций виджетов ( on_click и т.п.) задаётся в самой конфигурации. Отписки Владение подписками — как у forma_widget_on : освобождаются при уничтожении виджета; отдельной отмены в декларативном слое нет.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaUIEvents"
  },
  {
    "title": "FormaUIComponentFn callback type",
    "text": "FormaUIComponentFn callback type typedef FormaUIResult (*FormaUIComponentFn)(FormaWidget *parent, void *userdata); Назначение Поле build в FormaUIComponent : вызывается walker'ом в точке соответствующего узла и строит содержимое под parent через forma_ui_add (обычно с макросами FUI_* ). Контракт при неудаче Callback обязан сам удалить созданное им (parent ему известен) либо быть готовым к откату всей сборки вызывающей стороной. Возврат ошибки пробрасывается как FORMA_UI_ERR_COMPONENT . Ограничения .out внутри содержимого компонента не поддерживается: дескрипторы компонента временны и гарантий отката для них нет — получайте виджеты через .name и forma_window_find_widget либо собственные переменные. Возвращайте forma_ui_success() при успехе.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaUIComponentFn"
  },
  {
    "title": "FormaUIComponent value type",
    "text": "FormaUIComponent value type typedef struct { FormaUIComponentFn build; void *userdata; } FormaUIComponent; Что делает Переиспользуемый фрагмент интерфейса: узел FORMA_UI_COMPONENT (макрос FUI_COMPONENT(&component) ) вызывает build(parent, userdata) во время материализации. Обычно объект объявляют static const и передают в любое число деревьев. Времена жизни Объект обязан пережить вызов build/add/popup, в описании которого участвует; userdata — как обычно для callback'ов библиотеки.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaUIComponent"
  },
  {
    "title": "FormaUIChildren value type",
    "text": "FormaUIChildren value type struct FormaUIChildren { const FormaUINode *const *items; size_t count; }; Что делает Упорядоченный набор дочерних описаний узла (поле .children ). Создавайте макросом FUI_CHILDREN(...) — он строит временный массив указателей и считает его длину сам. Время жизни Массив items временный: читается при материализации и не сохраняется. Держать FormaUIChildren дольше вызывающего выражения нельзя, как и все дескрипторы слоя. Порядок Порядок items — порядок добавления детей: в Box он задаёт место в раскладке, в FloatLayout — порядок обхода.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaUIChildren"
  },
  {
    "title": "FormaUINode value type",
    "text": "FormaUINode value type struct FormaUINode { FormaUIKind kind; union { const FormaUIBoxNode *box; const FormaUIFloatNode *fbox; const FormaUILabelNode *label; const FormaUIButtonNode *button; const FormaUIInputNode *input; const FormaUICheckboxNode *checkbox; const FormaUISwitchNode *switch_cfg; const FormaUISliderNode *slider; const FormaUISpinnerNode *spinner; const FormaUIProgressNode *progress; const FormaUIImageNode *image; const FormaUISeparatorNode *separator; const FormaUIRecyclerNode *recycler; const FormaUIComponentNode *component; }; }; Что это Временная обёртка одного узла; создаётся макросами FUI_* как указатель на составной литерал. Вид описания выбирается по kind через union — несовпадение типа дескриптора и kind ловится компилятором. Сами свойства лежат в дескрипторе вида FormaUI<Kind>Node : плоский список полей — зеркало соответствующей конфигурации ( FormaLabelConfig для FormaUILabelNode и т.д., те же имена, типы и порядок) плюс универсальные узловые поля children/events/out/pos_x/pos_y/weight/font/font_size/tooltip/draggable/meta_titlebar_self . Нулевая инициализация неуказанных полей даёт дефолты нулевого config императивного API; явные нули сохраняются set-флагами. Порядок материализации узла Создание виджета (поля конфигурации), добавление под parent, pos_x / pos_y (unset — не менять), weight (0 — не менять; ≤ 0 отклоняется), font (NULL — не менять; font чужого Window — отказ), font_size (0 — не менять; иначе локальное переопределение размера), tooltip (NULL — не задавать), draggable (false — не менять), meta_titlebar_self (false — не менять), подписки .events , заполнение .out , затем дети. .font Шрифт узла: применяется forma_widget_set_font после создания виджета. NULL — не менять (виджет остаётся на шрифте Window). Наследования от контейнеров нет: font действует только на сам виджет узла, children назначают шрифт собственными .font . Применяется до .font_size : размер варианта считается от назначенного шрифта. .font_size Локальный размер текста узла: forma_widget_set_font_size . 0 — не менять; конечное > 0 — переопределение размера конкретного виджета без forma_font_set_size и перестроения атласа (кэшированный вариант того же шрифта; варианты освобождаются с окном). .out Выходной указатель: после успешной материализации узла *out получает виджет. При отказе сборки все заполненные .out описанного дерева очищаются в NULL. Указатель обязан оставаться валидным до завершения вызова build/add/popup. .draggable Служебное метаполе (false — не менять): true делегируется forma_widget_set_draggable — область виджета используется custom-titlebar окном как native draggable region. Сам виджет остаётся обычным interactive виджетом: hover, клики, фокус и tooltip работают без изменений; свойство не наследуется children. Пример использования — свойства узла . .meta_titlebar_self Служебное метаполе (false — не менять): true делегируется forma_window_set_custom_titlebar — виджет узла становится custom titlebar своего Window. Действуют требования императивного API: attached+visible (скрытый узел — FORMA_UI_ERR_PROPERTY ); два и более таких узла в одном описании — FORMA_UI_ERR_META до создания виджетов; назначение в разных вызовах перекрывается по replace-семантике императивного вызова. Уничтожение виджета-titlebar, включая откат неудачной сборки, автоматически возвращает native decorations. Пример — свойства узла . Время жизни Валиден до конца вызывающего блока; build/add/popup завершают чтение до возврата. Хранить указатели на дескрипторы дольше запрещено. Строки text / name копируются конструкторами виджетов по общим правилам императивного API.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaUINode"
  },
  {
    "title": "FormaFileDialogCallbackFn callback type",
    "text": "FormaFileDialogCallbackFn callback type typedef void (*FormaFileDialogCallbackFn)(const char *const *files, void *userdata); Назначение Результат нативного диалога forma_window_show_file_dialog : вызывается ровно один раз, в UI-потоке, в начале очереди задач следующего forma_window_render — как задача forma_window_post . Аргументы files == NULL — ошибка диалога; files[0] == NULL — пользователь отменил; иначе NULL-терминированный массив выбранных путей (UTF-8, один путь на элемент). Указатели валидны только внутри callback — копируйте нужные строки. Время жизни Диалог переживает скрытие окна; уничтожение окна до завершения диалога безопасно — callback после destroy не вызывается, ресурсы освобождаются автоматически.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaFileDialogCallbackFn"
  },
  {
    "title": "FormaTrayEntryCallbackFn callback type",
    "text": "FormaTrayEntryCallbackFn callback type typedef void (*FormaTrayEntryCallbackFn)(FormaTray *tray, uint32_t entry_id, bool checked, void *userdata); Назначение Клик по пункту меню tray. SDL callback переводится в задачу и выполняется в UI-потоке в начале очереди задач следующего forma_window_render : внутри callback разрешено менять дерево UI и сам tray. Аргументы entry_id — индекс пункта в массиве конфигурации; checked — актуальное состояние отметки (только CHECKBOX; для BUTTON всегда false ). Separator и чужие id не доставляются. Ограничения Если forma_window_post не смог поставить задачу (OOM), доставка клика теряется без уведомления. Уничтожение tray до выполнения задачи: callback вызывается с живым указателем tray , но платформенные операции по нему отклоняются.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaTrayEntryCallbackFn"
  },
  {
    "title": "FormaClipboardDataCallback callback type",
    "text": "FormaClipboardDataCallback callback type typedef const void *(*FormaClipboardDataCallback)(void *userdata, const char *mime_type, size_t *size); Назначение Ленивая отдача данных в буфер обмена ( forma_clipboard_set_data , SDL-модель): сами данные при записи не передаются. Когда внешнее приложение запрашивает MIME-тип, платформа вызывает callback в потоке-владельце в произвольный момент pump'а событий (в том числе внутри forma_window_render ). Контракт Callback возвращает указатель на данные и записывает размер в *size . Буфер должен оставаться действительным до вызова cleanup — SDL копирует данные читателю, освобождать буфер в callback нельзя. Вызов с mime_type == NULL означает очистку буфера обмена (по ней буфер можно освободить).",
    "kind": "Тип",
    "url": "api-types.html#t-FormaClipboardDataCallback"
  },
  {
    "title": "FormaClipboardCleanupCallback callback type",
    "text": "FormaClipboardCleanupCallback callback type typedef void (*FormaClipboardCleanupCallback)(void *userdata); Назначение Освобождение данных, опубликованных forma_clipboard_set_data : вызывается при очистке или замене данных, включая завершение runtime. По этому сигналу приложение освобождает буфер, который отдавал FormaClipboardDataCallback . Момент вызова Синхронно, в потоке-владельце: при forma_clipboard_clear_data , при замене набора данных повторным set_data и при завершении runtime.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaClipboardCleanupCallback"
  },
  {
    "title": "FormaDiagLevel enum",
    "text": "FormaDiagLevel enum FORMA_DIAG_OFF = 0 Выработка отключена: записи не создаются, op_id не расходуются, счётчики не двигаются. error-cursor и чтение кольца продолжают обслуживать накопленное до OFF. FORMA_DIAG_ERRORS = 1 По умолчанию. Пишутся ERROR/CAUSE/SECONDARY. FORMA_DIAG_FULL = 2 Все виды, включая STEP/INFO.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaDiagLevel"
  },
  {
    "title": "FormaDiagKind enum",
    "text": "FormaDiagKind enum FORMA_DIAG_KIND_STEP = 0 Шаг операции; пишется только на FULL. FORMA_DIAG_KIND_CAUSE = 1 Вклад в отказ. FORMA_DIAG_KIND_ERROR = 2 Терминальный исход операции. FORMA_DIAG_KIND_SECONDARY = 3 Отказ cleanup или побочного шага. FORMA_DIAG_KIND_INFO = 4 Контекстное событие; пишется только на FULL.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaDiagKind"
  },
  {
    "title": "FormaDiagCategory enum",
    "text": "FormaDiagCategory enum FORMA_DIAG_CAT_LIFECYCLE = 0 Создание окна, runtime, cross-thread post. FORMA_DIAG_CAT_TREE = 1 Структурные операции виджетов и дерева. FORMA_DIAG_CAT_EVENT = 2 События и ввод. FORMA_DIAG_CAT_RENDER = 3 Кадр и отрисовка. FORMA_DIAG_CAT_RESOURCE = 4 Шрифты и изображения. FORMA_DIAG_CAT_THREAD = 5 Thread-affinity и потоки. FORMA_DIAG_CAT_TEST = 6 Маркеры тестов; в production-кодах не используются. FORMA_DIAG_CAT_UI = 7 Декларативная сборка. FORMA_DIAG_CAT_POPUP = 8 Popup и overlay.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaDiagCategory"
  },
  {
    "title": "FormaDiagReason enum",
    "text": "FormaDiagReason enum Значения не переиспользуются — расширение только новыми значениями. Имя в отчётах печатает forma_diag_error_describe / forma_diag_op_report ; полный список — в объявлении forma_diag.h на странице диагностики . FORMA_DIAG_REASON_NONE = 0 Запись без причины (STEP/INFO). FORMA_DIAG_REASON_GENERIC_FAILED = 1 Отказ без специализированной причины. FORMA_DIAG_REASON_OOM = 2 Нехватка памяти. FORMA_DIAG_REASON_WRONG_THREAD = 3 Нарушение thread-affinity (единый reject-guard потоков); object_id несёт идентификатор потока-нарушителя. FORMA_DIAG_REASON_INVALID_ARG = 4 NULL или некорректные аргументы. FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN = 10 STEP: начало составной операции создания окна. FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID = 11 ERROR: невалидная конфигурация окна. FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED = 12 ERROR: OOM при calloc окна. FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED = 13 ERROR: runtime не поднялся. FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE = 14 ERROR: runtime уже активен. FORMA_DIAG_REASON_WINDOW_LOCK_FAILED = 15 ERROR: OOM task-lock. FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED = 16 ERROR: отказ forma_tree_init . FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED = 17 ERROR: отказ платформенного окна. FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY = 18 SECONDARY: cleanup после частичного отказа. FORMA_DIAG_REASON_POPUP_OPEN_BEGIN = 20 STEP: начало открытия popup. FORMA_DIAG_REASON_POPUP_INVALID_ARGS = 21 ERROR: NULL или bounds не заданы. FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED = 22 ERROR: отказ создания overlay. FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED = 23 ERROR: отказ синхронизации anchor. FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED = 24 ERROR: отказ синхронизации area. FORMA_DIAG_REASON_POPUP_OPEN_FAILED = 25 ERROR: отказ overlay_set_open . FORMA_DIAG_REASON_UI_BUILD_BEGIN = 30 STEP: начало декларативной сборки. FORMA_DIAG_REASON_UI_ERR_NULL = 31 ERROR: зеркало FORMA_UI_ERR_NULL . FORMA_DIAG_REASON_UI_ERR_KIND = 32 ERROR: зеркало FORMA_UI_ERR_KIND . FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING = 33 ERROR: зеркало FORMA_UI_ERR_CONFIG_MISSING . FORMA_DIAG_REASON_UI_ERR_PROPERTY = 34 ERROR: зеркало FORMA_UI_ERR_PROPERTY . FORMA_DIAG_REASON_UI_ERR_CREATE = 35 ERROR: зеркало FORMA_UI_ERR_CREATE . FORMA_DIAG_REASON_UI_ERR_ADD = 36 ERROR: зеркало FORMA_UI_ERR_ADD . FORMA_DIAG_REASON_UI_ERR_EVENT = 37 ERROR: зеркало FORMA_UI_ERR_EVENT . FORMA_DIAG_REASON_UI_ERR_DEPTH = 38 ERROR: зеркало FORMA_UI_ERR_DEPTH . FORMA_DIAG_REASON_UI_ERR_ROOT_KIND = 39 ERROR: зеркало FORMA_UI_ERR_ROOT_KIND . FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL = 40 ERROR: зеркало FORMA_UI_ERR_ROOT_INSTALL . FORMA_DIAG_REASON_UI_ERR_COMPONENT = 41 ERROR: зеркало FORMA_UI_ERR_COMPONENT . FORMA_DIAG_REASON_UI_ERR_THREAD = 42 ERROR: зеркало FORMA_UI_ERR_THREAD . FORMA_DIAG_REASON_UI_ERR_META = 43 ERROR: зеркало FORMA_UI_ERR_META . FORMA_DIAG_REASON_UI_BUILD_ROLLBACK = 44 SECONDARY: выполнен откат root. FORMA_DIAG_REASON_UI_BUILD_FAILED = 45 ERROR: итоговый отказ сборки; value = первичный FormaUIError . FORMA_DIAG_REASON_WIDGET_INIT_FAILED = 50 ERROR: конструктор виджета; value = FormaDiagCause . FORMA_DIAG_REASON_WIDGET_ADD_FAILED = 51 ERROR: forma_widget_add . FORMA_DIAG_REASON_WIDGET_DELETE_FAILED = 52 ERROR: forma_widget_delete . FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED = 53 ERROR: forma_widget_reparent . FORMA_DIAG_REASON_WIDGET_DETACH_FAILED = 54 ERROR: forma_widget_detach . FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED = 55 ERROR: forma_widget_attach . FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED = 56 ERROR: forma_widget_destroy . FORMA_DIAG_REASON_WIDGET_REORDER_FAILED = 57 ERROR: forma_widget_reorder . FORMA_DIAG_REASON_TREE_MUTATION_QUEUED = 58 STEP (FULL): отложенная мутация принята; value : 1=delete, 2=reparent, 3=detach, 4=attach. FORMA_DIAG_REASON_TREE_MUTATION_APPLIED = 59 STEP (FULL): применение мутации в commit. FORMA_DIAG_REASON_TREE_MUTATION_APPLY_FAILED = 60 ERROR: apply мутации в commit провалился (target жив, операция отклонена). FORMA_DIAG_REASON_POST_SUBMITTED = 70 STEP (FULL): задача поставлена в очередь. FORMA_DIAG_REASON_POST_SUBMIT_FAILED = 71 ERROR: постановка отклонена; value = FormaDiagCause . FORMA_DIAG_REASON_POST_EXECUTION_BEGIN = 72 STEP (FULL): дочерняя op в UI-потоке; parent = op постановщика. FORMA_DIAG_REASON_POST_EXECUTION_END = 73 STEP (FULL): callback вернулся. FORMA_DIAG_REASON_POST_TASK_DROPPED = 74 STEP (FULL): задача отменена без выполнения (drop очереди, destroy_pending). FORMA_DIAG_REASON_TEST_A = 100 Маркер тестов; в production-кодах не используется. FORMA_DIAG_REASON_TEST_B = 101 Маркер тестов. FORMA_DIAG_REASON_TEST_C = 102 Маркер тестов.",
    "kind": "Тип",
    "url": "api-types.html#t-FormaDiagReason"
  },
  {
    "title": "FormaDiagCause enum",
    "text": "FormaDiagCause enum Причина отказа структурной операции: значение value у WIDGET_*_FAILED и POST_SUBMIT_FAILED . Полная таблица — на странице диагностики . FORMA_DIAG_CAUSE_NONE = 0 Деталь не задана. FORMA_DIAG_CAUSE_INVALID_ARGS = 1 NULL или некорректные аргументы. FORMA_DIAG_CAUSE_LIFECYCLE = 2 Render-фаза, destroy_pending , состояние не допускает операцию. FORMA_DIAG_CAUSE_PARENT_INVALID = 3 Родитель разрушен, чужое окно, не принимает детей. FORMA_DIAG_CAUSE_NOT_IN_TREE = 4 Виджет отсутствует в дереве (staged-верх вне active topology). FORMA_DIAG_CAUSE_PENDING_DELETE = 5 Сторона операции в pending-delete. FORMA_DIAG_CAUSE_ROOT_FORBIDDEN = 6 Root Window/ScreenManager не перемещается. FORMA_DIAG_CAUSE_CYCLE = 7 Новый родитель лежит в собственном поддереве виджета. FORMA_DIAG_CAUSE_OOM = 8 Нехватка памяти. FORMA_DIAG_CAUSE_OBJECT_ID = 9 Исчерпание ObjectId. FORMA_DIAG_CAUSE_DEPTH = 10 Превышение глубины дерева. FORMA_DIAG_CAUSE_TREE_REJECTED = 11 Ядро дерева отклонило операцию (identity/depth/OOM — на уровне ядра).",
    "kind": "Тип",
    "url": "api-types.html#t-FormaDiagCause"
  },
  {
    "title": "FormaDiagRecord value type",
    "text": "FormaDiagRecord value type typedef struct { uint64_t seq; uint64_t op_id; uint64_t parent_op_id; uint64_t object_id; uint32_t value; uint32_t timestamp_ms; uint16_t reason; uint8_t kind; uint8_t category; uint8_t flags; uint8_t reserved; } FormaDiagRecord; Гарантии sizeof == 48 , alignof == 8 ; полей-указателей и строк нет — запись самодостаточна и переживает вытеснение соседей. Поля seq — монотонный process-global, не сбрасывается restart'ом; op_id — идентификатор логической операции (0 = вне операции); parent_op_id — op_id родителя для самостоятельной дочерней операции; object_id — ObjectId объекта-контекста (для WRONG_THREAD — поток-нарушитель); value — числовая деталь, смысл задан у reason; reason / kind / category — коды FormaDiagReason / FormaDiagKind / FormaDiagCategory ; flags — FORMA_DIAG_FLAG_WORKER (0x1, событие из не-owner потока), FORMA_DIAG_FLAG_FIRST_OF_OP (0x2, первая запись операции в журнале потока — без неё отчёт помечает TRUNCATED), FORMA_DIAG_FLAG_LATCHED (0x4, зарезервировано).",
    "kind": "Тип",
    "url": "api-types.html#t-FormaDiagRecord"
  },
  {
    "title": "FormaDiagError value type",
    "text": "FormaDiagError value type typedef struct { FormaDiagRecord record; bool detail_available; } FormaDiagError; Где встречается Выходной параметр forma_diag_error_last . Поля record — полная копия записи: данные гарантированы независимо от вытеснения в кольце; detail_available — запись ещё жива в кольце, полный контекст операции можно получить через forma_diag_op_report .",
    "kind": "Тип",
    "url": "api-types.html#t-FormaDiagError"
  },
  {
    "title": "FORMA_SIZE_AUTO",
    "text": "Размер по содержимому (intrinsic-размер): для Label и Button — ширина и высота текста с padding; для Box — сумма детей по главной оси и максимум по поперечной, плюс spacing и padding; для Float — максимум ширин и максимум высот детей плюс 2·padding (его координаты детей в измерении не участвуют). В Box по главной оси AUTO резервирует ровно измеряемую величину; по поперечной —",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SIZE_AUTO"
  },
  {
    "title": "FORMA_SIZE_FILL",
    "text": "Занять свободное место. Смысл зависит от оси и контейнера: в Box по главной оси FILL делит положительный остаток между всеми FILL-детьми пропорционально их весам (по умолчанию 1 — поровну), а если остатка нет, размер становится 0; по поперечной оси FILL забирает всю поперечную область. В Float FILL по любой оси равен всей дост",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SIZE_FILL"
  },
  {
    "title": "FORMA_SIZE_FIXED",
    "text": "Фиксированный размер в логических GUI-пикселях из поля value . Допущены конечные значения ≥ 0 ; отрицательное или бесконечное значение делает конфигурацию недопустимой. FORMA_SIZE_PERCENT Доля доступной области контейнера по этой оси: value · A , где A — дос",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SIZE_FIXED"
  },
  {
    "title": "FORMA_SIZE_PERCENT",
    "text": "Доля доступной области контейнера по этой оси: value · A , где A — доступный размер (у Box по главной оси — область до вычета содержимого, по поперечной — поперечная область, в Float — вся внутренняя область). Диапазон сверху не навязан: 1.5 — полторы области; отрицательная доля недопустима ( value ≥ 0 , как у FIXED — for",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SIZE_PERCENT"
  },
  {
    "title": "FORMA_POS_PX",
    "text": "Начало виджета смещено на value логических пикселей от соответствующего края внутренней области родителя: x итог = value . Отрицательное значение законно и уводит виджет за край; с заданным пивотом в этой точке стоит не начало, а точка пивота виджета. <dt id=\"v-FORMA_PO",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_POS_PX"
  },
  {
    "title": "FORMA_POS_PERCENT",
    "text": "Начало виджета — доля от размера области: x итог = value · A , где A — доступный размер родителя по этой оси. Диапазон 0..1 не навязывается: 1.5 — это 150 % области; с пивотом сдвигается на −pivot · S . FORMA_POS_CENTER Центр виджета ст",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_POS_PERCENT"
  },
  {
    "title": "FORMA_POS_CENTER",
    "text": "Центр виджета ставится в долю области: x итог = value · A − S / 2 , где S — собственный размер виджета по этой оси. forma_pos_center(0.5f) — классическое центрирование; Box использует именно этот вариант как default для поперечной оси. FORMA_POS_END Виджет прижима",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_POS_CENTER"
  },
  {
    "title": "FORMA_POS_END",
    "text": "Виджет прижимается к концу области с отступом: x итог = A − value − S . value — расстояние между краем ребёнка и краем области (0 — вплотную). Пивот виджета игнорируется: якорится именно конец, независимо от forma_widget_set_pivot . <p class=\"se",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_POS_END"
  },
  {
    "title": "FORMA_TEXT_OVERFLOW_UNSET",
    "text": "Не задано; default — CLIP . FORMA_TEXT_OVERFLOW_CLIP Текст обрезается по границе области, без знака переполнения. FORMA_TEXT_OVERFLOW_ELLIPSIS При переполнении в конец подставляется многоточие; б",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_OVERFLOW_UNSET"
  },
  {
    "title": "FORMA_TEXT_OVERFLOW_CLIP",
    "text": "Текст обрезается по границе области, без знака переполнения. FORMA_TEXT_OVERFLOW_ELLIPSIS При переполнении в конец подставляется многоточие; буфер многоточия виджет выделяет сам (текст + 4 символа). FORMA_TEXT_OVERFLOW_WRA",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_OVERFLOW_CLIP"
  },
  {
    "title": "FORMA_TEXT_OVERFLOW_ELLIPSIS",
    "text": "При переполнении в конец подставляется многоточие; буфер многоточия виджет выделяет сам (текст + 4 символа). FORMA_TEXT_OVERFLOW_WRAP Построчный перенос по словам (разделитель — пробел) в Label: строки, не влезающие по ширине, переносятся; строки за нижней границей области не рисуются. \\n</code",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_OVERFLOW_ELLIPSIS"
  },
  {
    "title": "FORMA_TEXT_OVERFLOW_WRAP",
    "text": "Построчный перенос по словам (разделитель — пробел) в Label: строки, не влезающие по ширине, переносятся; строки за нижней границей области не рисуются. \\n в этом режиме переносом не считается. Высота Label обязана вмещать желаемое число строк. Поддерживается только Label; Button такое значение отклоняет. <dt id=\"v-FORMA_TEXT_OVERFLOW_VISIBLE\"",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_OVERFLOW_WRAP"
  },
  {
    "title": "FORMA_TEXT_OVERFLOW_VISIBLE",
    "text": "Объявлено, но не поддерживается — отклоняется валидаторами Label и Button. См. известные проблемы . <h",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_OVERFLOW_VISIBLE"
  },
  {
    "title": "FORMA_TEXT_ALIGN_UNSET",
    "text": "default — LEFT. FORMA_TEXT_ALIGN_LEFT Текст у левой границы области содержимого с учётом padding_x . FORMA_TEXT_ALIGN_CENTER Текст по горизонтали центрируется. <dt id=\"v-",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_ALIGN_UNSET"
  },
  {
    "title": "FORMA_TEXT_ALIGN_LEFT",
    "text": "Текст у левой границы области содержимого с учётом padding_x . FORMA_TEXT_ALIGN_CENTER Текст по горизонтали центрируется. FORMA_TEXT_ALIGN_RIGHT Текст прижимается к правой границе.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_ALIGN_LEFT"
  },
  {
    "title": "FORMA_TEXT_ALIGN_CENTER",
    "text": "Текст по горизонтали центрируется. FORMA_TEXT_ALIGN_RIGHT Текст прижимается к правой границе. Не путать с FormaButtonAlign и FormaSpinnerAlign : это отдельн",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_ALIGN_CENTER"
  },
  {
    "title": "FORMA_TEXT_ALIGN_RIGHT",
    "text": "Текст прижимается к правой границе. Не путать с FormaButtonAlign и FormaSpinnerAlign : это отдельные типы, хотя набор значений совпадает. <article class=\"type-entry\" id=\"t-FormaTextVertical",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_ALIGN_RIGHT"
  },
  {
    "title": "FORMA_TEXT_VERTICAL_ALIGN_UNSET",
    "text": "default — MIDDLE. FORMA_TEXT_VERTICAL_ALIGN_TOP Текст у верхнего края области. FORMA_TEXT_VERTICAL_ALIGN_MIDDLE Текст по вертикали центрируется. <dt id=\"v-FORMA_TEXT",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_VERTICAL_ALIGN_UNSET"
  },
  {
    "title": "FORMA_TEXT_VERTICAL_ALIGN_TOP",
    "text": "Текст у верхнего края области. FORMA_TEXT_VERTICAL_ALIGN_MIDDLE Текст по вертикали центрируется. FORMA_TEXT_VERTICAL_ALIGN_BOTTOM Текст у нижнего края.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_VERTICAL_ALIGN_TOP"
  },
  {
    "title": "FORMA_TEXT_VERTICAL_ALIGN_MIDDLE",
    "text": "Текст по вертикали центрируется. FORMA_TEXT_VERTICAL_ALIGN_BOTTOM Текст у нижнего края.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_VERTICAL_ALIGN_MIDDLE"
  },
  {
    "title": "FORMA_TEXT_VERTICAL_ALIGN_BOTTOM",
    "text": "Текст у нижнего края. FormaButtonAlign enum Горизонтальное выравн",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TEXT_VERTICAL_ALIGN_BOTTOM"
  },
  {
    "title": "FORMA_BUTTON_ALIGN_UNSET",
    "text": "default — CENTER. FORMA_BUTTON_ALIGN_LEFT Надпись у левого края области содержимого кнопки. FORMA_BUTTON_ALIGN_CENTER Надпись по центру. <code",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BUTTON_ALIGN_UNSET"
  },
  {
    "title": "FORMA_BUTTON_ALIGN_LEFT",
    "text": "Надпись у левого края области содержимого кнопки. FORMA_BUTTON_ALIGN_CENTER Надпись по центру. FORMA_BUTTON_ALIGN_RIGHT Надпись у правого края. <p clas",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BUTTON_ALIGN_LEFT"
  },
  {
    "title": "FORMA_BUTTON_ALIGN_CENTER",
    "text": "Надпись по центру. FORMA_BUTTON_ALIGN_RIGHT Надпись у правого края. Вертикального выравнивания у Button нет: текст всегда по середине высоты. <article class=\"type-entr",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BUTTON_ALIGN_CENTER"
  },
  {
    "title": "FORMA_BUTTON_ALIGN_RIGHT",
    "text": "Надпись у правого края. Вертикального выравнивания у Button нет: текст всегда по середине высоты. <a href=\"",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BUTTON_ALIGN_RIGHT"
  },
  {
    "title": "FORMA_SPINNER_ALIGN_UNSET",
    "text": "default — LEFT. FORMA_SPINNER_ALIGN_LEFT Текст прижат к левому краю текстовой области, индикатор — справа от неё. FORMA_SPINNER_ALIGN_CENTER Текст центрируется в доступной текстовой области; сдвиг применяется,",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SPINNER_ALIGN_UNSET"
  },
  {
    "title": "FORMA_SPINNER_ALIGN_LEFT",
    "text": "Текст прижат к левому краю текстовой области, индикатор — справа от неё. FORMA_SPINNER_ALIGN_CENTER Текст центрируется в доступной текстовой области; сдвиг применяется, только если область шире текста. FORMA_SPINNER_ALIGN_R",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SPINNER_ALIGN_LEFT"
  },
  {
    "title": "FORMA_SPINNER_ALIGN_CENTER",
    "text": "Текст центрируется в доступной текстовой области; сдвиг применяется, только если область шире текста. FORMA_SPINNER_ALIGN_RIGHT Текст прижимается к правому краю, индикатор стрелки остаётся справа от него. <article",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SPINNER_ALIGN_CENTER"
  },
  {
    "title": "FORMA_SPINNER_ALIGN_RIGHT",
    "text": "Текст прижимается к правому краю, индикатор стрелки остаётся справа от него. FormaInputFilter <span class=\"",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SPINNER_ALIGN_RIGHT"
  },
  {
    "title": "FORMA_INPUT_FILTER_UNSET",
    "text": "«Не менять» при set() ; при create() — TEXT. FORMA_INPUT_FILTER_TEXT Ограничений по символам нет (фильтр пропускает всё); действует только max_length . FORMA_INPUT_FILTER_ASCII <d",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_INPUT_FILTER_UNSET"
  },
  {
    "title": "FORMA_INPUT_FILTER_TEXT",
    "text": "Ограничений по символам нет (фильтр пропускает всё); действует только max_length . FORMA_INPUT_FILTER_ASCII Отклоняются символы с кодом больше 128. Символы 0…128, включая управляющие, допускаются. FORMA_INPUT_FIL",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_INPUT_FILTER_TEXT"
  },
  {
    "title": "FORMA_INPUT_FILTER_ASCII",
    "text": "Отклоняются символы с кодом больше 128. Символы 0…128, включая управляющие, допускаются. FORMA_INPUT_FILTER_INTEGER Разрешены 0 – 9 и - . Знак не проверяется на позицию и количество, так что строка вида --1 или - возможна; число парсится",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_INPUT_FILTER_ASCII"
  },
  {
    "title": "FORMA_INPUT_FILTER_INTEGER",
    "text": "Разрешены 0 – 9 и - . Знак не проверяется на позицию и количество, так что строка вида --1 или - возможна; число парсится приложением. FORMA_INPUT_FILTER_DECIMAL Разрешены цифры, - и . . Точка не обязана быть еди",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_INPUT_FILTER_INTEGER"
  },
  {
    "title": "FORMA_INPUT_FILTER_DECIMAL",
    "text": "Разрешены цифры, - и . . Точка не обязана быть единственной: фильтр посимвольный и не анализирует структуру числа. FORMA_INPUT_FILTER_HEXADECIMAL Разрешены 0 – 9 , a – f , A – F ; префикс 0x</cod",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_INPUT_FILTER_DECIMAL"
  },
  {
    "title": "FORMA_INPUT_FILTER_HEXADECIMAL",
    "text": "Разрешены 0 – 9 , a – f , A – F ; префикс 0x вводить нельзя. Названия INTEGER и DECIMAL не обещают целость или корректную десятичную дробь — это посимвольные наборы. Подробности:",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_INPUT_FILTER_HEXADECIMAL"
  },
  {
    "title": "FORMA_INPUT_CARET_UNSET",
    "text": "«Не менять» при set() ; при create() — LINE. FORMA_INPUT_CARET_LINE Тонкая вертикальная линия шириной cursor_width и высотой строки текста. Стиль по умолчанию. FORMA_INPUT_CARET_BLOCK <",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_INPUT_CARET_UNSET"
  },
  {
    "title": "FORMA_INPUT_CARET_LINE",
    "text": "Тонкая вертикальная линия шириной cursor_width и высотой строки текста. Стиль по умолчанию. FORMA_INPUT_CARET_BLOCK Прямоугольный курсор по ширине символа с инверсией цвета глифа под курсором. Поле конфигурации",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_INPUT_CARET_LINE"
  },
  {
    "title": "FORMA_INPUT_CARET_BLOCK",
    "text": "Прямоугольный курсор по ширине символа с инверсией цвета глифа под курсором. Поле конфигурации: Input . <article class=\"type-entry\" id=\"t-FormaImageFit\" data-search=\"FormaImageFit CONTAIN FILL COVER NONE SCALE_DOW",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_INPUT_CARET_BLOCK"
  },
  {
    "title": "FORMA_IMAGE_FIT_UNSET",
    "text": "default — CONTAIN. FORMA_IMAGE_FIT_FILL Растягивает изображение по обеим осям на всю область; пропорции не сохраняются. FORMA_IMAGE_FIT_CONTAIN Масштаб сохраняется, изображение целиком помещается в область; свободное",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_FIT_UNSET"
  },
  {
    "title": "FORMA_IMAGE_FIT_FILL",
    "text": "Растягивает изображение по обеим осям на всю область; пропорции не сохраняются. FORMA_IMAGE_FIT_CONTAIN Масштаб сохраняется, изображение целиком помещается в область; свободное место распределяется по выравниванию. FORMA_IMAGE_FIT",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_FIT_FILL"
  },
  {
    "title": "FORMA_IMAGE_FIT_CONTAIN",
    "text": "Масштаб сохраняется, изображение целиком помещается в область; свободное место распределяется по выравниванию. FORMA_IMAGE_FIT_COVER Масштаб сохраняется, но изображение заполняет область целиком, а лишнее обрезается. FORMA_IMAGE_FIT_",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_FIT_CONTAIN"
  },
  {
    "title": "FORMA_IMAGE_FIT_COVER",
    "text": "Масштаб сохраняется, но изображение заполняет область целиком, а лишнее обрезается. FORMA_IMAGE_FIT_NONE Без масштабирования: изображение рисуется в пикселях источника и обрезается по границе области. FORMA_IMAGE_FIT_SCALE_DOWN<",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_FIT_COVER"
  },
  {
    "title": "FORMA_IMAGE_FIT_NONE",
    "text": "Без масштабирования: изображение рисуется в пикселях источника и обрезается по границе области. FORMA_IMAGE_FIT_SCALE_DOWN Как CONTAIN, но без увеличения: если источник меньше области, он рисуется в своём исходном размере. <p class=\"see-als",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_FIT_NONE"
  },
  {
    "title": "FORMA_IMAGE_FIT_SCALE_DOWN",
    "text": "Как CONTAIN, но без увеличения: если источник меньше области, он рисуется в своём исходном размере. Если одна ось AUTO, а вторая FIXED, виджет сохраняет пропорции источника; см. Image . <article class=\"type-entry\"",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_FIT_SCALE_DOWN"
  },
  {
    "title": "FORMA_IMAGE_HORIZONTAL_ALIGN_UNSET",
    "text": "default — CENTER. FORMA_IMAGE_HORIZONTAL_ALIGN_LEFT Отображаемая часть прижата к левому краю области. FORMA_IMAGE_HORIZONTAL_ALIGN_CENTER Центрируется по горизонтали.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_HORIZONTAL_ALIGN_UNSET"
  },
  {
    "title": "FORMA_IMAGE_HORIZONTAL_ALIGN_LEFT",
    "text": "Отображаемая часть прижата к левому краю области. FORMA_IMAGE_HORIZONTAL_ALIGN_CENTER Центрируется по горизонтали. FORMA_IMAGE_HORIZONTAL_ALIGN_RIGHT Прижата к правому краю.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_HORIZONTAL_ALIGN_LEFT"
  },
  {
    "title": "FORMA_IMAGE_HORIZONTAL_ALIGN_CENTER",
    "text": "Центрируется по горизонтали. FORMA_IMAGE_HORIZONTAL_ALIGN_RIGHT Прижата к правому краю. Смысл имеет только когда отрисовываемое изображение уже области, то есть при CONTAIN, NONE и SCALE_DOWN.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_HORIZONTAL_ALIGN_CENTER"
  },
  {
    "title": "FORMA_IMAGE_HORIZONTAL_ALIGN_RIGHT",
    "text": "Прижата к правому краю. Смысл имеет только когда отрисовываемое изображение уже области, то есть при CONTAIN, NONE и SCALE_DOWN.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_HORIZONTAL_ALIGN_RIGHT"
  },
  {
    "title": "FORMA_IMAGE_VERTICAL_ALIGN_UNSET",
    "text": "default — MIDDLE. FORMA_IMAGE_VERTICAL_ALIGN_TOP Верх области. FORMA_IMAGE_VERTICAL_ALIGN_MIDDLE Центр по вертикали. <",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_VERTICAL_ALIGN_UNSET"
  },
  {
    "title": "FORMA_IMAGE_VERTICAL_ALIGN_TOP",
    "text": "Верх области. FORMA_IMAGE_VERTICAL_ALIGN_MIDDLE Центр по вертикали. FORMA_IMAGE_VERTICAL_ALIGN_BOTTOM Низ области.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_VERTICAL_ALIGN_TOP"
  },
  {
    "title": "FORMA_IMAGE_VERTICAL_ALIGN_MIDDLE",
    "text": "Центр по вертикали. FORMA_IMAGE_VERTICAL_ALIGN_BOTTOM Низ области.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_VERTICAL_ALIGN_MIDDLE"
  },
  {
    "title": "FORMA_IMAGE_VERTICAL_ALIGN_BOTTOM",
    "text": "Низ области. FormaBoxDirection enum Направление раскладки дет",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_IMAGE_VERTICAL_ALIGN_BOTTOM"
  },
  {
    "title": "FORMA_BOX_VERTICAL",
    "text": "default. Дети идут столбцом: главная ось — высота, поперечная — ширина. FORMA_BOX_HORIZONTAL Дети идут строкой: главная ось — ширина, поперечная — высота. Смена направления меняет, какая ось является главной, а значит и поведение <a href=\"#v-F",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BOX_VERTICAL"
  },
  {
    "title": "FORMA_BOX_HORIZONTAL",
    "text": "Дети идут строкой: главная ось — ширина, поперечная — высота. Смена направления меняет, какая ось является главной, а значит и поведение FILL у всех детей. <article class=\"type-entry\" id=\"t-FormaSeparatorStyle\" data-search=\"FormaSeparatorSty",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BOX_HORIZONTAL"
  },
  {
    "title": "FORMA_SEPARATOR_STYLE_UNSET",
    "text": "default — SOLID. FORMA_SEPARATOR_STYLE_SOLID Сплошная линия толщиной thickness . FORMA_SEPARATOR_STYLE_DASHED Штрихи длиной dash_length с промежутками gap_length .</dd",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SEPARATOR_STYLE_UNSET"
  },
  {
    "title": "FORMA_SEPARATOR_STYLE_SOLID",
    "text": "Сплошная линия толщиной thickness . FORMA_SEPARATOR_STYLE_DASHED Штрихи длиной dash_length с промежутками gap_length . FORMA_SEPARATOR_STYLE_DOTTED Квадратные точки с",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SEPARATOR_STYLE_SOLID"
  },
  {
    "title": "FORMA_SEPARATOR_STYLE_DASHED",
    "text": "Штрихи длиной dash_length с промежутками gap_length . FORMA_SEPARATOR_STYLE_DOTTED Квадратные точки со стороной min(thickness, длина) и промежутком gap_length ; dash_length игнорируется.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SEPARATOR_STYLE_DASHED"
  },
  {
    "title": "FORMA_SEPARATOR_STYLE_DOTTED",
    "text": "Квадратные точки со стороной min(thickness, длина) и промежутком gap_length ; dash_length игнорируется. Узор не рисуется, если длина линии или толщина равны нулю; если thickness больше поперечного размера, он ограничивается им.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SEPARATOR_STYLE_DOTTED"
  },
  {
    "title": "FORMA_SEPARATOR_ORIENTATION_UNSET",
    "text": "default — HORIZONTAL. FORMA_SEPARATOR_HORIZONTAL Горизонтальная линия: intrinsic-размер — ширина 0 (то есть FILL по умолчанию не даёт ширины), высота равна thickness . FORMA_SEPARATOR_VERTICAL Верт",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SEPARATOR_ORIENTATION_UNSET"
  },
  {
    "title": "FORMA_SEPARATOR_HORIZONTAL",
    "text": "Горизонтальная линия: intrinsic-размер — ширина 0 (то есть FILL по умолчанию не даёт ширины), высота равна thickness . FORMA_SEPARATOR_VERTICAL Вертикальная линия: ширина равна thickness , высота 0. Чтобы линия была видна, задайте хотя бы одну ось через <a href=\"#v-FORMA_SIZE_",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SEPARATOR_HORIZONTAL"
  },
  {
    "title": "FORMA_SEPARATOR_VERTICAL",
    "text": "Вертикальная линия: ширина равна thickness , высота 0. Чтобы линия была видна, задайте хотя бы одну ось через FIXED или FILL . <article class=\"type-entry\" id=\"t-FormaEffectType\" data-search=\"FormaEffectType FORMA_EFFECT_NONE FO",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_SEPARATOR_VERTICAL"
  },
  {
    "title": "FORMA_EFFECT_NONE",
    "text": "Нулевое значение перечисления и единственное, которое ни к чему не обязывает. Переданное как единственный элемент списка ( count == 1 ) оно делает конфигурацию недопустимой: валидация принимает только FORMA_EFFECT_GAUSS_BACKDROP . Чтобы удалить уже назначенный эффект, нужен forma_effects_clear() , а не это значени",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EFFECT_NONE"
  },
  {
    "title": "FORMA_EFFECT_GAUSS_BACKDROP",
    "text": "Гауссово размытие фона: размывается та область кадра, которая была нарисована до этого виджета, то есть содержимое с более низким z-порядком. Радиус берётся из value.gauss_backdrop.radius и задаётся в логических GUI-пикселях. <article class=\"type-entry\" id=\"t-FormaUIKind\" data-searc",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EFFECT_GAUSS_BACKDROP"
  },
  {
    "title": "FORMA_UI_NONE",
    "text": "Не указан. В FormaUIResult.kind означает «вне контекста ошибки» (например, отказ по NULL-аргументам). FORMA_UI_BOX Контейнер Box ( .box , макрос FUI_BOX ). Единственный допустимый корень <a href=\"api-declarative.html#f",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_NONE"
  },
  {
    "title": "FORMA_UI_BOX",
    "text": "Контейнер Box ( .box , макрос FUI_BOX ). Единственный допустимый корень forma_ui_build вместе с FLOAT. FORMA_UI_FLOAT Контейнер FloatLayout ( .fbox</",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_BOX"
  },
  {
    "title": "FORMA_UI_FLOAT",
    "text": "Контейнер FloatLayout ( .fbox , макрос FUI_FLOAT ). FORMA_UI_LABEL Метка Label ( .label , макрос FUI_LABEL ). Детей не принимает: поддерево под ней — ошибка FORMA_UI_ERR_ADD . <",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_FLOAT"
  },
  {
    "title": "FORMA_UI_LABEL",
    "text": "Метка Label ( .label , макрос FUI_LABEL ). Детей не принимает: поддерево под ней — ошибка FORMA_UI_ERR_ADD . FORMA_UI_BUTTON Кнопка Button ( .button , макрос FUI_BUTTON ). FORMA_UI_INPUT<",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_LABEL"
  },
  {
    "title": "FORMA_UI_BUTTON",
    "text": "Кнопка Button ( .button , макрос FUI_BUTTON ). FORMA_UI_INPUT Поле ввода Input ( .input , макрос FUI_INPUT ). FORMA_UI_CHECKBOX Флажок Checkbox ( .checkbox , макрос",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_BUTTON"
  },
  {
    "title": "FORMA_UI_INPUT",
    "text": "Поле ввода Input ( .input , макрос FUI_INPUT ). FORMA_UI_CHECKBOX Флажок Checkbox ( .checkbox , макрос FUI_CHECKBOX ). FORMA_UI_SWITCH Переключатель Switch ( .switch_cfg",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_INPUT"
  },
  {
    "title": "FORMA_UI_CHECKBOX",
    "text": "Флажок Checkbox ( .checkbox , макрос FUI_CHECKBOX ). FORMA_UI_SWITCH Переключатель Switch ( .switch_cfg , макрос FUI_SWITCH ). FORMA_UI_SLIDER Ползунок Slider ( .slider , м",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_CHECKBOX"
  },
  {
    "title": "FORMA_UI_SWITCH",
    "text": "Переключатель Switch ( .switch_cfg , макрос FUI_SWITCH ). FORMA_UI_SLIDER Ползунок Slider ( .slider , макрос FUI_SLIDER ). FORMA_UI_SPINNER Счётчик Spinner ( .spinner , ма",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_SWITCH"
  },
  {
    "title": "FORMA_UI_SLIDER",
    "text": "Ползунок Slider ( .slider , макрос FUI_SLIDER ). FORMA_UI_SPINNER Счётчик Spinner ( .spinner , макрос FUI_SPINNER ). FORMA_UI_PROGRESS Индикатор прогресса Progress ( .progress",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_SLIDER"
  },
  {
    "title": "FORMA_UI_SPINNER",
    "text": "Счётчик Spinner ( .spinner , макрос FUI_SPINNER ). FORMA_UI_PROGRESS Индикатор прогресса Progress ( .progress , макрос FUI_PROGRESS ). FORMA_UI_IMAGE Изображение Image ( .image<",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_SPINNER"
  },
  {
    "title": "FORMA_UI_PROGRESS",
    "text": "Индикатор прогресса Progress ( .progress , макрос FUI_PROGRESS ). FORMA_UI_IMAGE Изображение Image ( .image , макрос FUI_IMAGE ). FORMA_UI_SEPARATOR Разделитель Separator ( .se",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_PROGRESS"
  },
  {
    "title": "FORMA_UI_IMAGE",
    "text": "Изображение Image ( .image , макрос FUI_IMAGE ). FORMA_UI_SEPARATOR Разделитель Separator ( .separator , макрос FUI_SEPARATOR ). FORMA_UI_RECYCLER Список <a href=\"widget-recycler",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_IMAGE"
  },
  {
    "title": "FORMA_UI_SEPARATOR",
    "text": "Разделитель Separator ( .separator , макрос FUI_SEPARATOR ). FORMA_UI_RECYCLER Список RecyclerView ( .recycler , макрос FUI_RECYCLER ). Шаблоны регистрируются обычным forma_recycler_add_template пос",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_SEPARATOR"
  },
  {
    "title": "FORMA_UI_RECYCLER",
    "text": "Список RecyclerView ( .recycler , макрос FUI_RECYCLER ). Шаблоны регистрируются обычным forma_recycler_add_template после построения — у полученного через .out виджета. FORMA_UI_COMPONENT Компонент-функция (",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_RECYCLER"
  },
  {
    "title": "FORMA_UI_COMPONENT",
    "text": "Компонент-функция ( .component , макрос FUI_COMPONENT ): walker вызывает её в точке узла, и она достраивает содержимое под текущий parent сама. В FormaUIResult.root для такого узла возвращается NULL. <article class=\"type-entry\" id=\"t-FormaUIError\" dat",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_COMPONENT"
  },
  {
    "title": "FORMA_UI_OK",
    "text": "Материализация завершилась успешно; root результата указывает на построенное поддерево (для component-узлов — NULL). FORMA_UI_ERR_NULL NULL window/parent/node либо конфигурация вызова; kind результата — FORMA_UI_NONE .",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_OK"
  },
  {
    "title": "FORMA_UI_ERR_NULL",
    "text": "NULL window/parent/node либо конфигурация вызова; kind результата — FORMA_UI_NONE . FORMA_UI_ERR_KIND Неизвестное значение FormaUIKind (не результат ни одного макроса FUI_* ). <dt id=\"v-FORMA",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_NULL"
  },
  {
    "title": "FORMA_UI_ERR_KIND",
    "text": "Неизвестное значение FormaUIKind (не результат ни одного макроса FUI_* ). FORMA_UI_ERR_CONFIG_MISSING Для kind не задана конфигурация: узел без поля .box / .label /… или компонент без build .",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_KIND"
  },
  {
    "title": "FORMA_UI_ERR_CONFIG_MISSING",
    "text": "Для kind не задана конфигурация: узел без поля .box / .label /… или компонент без build . FORMA_UI_ERR_PROPERTY Свойство узла отклонено setter'ом: weight ≤ 0 или не число, нечисловая pos_x / pos_y , font чужого Window, у",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_CONFIG_MISSING"
  },
  {
    "title": "FORMA_UI_ERR_PROPERTY",
    "text": "Свойство узла отклонено setter'ом: weight ≤ 0 или не число, нечисловая pos_x / pos_y , font чужого Window, узел .meta_titlebar_self = true скрыт (скрытый предок) или не в дереве в момент назначения. FORMA_UI_ERR_CREATE Конструктор виджета верну",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_PROPERTY"
  },
  {
    "title": "FORMA_UI_ERR_CREATE",
    "text": "Конструктор виджета вернул NULL: OOM или невалидная конфигурация (например, недопустимое имя). Частично построенное поддерево откатывается вызывающей функцией. FORMA_UI_ERR_ADD forma_widget_add отклонил добавление: parent не принимает детей, виджет уже в дереве",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_CREATE"
  },
  {
    "title": "FORMA_UI_ERR_ADD",
    "text": "forma_widget_add отклонил добавление: parent не принимает детей, виджет уже в дереве — либо вызов сделан во время dispatch событий (см. forma_ui_add ). FORMA_UI_ERR_EVENT Подписка .events отклонена (н",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_ADD"
  },
  {
    "title": "FORMA_UI_ERR_EVENT",
    "text": "Подписка .events отклонена (нехватка памяти). FORMA_UI_ERR_DEPTH Глубина дерева превысила установленный предел — 64 узла. FORMA_UI_ERR_ROOT_KIND forma_ui_build<",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_EVENT"
  },
  {
    "title": "FORMA_UI_ERR_DEPTH",
    "text": "Глубина дерева превысила установленный предел — 64 узла. FORMA_UI_ERR_ROOT_KIND forma_ui_build : корень не BOX и не FLOAT. FORMA_UI_ERR_ROOT_INSTALL <a href=\"api-d",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_DEPTH"
  },
  {
    "title": "FORMA_UI_ERR_ROOT_KIND",
    "text": "forma_ui_build : корень не BOX и не FLOAT. FORMA_UI_ERR_ROOT_INSTALL forma_ui_build : forma_window_set_root отклонён — окно в кадре, уничтожается либо",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_ROOT_KIND"
  },
  {
    "title": "FORMA_UI_ERR_ROOT_INSTALL",
    "text": "forma_ui_build : forma_window_set_root отклонён — окно в кадре, уничтожается либо дерево отказало; старый корень при этом уже заменён. FORMA_UI_ERR_COMPONENT Компонент-функция вернула неудачу; её диагно",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_ROOT_INSTALL"
  },
  {
    "title": "FORMA_UI_ERR_COMPONENT",
    "text": "Компонент-функция вернула неудачу; её диагностика пробрасывается как есть. Откат остального дерева выполняет вызывающая функция. FORMA_UI_ERR_THREAD Вызов сделан из потока, не являющегося владельцем runtime (см. потоковую модель ). Материализация не начата: ни один уз",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_COMPONENT"
  },
  {
    "title": "FORMA_UI_ERR_THREAD",
    "text": "Вызов сделан из потока, не являющегося владельцем runtime (см. потоковую модель ). Материализация не начата: ни один узел не построен, root результата — NULL, kind — FORMA_UI_NONE. FORMA_UI_ERR_META Два и более узла одного декларативного описан",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_THREAD"
  },
  {
    "title": "FORMA_UI_ERR_META",
    "text": "Два и более узла одного декларативного описания несут .meta_titlebar_self = true — конфликтующая «последняя победа» исключена: диагностика приходит до создания каких-либо виджетов, окно не затронуто, заполненные .out очищены. Диагностика ( kind / depth / child_index ) указывает на второй конфликтующий узел. Назначения в разных выз",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_UI_ERR_META"
  },
  {
    "title": "FORMA_BOX_JUSTIFY_START",
    "text": "default. Дети идут подряд от начала главной оси; свободное место остаётся в конце. Повторяет историческое поведение Box. FORMA_BOX_JUSTIFY_CENTER Блок детей целиком сдвигается на половину свободного места. FORMA_BOX_JUSTIFY_END</",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BOX_JUSTIFY_START"
  },
  {
    "title": "FORMA_BOX_JUSTIFY_CENTER",
    "text": "Блок детей целиком сдвигается на половину свободного места. FORMA_BOX_JUSTIFY_END Блок детей прижимается к концу главной оси. FORMA_BOX_JUSTIFY_SPACE_BETWEEN Свободное место делится на равные промежутки",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BOX_JUSTIFY_CENTER"
  },
  {
    "title": "FORMA_BOX_JUSTIFY_END",
    "text": "Блок детей прижимается к концу главной оси. FORMA_BOX_JUSTIFY_SPACE_BETWEEN Свободное место делится на равные промежутки между детьми; перед первым и после последнего промежутка нет. При одном ребёнке ведёт себя как START. <dt id=\"v-FORMA_BOX_JUSTIFY_S",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BOX_JUSTIFY_END"
  },
  {
    "title": "FORMA_BOX_JUSTIFY_SPACE_BETWEEN",
    "text": "Свободное место делится на равные промежутки между детьми; перед первым и после последнего промежутка нет. При одном ребёнке ведёт себя как START. FORMA_BOX_JUSTIFY_SPACE_EVENLY Свободное место делится на n + 1 равных промежутков — в том числе перед первым и после последне",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BOX_JUSTIFY_SPACE_BETWEEN"
  },
  {
    "title": "FORMA_BOX_JUSTIFY_SPACE_EVENLY",
    "text": "Свободное место делится на n + 1 равных промежутков — в том числе перед первым и после последнего ребёнка. Свободное место считается после вычета содержимого (размеров детей, их spacing ) и существует только при положительном остатке: режимы FILL -детей по главной оси и п",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_BOX_JUSTIFY_SPACE_EVENLY"
  },
  {
    "title": "FORMA_WIDGET_REORDER_TO_FRONT",
    "text": "Перенести в конец цепочки siblings: рисуется последним (поверх остальных), во ввод обрабатывается первым. FORMA_WIDGET_REORDER_TO_BACK Перенести в начало цепочки: рисуется первым (под остальными), во ввод — последним.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_WIDGET_REORDER_TO_FRONT"
  },
  {
    "title": "FORMA_WIDGET_REORDER_TO_BACK",
    "text": "Перенести в начало цепочки: рисуется первым (под остальными), во ввод — последним. FORMA_WIDGET_REORDER_FORWARD Сдвинуть на одну позицию к концу цепочки. FORMA_WIDGET_REORDER_BACKWARD Сдвинуть на одну п",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_WIDGET_REORDER_TO_BACK"
  },
  {
    "title": "FORMA_WIDGET_REORDER_FORWARD",
    "text": "Сдвинуть на одну позицию к концу цепочки. FORMA_WIDGET_REORDER_BACKWARD Сдвинуть на одну позицию к началу цепочки. Для крайнего виджета FORWARD/BACKWARD — no-op с true . Родитель и поддерево не меняются; меняется только по",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_WIDGET_REORDER_FORWARD"
  },
  {
    "title": "FORMA_WIDGET_REORDER_BACKWARD",
    "text": "Сдвинуть на одну позицию к началу цепочки. Для крайнего виджета FORWARD/BACKWARD — no-op с true . Родитель и поддерево не меняются; меняется только порядок, который определяет также обход фокуса. <article class=\"type-entry\" id=\"t-FormaSpinnerValues\" data-search=",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_WIDGET_REORDER_BACKWARD"
  },
  {
    "title": "FORMA_EVENT_MOUSE_MOVE",
    "text": "Курсор переместился; координаты в as.mouse_move , logical space. FORMA_EVENT_MOUSE_DOWN Кнопка нажата; as.mouse_button несёт номер кнопки, координаты и счётчик кликов платформы. FORMA_EVENT_MOUSE_UP </",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_MOUSE_MOVE"
  },
  {
    "title": "FORMA_EVENT_MOUSE_DOWN",
    "text": "Кнопка нажата; as.mouse_button несёт номер кнопки, координаты и счётчик кликов платформы. FORMA_EVENT_MOUSE_UP Кнопка отпущена; as.mouse_button . При drag DRAG_END доставляется раньше MOUSE_UP того же события.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_MOUSE_DOWN"
  },
  {
    "title": "FORMA_EVENT_MOUSE_UP",
    "text": "Кнопка отпущена; as.mouse_button . При drag DRAG_END доставляется раньше MOUSE_UP того же события. FORMA_EVENT_MOUSE_DOUBLE_CLICK Повторный клик: счётчик кликов платформы достиг 2; as.mouse_button.clicks == 2 .",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_MOUSE_UP"
  },
  {
    "title": "FORMA_EVENT_MOUSE_DOUBLE_CLICK",
    "text": "Повторный клик: счётчик кликов платформы достиг 2; as.mouse_button.clicks == 2 . FORMA_EVENT_MOUSE_WHEEL Прокрутка колеса; as.wheel несёт дельты и признак flipped (инвертированная прокрутка). FORMA_EVENT",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_MOUSE_DOUBLE_CLICK"
  },
  {
    "title": "FORMA_EVENT_MOUSE_WHEEL",
    "text": "Прокрутка колеса; as.wheel несёт дельты и признак flipped (инвертированная прокрутка). FORMA_EVENT_MOUSE_ENTER Курсор вошёл в виджет-цель; производится сменой цели под курсором, отдельного raw-события платформы нет. <code",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_MOUSE_WHEEL"
  },
  {
    "title": "FORMA_EVENT_MOUSE_ENTER",
    "text": "Курсор вошёл в виджет-цель; производится сменой цели под курсором, отдельного raw-события платформы нет. FORMA_EVENT_MOUSE_LEAVE Курсор покинул виджет-цель; производится той же сменой цели. FORMA_EVENT_KEY_DOWN Клави",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_MOUSE_ENTER"
  },
  {
    "title": "FORMA_EVENT_MOUSE_LEAVE",
    "text": "Курсор покинул виджет-цель; производится той же сменой цели. FORMA_EVENT_KEY_DOWN Клавиша нажата, window-level событие ( target_kind == NONE ); as.key передаёт коды SDL3 как есть: keycode/scancode/mods, down, repeat. <",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_MOUSE_LEAVE"
  },
  {
    "title": "FORMA_EVENT_KEY_DOWN",
    "text": "Клавиша нажата, window-level событие ( target_kind == NONE ); as.key передаёт коды SDL3 как есть: keycode/scancode/mods, down, repeat. FORMA_EVENT_KEY_UP Клавиша отпущена, window-level; as.key . F",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_KEY_DOWN"
  },
  {
    "title": "FORMA_EVENT_KEY_UP",
    "text": "Клавиша отпущена, window-level; as.key . FORMA_EVENT_WINDOW_FOCUS Окно получило или потеряло фокус; as.window_focus.gained . Потеря фокуса окна сбрасывает состояние drag. FORMA_EVENT_TEXT_INPUT </dt",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_KEY_UP"
  },
  {
    "title": "FORMA_EVENT_WINDOW_FOCUS",
    "text": "Окно получило или потеряло фокус; as.window_focus.gained . Потеря фокуса окна сбрасывает состояние drag. FORMA_EVENT_TEXT_INPUT Текстовый ввод платформы, window-level; as.text_input несёт UTF-8 строку и её длину в байтах. Указатель text валиден только внутри callba",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_WINDOW_FOCUS"
  },
  {
    "title": "FORMA_EVENT_TEXT_INPUT",
    "text": "Текстовый ввод платформы, window-level; as.text_input несёт UTF-8 строку и её длину в байтах. Указатель text валиден только внутри callback. FORMA_EVENT_WINDOW_RESIZED Клиентская область окна изменила размер, window-level; as.window_resized несёт логический ра",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_TEXT_INPUT"
  },
  {
    "title": "FORMA_EVENT_WINDOW_RESIZED",
    "text": "Клиентская область окна изменила размер, window-level; as.window_resized несёт логический размер (width, height). FORMA_EVENT_WINDOW_CLOSE_REQUESTED Платформа запросила закрытие окна, window-level. Запрос отменяется через default_prevented : окно остаётся открытым,",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_WINDOW_RESIZED"
  },
  {
    "title": "FORMA_EVENT_WINDOW_CLOSE_REQUESTED",
    "text": "Платформа запросила закрытие окна, window-level. Запрос отменяется через default_prevented : окно остаётся открытым, следующий запрос доставляется заново; без отмены после ближайшего кадра forma_window_is_open возвращает false . Программное forma_window_destroy отм",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_WINDOW_CLOSE_REQUESTED"
  },
  {
    "title": "FORMA_EVENT_DROP_FILE",
    "text": "Пользователь перетащил файл в окно, window-level ( target_kind == NONE ). as.drop несёт путь одного файла (UTF-8) и точку drop в logical space; несколько файлов приходят отдельными событиями в порядке перечисления платформы. Подписка — forma_window_on (подписка виджета отклоняется); built-in действия нет, отмене не подл",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_DROP_FILE"
  },
  {
    "title": "FORMA_EVENT_DROP_TEXT",
    "text": "В окно перетащен текст, window-level; as.drop.data несёт UTF-8 строку и точку drop в logical space. Строка и путь файла валидны до следующего кадра — копируйте нужные данные внутри callback. FORMA_EVENT_DRAG_START Началось перетаскивание: движение превысило <a href=\"#c-FORMA_EVENT_DRAG_THR",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_DROP_TEXT"
  },
  {
    "title": "FORMA_EVENT_DRAG_START",
    "text": "Началось перетаскивание: движение превысило FORMA_EVENT_DRAG_THRESHOLD от точки нажатия. Доставляется один раз, as.drag с нулевыми смещениями. FORMA_EVENT_DRAG_MOVE Перетаскивание продолжается; as.drag несёт текущий курсор, точку нача",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_DRAG_START"
  },
  {
    "title": "FORMA_EVENT_DRAG_MOVE",
    "text": "Перетаскивание продолжается; as.drag несёт текущий курсор, точку начала и смещения (dx/dy, last_dx/last_dy). FORMA_EVENT_DRAG_END Перетаскивание завершено отпусканием той же кнопки; as.drag . Отключение или удаление владельца отменяет drag без callback по невалидной цели.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_DRAG_MOVE"
  },
  {
    "title": "FORMA_EVENT_DRAG_END",
    "text": "Перетаскивание завершено отпусканием той же кнопки; as.drag . Отключение или удаление владельца отменяет drag без callback по невалидной цели.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_DRAG_END"
  },
  {
    "title": "FORMA_EVENT_TARGET_NONE",
    "text": "Window-level событие (клавиатура, фокус) либо точка без регионов; target == NULL . Событие доступно sink'у окна и window-level подпискам. FORMA_EVENT_TARGET_BLOCKED Точка занята overlay/popup; событие не достигает лежащего под ней виджета, target == NULL .",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_TARGET_NONE"
  },
  {
    "title": "FORMA_EVENT_TARGET_BLOCKED",
    "text": "Точка занята overlay/popup; событие не достигает лежащего под ней виджета, target == NULL . FORMA_EVENT_TARGET_WIDGET Живой виджет-цель; target указывает на него, target_enabled — доступен ли он для ввода. <",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_TARGET_BLOCKED"
  },
  {
    "title": "FORMA_EVENT_TARGET_WIDGET",
    "text": "Живой виджет-цель; target указывает на него, target_enabled — доступен ли он для ввода. FormaEvent <span",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_EVENT_TARGET_WIDGET"
  },
  {
    "title": "FORMA_USER_FOLDER_HOME",
    "text": "Домашний каталог пользователя. FORMA_USER_FOLDER_DESKTOP Рабочий стол. FORMA_USER_FOLDER_DOCUMENTS Документы. FORMA_USER_FOLDER_D",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_HOME"
  },
  {
    "title": "FORMA_USER_FOLDER_DESKTOP",
    "text": "Рабочий стол. FORMA_USER_FOLDER_DOCUMENTS Документы. FORMA_USER_FOLDER_DOWNLOADS Загрузки. FORMA_USER_FOLDER_MUSIC М",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_DESKTOP"
  },
  {
    "title": "FORMA_USER_FOLDER_DOCUMENTS",
    "text": "Документы. FORMA_USER_FOLDER_DOWNLOADS Загрузки. FORMA_USER_FOLDER_MUSIC Музыка. FORMA_USER_FOLDER_PICTURES Изображен",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_DOCUMENTS"
  },
  {
    "title": "FORMA_USER_FOLDER_DOWNLOADS",
    "text": "Загрузки. FORMA_USER_FOLDER_MUSIC Музыка. FORMA_USER_FOLDER_PICTURES Изображения. FORMA_USER_FOLDER_PUBLIC_SHARE О",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_DOWNLOADS"
  },
  {
    "title": "FORMA_USER_FOLDER_MUSIC",
    "text": "Музыка. FORMA_USER_FOLDER_PICTURES Изображения. FORMA_USER_FOLDER_PUBLIC_SHARE Общий публичный каталог. FORMA_USER_FOLDER_S",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_MUSIC"
  },
  {
    "title": "FORMA_USER_FOLDER_PICTURES",
    "text": "Изображения. FORMA_USER_FOLDER_PUBLIC_SHARE Общий публичный каталог. FORMA_USER_FOLDER_SCREENSHOTS Снимки экрана. FORMA_US",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_PICTURES"
  },
  {
    "title": "FORMA_USER_FOLDER_PUBLIC_SHARE",
    "text": "Общий публичный каталог. FORMA_USER_FOLDER_SCREENSHOTS Снимки экрана. FORMA_USER_FOLDER_TEMPLATES Шаблоны. FORMA_USER_FOLDER_VID",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_PUBLIC_SHARE"
  },
  {
    "title": "FORMA_USER_FOLDER_SCREENSHOTS",
    "text": "Снимки экрана. FORMA_USER_FOLDER_TEMPLATES Шаблоны. FORMA_USER_FOLDER_VIDEOS Видео. <article class=\"type-entry\" id=\"t-Form",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_SCREENSHOTS"
  },
  {
    "title": "FORMA_USER_FOLDER_TEMPLATES",
    "text": "Шаблоны. FORMA_USER_FOLDER_VIDEOS Видео. <a href=\"",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_TEMPLATES"
  },
  {
    "title": "FORMA_USER_FOLDER_VIDEOS",
    "text": "Видео. FormaProgressState enum Состояние инди",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_USER_FOLDER_VIDEOS"
  },
  {
    "title": "FORMA_PROGRESS_NONE",
    "text": "default. Индикатор не показан. FORMA_PROGRESS_INDETERMINATE Неопределённый прогресс: занятость без измеримого хода. FORMA_PROGRESS_NORMAL Обычный прогресс: значение задаётся <a href=\"api-window.html#forma_windo",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_PROGRESS_NONE"
  },
  {
    "title": "FORMA_PROGRESS_INDETERMINATE",
    "text": "Неопределённый прогресс: занятость без измеримого хода. FORMA_PROGRESS_NORMAL Обычный прогресс: значение задаётся forma_window_set_progress_value . FORMA_PROGRESS_PAUSED</",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_PROGRESS_INDETERMINATE"
  },
  {
    "title": "FORMA_PROGRESS_NORMAL",
    "text": "Обычный прогресс: значение задаётся forma_window_set_progress_value . FORMA_PROGRESS_PAUSED Пауза (жёлтый индикатор на Windows). FORMA_PROGRESS_ERROR Ошибка",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_PROGRESS_NORMAL"
  },
  {
    "title": "FORMA_PROGRESS_PAUSED",
    "text": "Пауза (жёлтый индикатор на Windows). FORMA_PROGRESS_ERROR Ошибка (красный индикатор на Windows). <article class=\"type-entry\" id=\"t-FormaFlashOperation\" data-search=\"FormaFlashOperation мигание панели задач flash window",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_PROGRESS_PAUSED"
  },
  {
    "title": "FORMA_PROGRESS_ERROR",
    "text": "Ошибка (красный индикатор на Windows). FormaFlashOperation enum",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_PROGRESS_ERROR"
  },
  {
    "title": "FORMA_FLASH_CANCEL",
    "text": "default. Остановить активное мигание. FORMA_FLASH_BRIEFLY Однократное мигание. FORMA_FLASH_UNTIL_FOCUSED Мигание до получения окном фокуса.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_FLASH_CANCEL"
  },
  {
    "title": "FORMA_FLASH_BRIEFLY",
    "text": "Однократное мигание. FORMA_FLASH_UNTIL_FOCUSED Мигание до получения окном фокуса. <article class=\"type-entry\" id=\"t-FormaTooltipStyle\" data-search=\"FormaTooltipStyle стиль tooltip подсказка background text_color fo",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_FLASH_BRIEFLY"
  },
  {
    "title": "FORMA_FLASH_UNTIL_FOCUSED",
    "text": "Мигание до получения окном фокуса. FormaTooltipStyle <span cl",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_FLASH_UNTIL_FOCUSED"
  },
  {
    "title": "FORMA_FILE_DIALOG_OPEN",
    "text": "default. Выбор существующего файла или файлов. FORMA_FILE_DIALOG_SAVE Выбор имени для сохранения. FORMA_FILE_DIALOG_OPEN_FOLDER Выбор каталога; filters при этом игнорируются.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_FILE_DIALOG_OPEN"
  },
  {
    "title": "FORMA_FILE_DIALOG_SAVE",
    "text": "Выбор имени для сохранения. FORMA_FILE_DIALOG_OPEN_FOLDER Выбор каталога; filters при этом игнорируются. <article class=\"type-entry\" id=\"t-FormaTrayEntryType\" data-search=\"FormaTrayEntryType tray п",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_FILE_DIALOG_SAVE"
  },
  {
    "title": "FORMA_FILE_DIALOG_OPEN_FOLDER",
    "text": "Выбор каталога; filters при этом игнорируются. FormaTrayEntryType enum </h4",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_FILE_DIALOG_OPEN_FOLDER"
  },
  {
    "title": "FORMA_TRAY_BUTTON",
    "text": "default. Обычный пункт меню; непустой label обязателен. FORMA_TRAY_CHECKBOX Пункт с отметкой; состояние меняется forma_tray_entry_set_checked . FORMA_TRAY_SEPARATOR",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TRAY_BUTTON"
  },
  {
    "title": "FORMA_TRAY_CHECKBOX",
    "text": "Пункт с отметкой; состояние меняется forma_tray_entry_set_checked . FORMA_TRAY_SEPARATOR Разделитель; остальные поля конфигурации игнорируются. <article class=\"t",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TRAY_CHECKBOX"
  },
  {
    "title": "FORMA_TRAY_SEPARATOR",
    "text": "Разделитель; остальные поля конфигурации игнорируются. FormaFileDialogFilter value ty",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_TRAY_SEPARATOR"
  },
  {
    "title": "FORMA_SPINNER_NO_SELECTION",
    "text": "SIZE_MAX . Легальное значение index в FormaSpinnerSelection и в аргументе обработчика выбора; проще задать через forma_spinner_no_selection() . FORMA_COUNT_OF(array) Количество элементов",
    "kind": "Константа",
    "url": "api-types.html#c-FORMA_SPINNER_NO_SELECTION"
  },
  {
    "title": "FORMA_COUNT_OF(array)",
    "text": "Количество элементов статического массива; удобен для пары items/count у Spinner. Не работает с указателями на массив. forma_effects(...) Макрос, а не функция: раскрывается в составной литерал (FormaEffects){ .items = (const FormaEffect[]){…}, .count = …, .set = true } . Массив-литерал живё",
    "kind": "Константа",
    "url": "api-types.html#c-FORMA_COUNT_OF"
  },
  {
    "title": "forma_effects(...)",
    "text": "Макрос, а не функция: раскрывается в составной литерал (FormaEffects){ .items = (const FormaEffect[]){…}, .count = …, .set = true } . Массив-литерал живёт до конца полного выражения, поэтому макрос уместно передавать прямо в аргументы ( forma_box_create(window, forma_box_config(.effects = forma_effects(forma_effect_gauss_backdrop(forma_metric(20.0f))))) ). Сохранять",
    "kind": "Константа",
    "url": "api-types.html#c-forma_effects"
  },
  {
    "title": "FORMA_GAUSS_BACKDROP_MAX_RADIUS",
    "text": "64.0f — максимальный логический радиус Gaussian Backdrop. Больше — конфигурация недопустима. В пикселях framebuffer радиус умножается на DPI-масштаб, а шейдер первой версии останавливается на 192 тексельных отсчётах, поэтому при очень крупном масштабе размытие может молча не отрисоваться. forma_constraints(...)</",
    "kind": "Константа",
    "url": "api-types.html#c-FORMA_GAUSS_BACKDROP_MAX_RADIUS"
  },
  {
    "title": "forma_constraints(...)",
    "text": "Макрос, а не функция: раскрывается в адрес составного литерала &(FormaConstraints){__VA_ARGS__} . Удобен для forma_widget_set_constraints и одноимённых полей конфигураций: forma_widget_set_constraints(w, forma_constraints(.max_width = forma_metric(300.0f))) . Временная жизнь литерала ограничена полным в",
    "kind": "Константа",
    "url": "api-types.html#c-forma_constraints"
  },
  {
    "title": "FORMA_EVENT_DRAG_THRESHOLD",
    "text": "4.0f — евклидово расстояние в logical space от точки MOUSE_DOWN, по превышении которого потенциальный drag становится DRAG_START (строгое превышение: расстояние, равное порогу, drag не начинает). Порог задан в тех же координатах, что и события, поэтому не зависит от ui_scale и физического размера окна; обычное нажатие с микродвижениями",
    "kind": "Константа",
    "url": "api-types.html#c-FORMA_EVENT_DRAG_THRESHOLD"
  },
  {
    "title": "forma_file_dialog_config(...)",
    "text": "Макрос, а не функция: раскрывается в адрес составного литерала &(FormaFileDialogConfig){__VA_ARGS__} для forma_window_show_file_dialog (в C++ — static_cast -вариант с тем же смыслом). Временная жизнь литерала ограничена полным выражением, поэтому макрос уместно передавать прямо в аргументы; конфигурац",
    "kind": "Константа",
    "url": "api-types.html#c-forma_file_dialog_config"
  },
  {
    "title": "forma_tray_config(...)",
    "text": "Макрос, а не функция: раскрывается в адрес составного литерала &(FormaTrayConfig){__VA_ARGS__} для forma_window_tray_create . Временная жизнь литерала ограничена полным выражением: пункты ( FormaTrayEntryConfig ) удобно передавать массивом-литералом внутри того же вызова; строки SDL копирует при создании.</d",
    "kind": "Константа",
    "url": "api-types.html#c-forma_tray_config"
  },
  {
    "title": "forma_tooltip_config(...)",
    "text": "Макрос, а не функция: раскрывается в адрес составного литерала &(FormaTooltipStyle){ .forma_reserved = false, __VA_ARGS__ } для forma_window_set_tooltip_style . Временная жизнь литерала ограничена полным выражением, поэтому макрос уместно передавать прямо в аргументы; поля значений копируются при вызове.",
    "kind": "Константа",
    "url": "api-types.html#c-forma_tooltip_config"
  },
  {
    "title": "FORMA_DIAG_OFF = 0",
    "text": "Выработка отключена: записи не создаются, op_id не расходуются, счётчики не двигаются. error-cursor и чтение кольца продолжают обслуживать накопленное до OFF. FORMA_DIAG_ERRORS = 1 По умолчанию. Пишутся ERROR/CAUSE/SECONDARY. FOR",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_OFF"
  },
  {
    "title": "FORMA_DIAG_ERRORS = 1",
    "text": "По умолчанию. Пишутся ERROR/CAUSE/SECONDARY. FORMA_DIAG_FULL = 2 Все виды, включая STEP/INFO. <article class=\"type-entry\" id=\"t-FormaDiagKind\" data-search=\"FormaDiagKind FORMA_DIAG_KIND_STEP FORMA_DIAG_KIND_CAUSE FORMA_DIAG_",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_ERRORS"
  },
  {
    "title": "FORMA_DIAG_FULL = 2",
    "text": "Все виды, включая STEP/INFO. FormaDiagKind <",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_FULL"
  },
  {
    "title": "FORMA_DIAG_KIND_STEP = 0",
    "text": "Шаг операции; пишется только на FULL. FORMA_DIAG_KIND_CAUSE = 1 Вклад в отказ. FORMA_DIAG_KIND_ERROR = 2 Терминальный исход операции. FORMA_D",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_KIND_STEP"
  },
  {
    "title": "FORMA_DIAG_KIND_CAUSE = 1",
    "text": "Вклад в отказ. FORMA_DIAG_KIND_ERROR = 2 Терминальный исход операции. FORMA_DIAG_KIND_SECONDARY = 3 Отказ cleanup или побочного шага. FORMA_DI",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_KIND_CAUSE"
  },
  {
    "title": "FORMA_DIAG_KIND_ERROR = 2",
    "text": "Терминальный исход операции. FORMA_DIAG_KIND_SECONDARY = 3 Отказ cleanup или побочного шага. FORMA_DIAG_KIND_INFO = 4 Контекстное событие; пишется только на FULL.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_KIND_ERROR"
  },
  {
    "title": "FORMA_DIAG_KIND_SECONDARY = 3",
    "text": "Отказ cleanup или побочного шага. FORMA_DIAG_KIND_INFO = 4 Контекстное событие; пишется только на FULL. <article class=\"type-entry\" id=\"t-FormaDiagCategory\" data-search=\"FormaDiagCategory FORMA_DIAG_CAT_LIFECYCLE FORMA_",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_KIND_SECONDARY"
  },
  {
    "title": "FORMA_DIAG_KIND_INFO = 4",
    "text": "Контекстное событие; пишется только на FULL. <article class=\"type-entry\" id=\"t-FormaDiagCategory\" data-search=\"FormaDiagCategory FORMA_DIAG_CAT_LIFECYCLE FORMA_DIAG_CAT_TREE FORMA_DIAG_CAT_EVENT FORMA_DIAG_CAT_RENDER FORMA_DIAG_CAT_RESOURCE FORMA_DIAG_CAT_THREAD FORMA_DIAG_CAT_TEST FORMA_DIAG_CAT_UI FORM",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_KIND_INFO"
  },
  {
    "title": "FORMA_DIAG_CAT_LIFECYCLE = 0",
    "text": "Создание окна, runtime, cross-thread post. FORMA_DIAG_CAT_TREE = 1 Структурные операции виджетов и дерева. FORMA_DIAG_CAT_EVENT = 2 События и ввод.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAT_LIFECYCLE"
  },
  {
    "title": "FORMA_DIAG_CAT_TREE = 1",
    "text": "Структурные операции виджетов и дерева. FORMA_DIAG_CAT_EVENT = 2 События и ввод. FORMA_DIAG_CAT_RENDER = 3 Кадр и отрисовка. FORMA_DIAG_CAT_RESO",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAT_TREE"
  },
  {
    "title": "FORMA_DIAG_CAT_EVENT = 2",
    "text": "События и ввод. FORMA_DIAG_CAT_RENDER = 3 Кадр и отрисовка. FORMA_DIAG_CAT_RESOURCE = 4 Шрифты и изображения. FORMA_DIAG_CAT_THREAD = 5 <",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAT_EVENT"
  },
  {
    "title": "FORMA_DIAG_CAT_RENDER = 3",
    "text": "Кадр и отрисовка. FORMA_DIAG_CAT_RESOURCE = 4 Шрифты и изображения. FORMA_DIAG_CAT_THREAD = 5 Thread-affinity и потоки. FORMA_DIAG_CAT_TEST = 6</",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAT_RENDER"
  },
  {
    "title": "FORMA_DIAG_CAT_RESOURCE = 4",
    "text": "Шрифты и изображения. FORMA_DIAG_CAT_THREAD = 5 Thread-affinity и потоки. FORMA_DIAG_CAT_TEST = 6 Маркеры тестов; в production-кодах не используются. F",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAT_RESOURCE"
  },
  {
    "title": "FORMA_DIAG_CAT_THREAD = 5",
    "text": "Thread-affinity и потоки. FORMA_DIAG_CAT_TEST = 6 Маркеры тестов; в production-кодах не используются. FORMA_DIAG_CAT_UI = 7 Декларативная сборка. FORMA_",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAT_THREAD"
  },
  {
    "title": "FORMA_DIAG_CAT_TEST = 6",
    "text": "Маркеры тестов; в production-кодах не используются. FORMA_DIAG_CAT_UI = 7 Декларативная сборка. FORMA_DIAG_CAT_POPUP = 8 Popup и overlay.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAT_TEST"
  },
  {
    "title": "FORMA_DIAG_CAT_UI = 7",
    "text": "Декларативная сборка. FORMA_DIAG_CAT_POPUP = 8 Popup и overlay. <article class=\"type-entry\" id=\"t-FormaDiagReason\" data-search=\"FormaDiagReason FORMA_DIAG_REASON_OOM FORMA_DIAG_REASON_WRONG_THREAD FORMA_DIAG_REASON_INVA",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAT_UI"
  },
  {
    "title": "FORMA_DIAG_CAT_POPUP = 8",
    "text": "Popup и overlay. <a href=\"",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAT_POPUP"
  },
  {
    "title": "FORMA_DIAG_REASON_NONE = 0",
    "text": "Запись без причины (STEP/INFO). FORMA_DIAG_REASON_GENERIC_FAILED = 1 Отказ без специализированной причины. FORMA_DIAG_REASON_OOM = 2 Нехватка памяти. <dt id=\"v-FORMA_DIAG_RE",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_NONE"
  },
  {
    "title": "FORMA_DIAG_REASON_GENERIC_FAILED = 1",
    "text": "Отказ без специализированной причины. FORMA_DIAG_REASON_OOM = 2 Нехватка памяти. FORMA_DIAG_REASON_WRONG_THREAD = 3 Нарушение thread-affinity (единый reject-guard потоков); object_id несёт иденти",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_GENERIC_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_OOM = 2",
    "text": "Нехватка памяти. FORMA_DIAG_REASON_WRONG_THREAD = 3 Нарушение thread-affinity (единый reject-guard потоков); object_id несёт идентификатор потока-нарушителя. FORMA_DIAG_REASON_INVALID_ARG = 4 </dt",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_OOM"
  },
  {
    "title": "FORMA_DIAG_REASON_WRONG_THREAD = 3",
    "text": "Нарушение thread-affinity (единый reject-guard потоков); object_id несёт идентификатор потока-нарушителя. FORMA_DIAG_REASON_INVALID_ARG = 4 NULL или некорректные аргументы. FORMA_DIAG_REASON_WIND",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WRONG_THREAD"
  },
  {
    "title": "FORMA_DIAG_REASON_INVALID_ARG = 4",
    "text": "NULL или некорректные аргументы. FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN = 10 STEP: начало составной операции создания окна. FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID = 11 ERROR: невалидн",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_INVALID_ARG"
  },
  {
    "title": "FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN = 10",
    "text": "STEP: начало составной операции создания окна. FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID = 11 ERROR: невалидная конфигурация окна. FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED = 12 ERROR: OOM",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WINDOW_CREATE_BEGIN"
  },
  {
    "title": "FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID = 11",
    "text": "ERROR: невалидная конфигурация окна. FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED = 12 ERROR: OOM при calloc окна. FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED = 13 ERROR: runtime не",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WINDOW_CONFIG_INVALID"
  },
  {
    "title": "FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED = 12",
    "text": "ERROR: OOM при calloc окна. FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED = 13 ERROR: runtime не поднялся. FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE = 14 ERROR:",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WINDOW_ALLOC_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED = 13",
    "text": "ERROR: runtime не поднялся. FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE = 14 ERROR: runtime уже активен. FORMA_DIAG_REASON_WINDOW_LOCK_FAILED = 15 ERROR: OOM task-lock.</dd",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WINDOW_RUNTIME_START_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE = 14",
    "text": "ERROR: runtime уже активен. FORMA_DIAG_REASON_WINDOW_LOCK_FAILED = 15 ERROR: OOM task-lock. FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED = 16 ERROR: отказ forma_tree_init .<",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WINDOW_RUNTIME_ALREADY_ACTIVE"
  },
  {
    "title": "FORMA_DIAG_REASON_WINDOW_LOCK_FAILED = 15",
    "text": "ERROR: OOM task-lock. FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED = 16 ERROR: отказ forma_tree_init . FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED = 17 ERROR: отказ платфор",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WINDOW_LOCK_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED = 16",
    "text": "ERROR: отказ forma_tree_init . FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED = 17 ERROR: отказ платформенного окна. FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY = 18 SECOND",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WINDOW_TREE_INIT_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED = 17",
    "text": "ERROR: отказ платформенного окна. FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY = 18 SECONDARY: cleanup после частичного отказа. FORMA_DIAG_REASON_POPUP_OPEN_BEGIN = 20 STEP: начало откр",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WINDOW_PLATFORM_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY = 18",
    "text": "SECONDARY: cleanup после частичного отказа. FORMA_DIAG_REASON_POPUP_OPEN_BEGIN = 20 STEP: начало открытия popup. FORMA_DIAG_REASON_POPUP_INVALID_ARGS = 21 ERROR: NULL или bounds не заданы.<",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WINDOW_CLEANUP_SECONDARY"
  },
  {
    "title": "FORMA_DIAG_REASON_POPUP_OPEN_BEGIN = 20",
    "text": "STEP: начало открытия popup. FORMA_DIAG_REASON_POPUP_INVALID_ARGS = 21 ERROR: NULL или bounds не заданы. FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED = 22 ERROR: отказ создания overlay.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POPUP_OPEN_BEGIN"
  },
  {
    "title": "FORMA_DIAG_REASON_POPUP_INVALID_ARGS = 21",
    "text": "ERROR: NULL или bounds не заданы. FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED = 22 ERROR: отказ создания overlay. FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED = 23 ERROR: отказ синхрониз",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POPUP_INVALID_ARGS"
  },
  {
    "title": "FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED = 22",
    "text": "ERROR: отказ создания overlay. FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED = 23 ERROR: отказ синхронизации anchor. FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED = 24 ERROR: отказ синх",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POPUP_OVERLAY_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED = 23",
    "text": "ERROR: отказ синхронизации anchor. FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED = 24 ERROR: отказ синхронизации area. FORMA_DIAG_REASON_POPUP_OPEN_FAILED = 25 ERROR: отказ overlay_se",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POPUP_ANCHOR_SYNC_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED = 24",
    "text": "ERROR: отказ синхронизации area. FORMA_DIAG_REASON_POPUP_OPEN_FAILED = 25 ERROR: отказ overlay_set_open . FORMA_DIAG_REASON_UI_BUILD_BEGIN = 30 STEP: начало декларативной сборки.</",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POPUP_AREA_SYNC_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_POPUP_OPEN_FAILED = 25",
    "text": "ERROR: отказ overlay_set_open . FORMA_DIAG_REASON_UI_BUILD_BEGIN = 30 STEP: начало декларативной сборки. FORMA_DIAG_REASON_UI_ERR_NULL = 31 ERROR: зеркало FORMA_UI_ERR_NULL .",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POPUP_OPEN_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_BUILD_BEGIN = 30",
    "text": "STEP: начало декларативной сборки. FORMA_DIAG_REASON_UI_ERR_NULL = 31 ERROR: зеркало FORMA_UI_ERR_NULL . FORMA_DIAG_REASON_UI_ERR_KIND = 32 ERROR: зеркало FORMA_UI_ERR_KIND .</d",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_BUILD_BEGIN"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_NULL = 31",
    "text": "ERROR: зеркало FORMA_UI_ERR_NULL . FORMA_DIAG_REASON_UI_ERR_KIND = 32 ERROR: зеркало FORMA_UI_ERR_KIND . FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING = 33 ERROR: зеркало <c",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_NULL"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_KIND = 32",
    "text": "ERROR: зеркало FORMA_UI_ERR_KIND . FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING = 33 ERROR: зеркало FORMA_UI_ERR_CONFIG_MISSING . FORMA_DIAG_REASON_UI_ERR_PROPERTY = 34 <dd",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_KIND"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING = 33",
    "text": "ERROR: зеркало FORMA_UI_ERR_CONFIG_MISSING . FORMA_DIAG_REASON_UI_ERR_PROPERTY = 34 ERROR: зеркало FORMA_UI_ERR_PROPERTY . FORMA_DIAG_REASON_UI_ERR_CREATE = 35 ERROR: зерк",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_CONFIG_MISSING"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_PROPERTY = 34",
    "text": "ERROR: зеркало FORMA_UI_ERR_PROPERTY . FORMA_DIAG_REASON_UI_ERR_CREATE = 35 ERROR: зеркало FORMA_UI_ERR_CREATE . FORMA_DIAG_REASON_UI_ERR_ADD = 36 ERROR: зеркало FORMA_UI",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_PROPERTY"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_CREATE = 35",
    "text": "ERROR: зеркало FORMA_UI_ERR_CREATE . FORMA_DIAG_REASON_UI_ERR_ADD = 36 ERROR: зеркало FORMA_UI_ERR_ADD . FORMA_DIAG_REASON_UI_ERR_EVENT = 37 ERROR: зеркало FORMA_UI_ERR_EV",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_CREATE"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_ADD = 36",
    "text": "ERROR: зеркало FORMA_UI_ERR_ADD . FORMA_DIAG_REASON_UI_ERR_EVENT = 37 ERROR: зеркало FORMA_UI_ERR_EVENT . FORMA_DIAG_REASON_UI_ERR_DEPTH = 38 ERROR: зеркало FORMA_UI_ERR",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_ADD"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_EVENT = 37",
    "text": "ERROR: зеркало FORMA_UI_ERR_EVENT . FORMA_DIAG_REASON_UI_ERR_DEPTH = 38 ERROR: зеркало FORMA_UI_ERR_DEPTH . FORMA_DIAG_REASON_UI_ERR_ROOT_KIND = 39 ERROR: зеркало FO",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_EVENT"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_DEPTH = 38",
    "text": "ERROR: зеркало FORMA_UI_ERR_DEPTH . FORMA_DIAG_REASON_UI_ERR_ROOT_KIND = 39 ERROR: зеркало FORMA_UI_ERR_ROOT_KIND . FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL = 40 ERROR",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_DEPTH"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_ROOT_KIND = 39",
    "text": "ERROR: зеркало FORMA_UI_ERR_ROOT_KIND . FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL = 40 ERROR: зеркало FORMA_UI_ERR_ROOT_INSTALL . FORMA_DIAG_REASON_UI_ERR_COMPONENT = 41 <d",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_ROOT_KIND"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL = 40",
    "text": "ERROR: зеркало FORMA_UI_ERR_ROOT_INSTALL . FORMA_DIAG_REASON_UI_ERR_COMPONENT = 41 ERROR: зеркало FORMA_UI_ERR_COMPONENT . FORMA_DIAG_REASON_UI_ERR_THREAD = 42 ERROR: зер",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_ROOT_INSTALL"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_COMPONENT = 41",
    "text": "ERROR: зеркало FORMA_UI_ERR_COMPONENT . FORMA_DIAG_REASON_UI_ERR_THREAD = 42 ERROR: зеркало FORMA_UI_ERR_THREAD . FORMA_DIAG_REASON_UI_ERR_META = 43 ERROR: зеркало FORMA",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_COMPONENT"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_THREAD = 42",
    "text": "ERROR: зеркало FORMA_UI_ERR_THREAD . FORMA_DIAG_REASON_UI_ERR_META = 43 ERROR: зеркало FORMA_UI_ERR_META . FORMA_DIAG_REASON_UI_BUILD_ROLLBACK = 44 SECONDARY: выполнен отк",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_THREAD"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_ERR_META = 43",
    "text": "ERROR: зеркало FORMA_UI_ERR_META . FORMA_DIAG_REASON_UI_BUILD_ROLLBACK = 44 SECONDARY: выполнен откат root. FORMA_DIAG_REASON_UI_BUILD_FAILED = 45 ERROR: итоговый отказ сборки; <c",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_ERR_META"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_BUILD_ROLLBACK = 44",
    "text": "SECONDARY: выполнен откат root. FORMA_DIAG_REASON_UI_BUILD_FAILED = 45 ERROR: итоговый отказ сборки; value = первичный FormaUIError . FORMA_DIAG_REASON_WIDGET_INIT",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_BUILD_ROLLBACK"
  },
  {
    "title": "FORMA_DIAG_REASON_UI_BUILD_FAILED = 45",
    "text": "ERROR: итоговый отказ сборки; value = первичный FormaUIError . FORMA_DIAG_REASON_WIDGET_INIT_FAILED = 50 ERROR: конструктор виджета; value = FormaDiagCause . <dt id=\"v-FO",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_UI_BUILD_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WIDGET_INIT_FAILED = 50",
    "text": "ERROR: конструктор виджета; value = FormaDiagCause . FORMA_DIAG_REASON_WIDGET_ADD_FAILED = 51 ERROR: forma_widget_add . FORMA_DIAG_REASON_WIDGET_",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WIDGET_INIT_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WIDGET_ADD_FAILED = 51",
    "text": "ERROR: forma_widget_add . FORMA_DIAG_REASON_WIDGET_DELETE_FAILED = 52 ERROR: forma_widget_delete . FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED = 53 ERROR: <code",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WIDGET_ADD_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WIDGET_DELETE_FAILED = 52",
    "text": "ERROR: forma_widget_delete . FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED = 53 ERROR: forma_widget_reparent . FORMA_DIAG_REASON_WIDGET_DETACH_FAILED = 54 ERROR:",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WIDGET_DELETE_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED = 53",
    "text": "ERROR: forma_widget_reparent . FORMA_DIAG_REASON_WIDGET_DETACH_FAILED = 54 ERROR: forma_widget_detach . FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED = 55 ERROR: <cod",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WIDGET_REPARENT_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WIDGET_DETACH_FAILED = 54",
    "text": "ERROR: forma_widget_detach . FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED = 55 ERROR: forma_widget_attach . FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED = 56 ERROR: <cod",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WIDGET_DETACH_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED = 55",
    "text": "ERROR: forma_widget_attach . FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED = 56 ERROR: forma_widget_destroy . FORMA_DIAG_REASON_WIDGET_REORDER_FAILED = 57 ERROR: <",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WIDGET_ATTACH_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED = 56",
    "text": "ERROR: forma_widget_destroy . FORMA_DIAG_REASON_WIDGET_REORDER_FAILED = 57 ERROR: forma_widget_reorder . FORMA_DIAG_REASON_TREE_MUTATION_QUEUED = 58 STEP (FUL",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WIDGET_DESTROY_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_WIDGET_REORDER_FAILED = 57",
    "text": "ERROR: forma_widget_reorder . FORMA_DIAG_REASON_TREE_MUTATION_QUEUED = 58 STEP (FULL): отложенная мутация принята; value : 1=delete, 2=reparent, 3=detach, 4=attach. FORMA_DI",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_WIDGET_REORDER_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_TREE_MUTATION_QUEUED = 58",
    "text": "STEP (FULL): отложенная мутация принята; value : 1=delete, 2=reparent, 3=detach, 4=attach. FORMA_DIAG_REASON_TREE_MUTATION_APPLIED = 59 STEP (FULL): применение мутации в commit. F",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_TREE_MUTATION_QUEUED"
  },
  {
    "title": "FORMA_DIAG_REASON_TREE_MUTATION_APPLIED = 59",
    "text": "STEP (FULL): применение мутации в commit. FORMA_DIAG_REASON_TREE_MUTATION_APPLY_FAILED = 60 ERROR: apply мутации в commit провалился (target жив, операция отклонена). FORMA_DIAG_REASON_POST_SUBMITTE",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_TREE_MUTATION_APPLIED"
  },
  {
    "title": "FORMA_DIAG_REASON_TREE_MUTATION_APPLY_FAILED = 60",
    "text": "ERROR: apply мутации в commit провалился (target жив, операция отклонена). FORMA_DIAG_REASON_POST_SUBMITTED = 70 STEP (FULL): задача поставлена в очередь. FORMA_DIAG_REASON_POST_SUBMIT_FAILED = 71 </d",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_TREE_MUTATION_APPLY_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_POST_SUBMITTED = 70",
    "text": "STEP (FULL): задача поставлена в очередь. FORMA_DIAG_REASON_POST_SUBMIT_FAILED = 71 ERROR: постановка отклонена; value = FormaDiagCause . FORMA_DIAG_REASON_",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POST_SUBMITTED"
  },
  {
    "title": "FORMA_DIAG_REASON_POST_SUBMIT_FAILED = 71",
    "text": "ERROR: постановка отклонена; value = FormaDiagCause . FORMA_DIAG_REASON_POST_EXECUTION_BEGIN = 72 STEP (FULL): дочерняя op в UI-потоке; parent = op постановщика.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POST_SUBMIT_FAILED"
  },
  {
    "title": "FORMA_DIAG_REASON_POST_EXECUTION_BEGIN = 72",
    "text": "STEP (FULL): дочерняя op в UI-потоке; parent = op постановщика. FORMA_DIAG_REASON_POST_EXECUTION_END = 73 STEP (FULL): callback вернулся. FORMA_DIAG_REASON_POST_TASK_DROPPED = 74 STEP (FUL",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POST_EXECUTION_BEGIN"
  },
  {
    "title": "FORMA_DIAG_REASON_POST_EXECUTION_END = 73",
    "text": "STEP (FULL): callback вернулся. FORMA_DIAG_REASON_POST_TASK_DROPPED = 74 STEP (FULL): задача отменена без выполнения (drop очереди, destroy_pending). FORMA_DIAG_REASON_TEST_A = 100 Маркер тестов; в pr",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POST_EXECUTION_END"
  },
  {
    "title": "FORMA_DIAG_REASON_POST_TASK_DROPPED = 74",
    "text": "STEP (FULL): задача отменена без выполнения (drop очереди, destroy_pending). FORMA_DIAG_REASON_TEST_A = 100 Маркер тестов; в production-кодах не используется. FORMA_DIAG_REASON_TEST_B = 101 Маркер тестов.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_POST_TASK_DROPPED"
  },
  {
    "title": "FORMA_DIAG_REASON_TEST_A = 100",
    "text": "Маркер тестов; в production-кодах не используется. FORMA_DIAG_REASON_TEST_B = 101 Маркер тестов. FORMA_DIAG_REASON_TEST_C = 102 Маркер тестов.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_TEST_A"
  },
  {
    "title": "FORMA_DIAG_REASON_TEST_B = 101",
    "text": "Маркер тестов. FORMA_DIAG_REASON_TEST_C = 102 Маркер тестов. <article class=\"type-entry\" id=\"t-FormaDiagCause\" data-search=\"FormaDiagCause FORMA_DIAG_CAUSE_INVALID_ARGS FORMA_DIAG_CAUSE_LIFECYCLE FORMA_DIAG_CAUSE_NO",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_TEST_B"
  },
  {
    "title": "FORMA_DIAG_REASON_TEST_C = 102",
    "text": "Маркер тестов.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_REASON_TEST_C"
  },
  {
    "title": "FORMA_DIAG_CAUSE_NONE = 0",
    "text": "Деталь не задана. FORMA_DIAG_CAUSE_INVALID_ARGS = 1 NULL или некорректные аргументы. FORMA_DIAG_CAUSE_LIFECYCLE = 2 Render-фаза, destroy_pending , состояние не допускает операцию.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_NONE"
  },
  {
    "title": "FORMA_DIAG_CAUSE_INVALID_ARGS = 1",
    "text": "NULL или некорректные аргументы. FORMA_DIAG_CAUSE_LIFECYCLE = 2 Render-фаза, destroy_pending , состояние не допускает операцию. FORMA_DIAG_CAUSE_PARENT_INVALID = 3 Родитель разрушен, чужое о",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_INVALID_ARGS"
  },
  {
    "title": "FORMA_DIAG_CAUSE_LIFECYCLE = 2",
    "text": "Render-фаза, destroy_pending , состояние не допускает операцию. FORMA_DIAG_CAUSE_PARENT_INVALID = 3 Родитель разрушен, чужое окно, не принимает детей. FORMA_DIAG_CAUSE_NOT_IN_TREE = 4 Видж",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_LIFECYCLE"
  },
  {
    "title": "FORMA_DIAG_CAUSE_PARENT_INVALID = 3",
    "text": "Родитель разрушен, чужое окно, не принимает детей. FORMA_DIAG_CAUSE_NOT_IN_TREE = 4 Виджет отсутствует в дереве (staged-верх вне active topology). FORMA_DIAG_CAUSE_PENDING_DELETE = 5 Сторона операции",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_PARENT_INVALID"
  },
  {
    "title": "FORMA_DIAG_CAUSE_NOT_IN_TREE = 4",
    "text": "Виджет отсутствует в дереве (staged-верх вне active topology). FORMA_DIAG_CAUSE_PENDING_DELETE = 5 Сторона операции в pending-delete. FORMA_DIAG_CAUSE_ROOT_FORBIDDEN = 6 Root Window/ScreenManager н",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_NOT_IN_TREE"
  },
  {
    "title": "FORMA_DIAG_CAUSE_PENDING_DELETE = 5",
    "text": "Сторона операции в pending-delete. FORMA_DIAG_CAUSE_ROOT_FORBIDDEN = 6 Root Window/ScreenManager не перемещается. FORMA_DIAG_CAUSE_CYCLE = 7 Новый родитель лежит в собственном поддереве виджета.",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_PENDING_DELETE"
  },
  {
    "title": "FORMA_DIAG_CAUSE_ROOT_FORBIDDEN = 6",
    "text": "Root Window/ScreenManager не перемещается. FORMA_DIAG_CAUSE_CYCLE = 7 Новый родитель лежит в собственном поддереве виджета. FORMA_DIAG_CAUSE_OOM = 8 Нехватка памяти. <dt id=\"v-FORMA_DI",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_ROOT_FORBIDDEN"
  },
  {
    "title": "FORMA_DIAG_CAUSE_CYCLE = 7",
    "text": "Новый родитель лежит в собственном поддереве виджета. FORMA_DIAG_CAUSE_OOM = 8 Нехватка памяти. FORMA_DIAG_CAUSE_OBJECT_ID = 9 Исчерпание ObjectId. <dt id=\"v-FORMA_DIAG_CAUSE_DEPTH",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_CYCLE"
  },
  {
    "title": "FORMA_DIAG_CAUSE_OOM = 8",
    "text": "Нехватка памяти. FORMA_DIAG_CAUSE_OBJECT_ID = 9 Исчерпание ObjectId. FORMA_DIAG_CAUSE_DEPTH = 10 Превышение глубины дерева. FORMA_",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_OOM"
  },
  {
    "title": "FORMA_DIAG_CAUSE_OBJECT_ID = 9",
    "text": "Исчерпание ObjectId. FORMA_DIAG_CAUSE_DEPTH = 10 Превышение глубины дерева. FORMA_DIAG_CAUSE_TREE_REJECTED = 11 Ядро дерева отклонило операцию (identity/depth/OOM — на уровне ядра).",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_OBJECT_ID"
  },
  {
    "title": "FORMA_DIAG_CAUSE_DEPTH = 10",
    "text": "Превышение глубины дерева. FORMA_DIAG_CAUSE_TREE_REJECTED = 11 Ядро дерева отклонило операцию (identity/depth/OOM — на уровне ядра). <article class=\"type-entry\" id=\"t-FormaDiagRecord\" data-search=\"FormaDiagRec",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_DEPTH"
  },
  {
    "title": "FORMA_DIAG_CAUSE_TREE_REJECTED = 11",
    "text": "Ядро дерева отклонило операцию (identity/depth/OOM — на уровне ядра). <a href=\"#t-FormaDiagRe",
    "kind": "Значение enum",
    "url": "api-types.html#v-FORMA_DIAG_CAUSE_TREE_REJECTED"
  },
  {
    "title": "Типы, перечисления и их значения",
    "text": "Типы, перечисления и их значения",
    "kind": "Раздел",
    "url": "api-types.html#types-title"
  },
  {
    "title": "Непрозрачные типы",
    "text": "Непрозрачные типы",
    "kind": "Раздел",
    "url": "api-types.html#types-opaque"
  },
  {
    "title": "Value types с признаком «задано»",
    "text": "Value types с признаком «задано»",
    "kind": "Раздел",
    "url": "api-types.html#types-optional"
  },
  {
    "title": "Перечисления и их значения",
    "text": "Перечисления и их значения",
    "kind": "Раздел",
    "url": "api-types.html#types-enums"
  },
  {
    "title": "Составные value types",
    "text": "Составные value types",
    "kind": "Раздел",
    "url": "api-types.html#types-composites"
  },
  {
    "title": "Макросы конфигураций",
    "text": "Макросы конфигураций",
    "kind": "Раздел",
    "url": "api-types.html#types-macros"
  },
  {
    "title": "Обработчики событий",
    "text": "Обработчики событий",
    "kind": "Раздел",
    "url": "api-types.html#types-callbacks"
  },
  {
    "title": "Константы и вспомогательные макросы",
    "text": "Константы и вспомогательные макросы",
    "kind": "Раздел",
    "url": "api-types.html#types-constants"
  },
  {
    "title": "forma_bool_is_set",
    "text": "forma_bool_is_set static inline ⓘ bool forma_bool_is_set(FormaBool value); Что делает Проверяет, указано ли логическое значение явно. Что передать value — Новое значение свойства. Что вернёт true , если значение было задано явно; иначе false . Технические подробности Проверка Функция читает только поле set и не проверяет само значение.",
    "kind": "API",
    "url": "api-values.html#forma_bool_is_set"
  },
  {
    "title": "forma_bool",
    "text": "forma_bool static inline ⓘ FormaBool forma_bool(bool value); Что делает Подготавливает логическое значение для настройки виджета. Можно явно передать как true , так и false . Что передать value — Логическое значение, включая явно заданное false . Что вернёт Значение FormaBool , в котором сохранены переданный флаг и признак его явного задания. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_bool"
  },
  {
    "title": "forma_float_is_set",
    "text": "forma_float_is_set static inline ⓘ bool forma_float_is_set(FormaFloat value); Что делает Проверяет, указано ли число явно. Что передать value — Новое значение свойства. Что вернёт true , если значение было задано явно; иначе false . Технические подробности Проверка Функция читает только поле set и не проверяет само значение.",
    "kind": "API",
    "url": "api-values.html#forma_float_is_set"
  },
  {
    "title": "forma_float",
    "text": "forma_float static inline ⓘ FormaFloat forma_float(float value); Что делает Подготавливает числовое значение для настройки диапазона или текущего состояния. Что передать value — Число с плавающей точкой, которое нужно явно задать. Что вернёт Значение FormaFloat с переданным числом и признаком его явного задания. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_float"
  },
  {
    "title": "forma_metric_is_set",
    "text": "forma_metric_is_set static inline ⓘ bool forma_metric_is_set(FormaMetric metric); Что делает Проверяет, указан ли размер, отступ или радиус явно. Что передать metric — Проверяемое значение FormaMetric . Что вернёт true , если значение было задано явно; иначе false . Технические подробности Проверка Функция читает только поле set и не проверяет само значение.",
    "kind": "API",
    "url": "api-values.html#forma_metric_is_set"
  },
  {
    "title": "forma_metric",
    "text": "forma_metric static inline ⓘ FormaMetric forma_metric(float value); Что делает Подготавливает размер, отступ или радиус. Ноль считается явно заданным значением. Что передать value — Размер, отступ или радиус в логических пикселях. Что вернёт Значение FormaMetric с переданным размером и признаком его явного задания. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_metric"
  },
  {
    "title": "forma_padding_is_set",
    "text": "forma_padding_is_set static inline ⓘ bool forma_padding_is_set(FormaPadding padding); Что делает Проверяет, задан ли отступ контейнера явно (unset означает «не менять» в *_set и нулевой отступ в create ). Что передать padding — Проверяемое значение FormaPadding . Что вернёт true , если значение было задано явно; иначе false . Технические подробности Проверка Функция читает только поле set и не проверяет сами значения сторон.",
    "kind": "API",
    "url": "api-values.html#forma_padding_is_set"
  },
  {
    "title": "forma_padding",
    "text": "forma_padding static inline ⓘ FormaPadding forma_padding(float value); Что делает Подготавливает четырёхсторонний отступ контейнера: value присваивается всем четырём сторонам (top, right, bottom, left). Ноль считается явно заданным значением. Что передать value — Отступ каждой стороны в логических пикселях (неотрицательный, конечный). Что вернёт Значение FormaPadding со всеми сторонами value и признаком явного задания. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет. Валидация сторон выполняется потребителем ( forma_box_create , forma_float_create и другие).",
    "kind": "API",
    "url": "api-values.html#forma_padding"
  },
  {
    "title": "forma_padding_xy",
    "text": "forma_padding_xy static inline ⓘ FormaPadding forma_padding_xy(float x, float y); Что делает Подготавливает отступ по физическим осям: x присваивается левой и правой сторонам, y — верхней и нижней. Что передать x — Отступ слева и справа в логических пикселях. y — Отступ сверху и снизу в логических пикселях. Что вернёт Значение FormaPadding : top = bottom = y , right = left = x . Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_padding_xy"
  },
  {
    "title": "forma_padding_trbl",
    "text": "forma_padding_trbl static inline ⓘ FormaPadding forma_padding_trbl(float top, float right, float bottom, float left); Что делает Подготавливает асимметричный отступ контейнера. Порядок аргументов — TRBL: top, right, bottom, left. Что передать top — Отступ сверху в логических пикселях. right — Отступ справа в логических пикселях. bottom — Отступ снизу в логических пикселях. left — Отступ слева в логических пикселях. Что вернёт Значение FormaPadding с заданными сторонами и признаком явного задания. Технические подробности Геометрия Каждая сторона вычитается из content area контейнера независимо; позиции детей учитывают именно left и top, а не половину суммарного отступа.",
    "kind": "API",
    "url": "api-values.html#forma_padding_trbl"
  },
  {
    "title": "forma_spacing_is_set",
    "text": "forma_spacing_is_set static inline ⓘ bool forma_spacing_is_set(FormaSpacing spacing); Что делает Проверяет, задан ли интервал между детьми явно (unset означает «не менять» в *_set и нулевой интервал в create ). Что передать spacing — Проверяемое значение FormaSpacing . Что вернёт true , если значение было задано явно; иначе false . Технические подробности Проверка Функция читает только поле set и не проверяет сами значения осей.",
    "kind": "API",
    "url": "api-values.html#forma_spacing_is_set"
  },
  {
    "title": "forma_spacing",
    "text": "forma_spacing static inline ⓘ FormaSpacing forma_spacing(float value); Что делает Подготавливает интервал между детьми: value присваивается обеим осям. Ноль считается явно заданным значением. Что передать value — Интервал между детьми в логических пикселях (неотрицательный, конечный). Что вернёт Значение FormaSpacing с x = y = value и признаком явного задания. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет. Box применяет только главную ось: horizontal — x , vertical — y .",
    "kind": "API",
    "url": "api-values.html#forma_spacing"
  },
  {
    "title": "forma_spacing_xy",
    "text": "forma_spacing_xy static inline ⓘ FormaSpacing forma_spacing_xy(float x, float y); Что делает Подготавливает интервал между детьми по осям: x — интервал Horizontal Box, y — интервал Vertical Box. Поперечная ось spacing не применяется. Что передать x — Интервал по горизонтали в логических пикселях. y — Интервал по вертикали в логических пикселях. Что вернёт Значение FormaSpacing с заданными осями и признаком явного задания. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет. Интервал действует только между детьми; четырёхсторонний spacing и margin в API нет.",
    "kind": "API",
    "url": "api-values.html#forma_spacing_xy"
  },
  {
    "title": "forma_color_is_set",
    "text": "forma_color_is_set static inline ⓘ bool forma_color_is_set(FormaColor color); Что делает Проверяет, указан ли цвет явно. Что передать color — Цвет в формате RGBA. Что вернёт true , если значение было задано явно; иначе false . Технические подробности Проверка Функция читает только поле set и не проверяет само значение.",
    "kind": "API",
    "url": "api-values.html#forma_color_is_set"
  },
  {
    "title": "forma_rgb",
    "text": "forma_rgb static inline ⓘ FormaColor forma_rgb(uint8_t r, uint8_t g, uint8_t b); Что делает Создаёт полностью непрозрачный цвет из красного, зелёного и синего каналов. Что передать r — Красный: целое число от 0 до 255. g — Зелёный: целое число от 0 до 255. b — Синий: целое число от 0 до 255. Что вернёт Непрозрачный цвет FormaColor с альфа-каналом 255. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_rgb"
  },
  {
    "title": "forma_rgba",
    "text": "forma_rgba static inline ⓘ FormaColor forma_rgba(uint8_t r, uint8_t g, uint8_t b, uint8_t a); Что делает Создаёт цвет из красного, зелёного, синего каналов и прозрачности. Что передать r — Красный: целое число от 0 до 255. g — Зелёный: целое число от 0 до 255. b — Синий: целое число от 0 до 255. a — Альфа-канал: целое число от 0 до 255. Что вернёт Цвет FormaColor с указанными каналами RGBA. Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_rgba"
  },
  {
    "title": "forma_size_is_set",
    "text": "forma_size_is_set static inline ⓘ bool forma_size_is_set(FormaSize size); Что делает Проверяет, выбрано ли правило вычисления размера. Что передать size — Проверяемое значение FormaSize . Что вернёт true , если значение было задано явно; иначе false . Технические подробности Проверка Функция читает только поле set и не проверяет само значение.",
    "kind": "API",
    "url": "api-values.html#forma_size_is_set"
  },
  {
    "title": "forma_size_auto",
    "text": "forma_size_auto static inline ⓘ FormaSize forma_size_auto(void); Что делает Просит контейнер подобрать размер виджета по его содержимому. Что передать Нет. Что вернёт Значение FormaSize в режиме FORMA_SIZE_AUTO . Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_size_auto"
  },
  {
    "title": "forma_size_fill",
    "text": "forma_size_fill static inline ⓘ FormaSize forma_size_fill(void); Что делает Просит контейнер отдать виджету доступное свободное место. Что передать Нет. Что вернёт Значение FormaSize в режиме FORMA_SIZE_FILL . Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_size_fill"
  },
  {
    "title": "forma_size_fixed",
    "text": "forma_size_fixed static inline ⓘ FormaSize forma_size_fixed(float value); Что делает Задаёт виджету фиксированный размер в логических пикселях. Что передать value — Фиксированный размер в логических пикселях. Что вернёт Значение FormaSize в режиме FORMA_SIZE_FIXED . Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет. Проверка Вспомогательная функция не проверяет знак и конечность числа. Проверка выполняется функцией, которая принимает FormaSize.",
    "kind": "API",
    "url": "api-values.html#forma_size_fixed"
  },
  {
    "title": "forma_size_percent",
    "text": "forma_size_percent static inline ⓘ FormaSize forma_size_percent(float value); Что делает Задаёт размер виджета как долю доступной области контейнера по этой оси: value · A . Что передать value — Доля области: 0.5 — половина; 1.0 — вся область; доля больше 1 допустима, отрицательное значение отклоняется. Что вернёт Значение FormaSize в режиме FORMA_SIZE_PERCENT . Технические подробности Относительно чего В Box по главной оси доля считается от доступной длины оси до вычета содержимого, по поперечной — от поперечной области; в Float — от внутренней области контейнера. Нулевая или отрицательная доля даёт нулевой размер. В измерении Как и FILL, при измерении вносит 0 в intrinsic-размер родителя; веса не действуют. Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_size_percent"
  },
  {
    "title": "forma_pos_is_set",
    "text": "forma_pos_is_set static inline ⓘ bool forma_pos_is_set(FormaPos pos); Что делает Проверяет, задан ли позиционный hint явно. Что передать pos — Проверяемое значение FormaPos . Что вернёт true , если позиция была задана явно; иначе false — тогда родитель применит своё позиционирование по умолчанию. Технические подробности Проверка Функция читает только поле set и не проверяет mode или значение. Сброс hint'а Позицию можно снять, передав (FormaPos){0} в forma_widget_set_position : флаг set равен false , и это допустимый вызов.",
    "kind": "API",
    "url": "api-values.html#forma_pos_is_set"
  },
  {
    "title": "forma_pos_px",
    "text": "forma_pos_px static inline ⓘ FormaPos forma_pos_px(float value); Что делает Задаёт смещение левого верхнего угла виджета в логических GUI-пикселях от края внутренней области родителя. Что передать value — Смещение по одной оси в логических пикселях; отрицательное значение уводит виджет за край. Что вернёт Значение FormaPos в режиме FORMA_POS_PX . Технические подробности Реализация Это static inline функция из заголовка; отдельного символа в DLL нет. Проверка Функция не проверяет конечность числа — это делает forma_widget_set_position .",
    "kind": "API",
    "url": "api-values.html#forma_pos_px"
  },
  {
    "title": "forma_pos_percent",
    "text": "forma_pos_percent static inline ⓘ FormaPos forma_pos_percent(float value); Что делает Задаёт начало виджета как долю внутренней области родителя: value · A по этой оси. Что передать value — Доля области: 0.25 — четверть; значения вне диапазона 0..1 допустимы и означают выход за начало отсчёта или за край. Что вернёт Значение FormaPos в режиме FORMA_POS_PERCENT . Технические подробности Относительно чего Доля считается от размера внутренней области родителя, а не от размера самого виджета и не от размера окна. Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_pos_percent"
  },
  {
    "title": "forma_pos_center",
    "text": "forma_pos_center static inline ⓘ FormaPos forma_pos_center(float value); Что делает Ставит центр виджета в долю внутренней области родителя: итоговое начало равно value · A − S / 2 . Что передать value — Доля области, в которую помещается центр виджета; 0.5 — точное центрирование. Что вернёт Значение FormaPos в режиме FORMA_POS_CENTER . Технические подробности Размер вычитается Итоговая координата зависит от фактического размера виджета по этой оси, поэтому при изменении размера смещается и позиция. Default для Box Box сам подставляет forma_pos_center(0.5f) по поперечной оси, когда позиция не задана и виджет не занимает всю поперечную область. Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_pos_center"
  },
  {
    "title": "forma_pos_end",
    "text": "forma_pos_end static inline ⓘ FormaPos forma_pos_end(float value); Что делает Прижимает виджет к концу внутренней области родителя по этой оси с отступом: итоговый край ребёнка стоит в A − value , то есть x итог = A − value − S . Что передать value — Отступ от конца области до края виджета: 0 — вплотную, отрицательное значение выносит виджет за край. Что вернёт Значение FormaPos в режиме FORMA_POS_END . Технические подробности Пивот игнорируется END несёт собственный фиксированный якорь (конец виджета): заданный пивот на этот режим не влияет, в отличие от PX и PERCENT. Кто читает Обе оси Float и поперечная ось Box; вдоль главной оси Box позиции не читаются. Реализация Это static inline функция из заголовка; отдельного символа в DLL нет.",
    "kind": "API",
    "url": "api-values.html#forma_pos_end"
  },
  {
    "title": "Значения и конструкторы",
    "text": "Значения и конструкторы",
    "kind": "Раздел",
    "url": "api-values.html#api-values-title"
  },
  {
    "title": "forma_types.h",
    "text": "forma_types.h",
    "kind": "Раздел",
    "url": "api-values.html#header-forma_types"
  },
  {
    "title": "forma_widget_add",
    "text": "forma_widget_add FORMA_API ⓘ bool forma_widget_add(FormaWidget *parent, FormaWidget *child); Что делает Добавляет виджет дочерним к контейнеру Box или Float. Для Box порядок добавления задаёт место в раскладке; для Float новый ребёнок оказывается в точке (0, 0) внутренней области, пока его координаты не заданы через forma_widget_set_position . Что передать parent — Контейнер, который станет непосредственным родителем. child — Ещё не прикреплённый виджет из того же окна. Что вернёт true , если виджет добавлен; false , если родитель не контейнер, виджет уже в дереве или окна разные; во время кадра — если родитель достижим из активной topology (add под staged-поддерево в кадре разрешён). Технические подробности Условия Родитель обязан быть присоединённым контейнером Box или Float, ребёнок — принадлежать тому же Window и не находиться в дереве. Добавление при destroy_pending запрещено. Во время кадра ( render_depth ) разрешено только под staged-поддерево (родитель linked, но не достижим из активной topology): составная сборка произвольной глубины topology не меняет. Add под активный родитель из обработчика отклоняется; исключение — fill-колбэк Recycler ( factory_depth > 0 ). Владение при присоединении не переходит: ребёнок всё ещё принадлежит окну. Кто принимает детей Только Box и Float: проверка идёт по свойству класса accepts_children , поэтому Label и другие листовые виджеты вернут false . Позиция — отдельное свойство Координат в аргументах нет: forma_widget_add отвечает только за топологию. Размещение в Float задаёт forma_widget_set_position ребёнка; без hint'а FILL по обеим осям занимает всю внутреннюю область контейнера. См. также: forma_widget_set_position , forma_widget_detach , добавление, владение и удаление .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_add"
  },
  {
    "title": "forma_widget_reparent",
    "text": "forma_widget_reparent FORMA_API ⓘ bool forma_widget_reparent(FormaWidget *widget, FormaWidget *new_parent); Что делает Перемещает присоединённый виджет со всем его поддеревом под нового родителя: виджет дописывается последним ребёнком new_parent , ObjectId и внутренние связи поддерева сохраняются. Повторное перемещение под текущего родителя переносит виджет в конец его детей. Что передать widget — Присоединённый виджет, не являющийся root окна или корнем экрана ScreenManager. new_parent — Контейнер того же окна, принимающий детей ( accepts_children ). Что вернёт true , если запрос принят; false при NULL, widget == new_parent , разных окнах, не-контейнере, отсутствии в дереве, pending-delete любой из сторон или цикле (новый родитель лежит в поддереве widget ). Технические подробности Отложенное применение Вне кадра перемещение применяется немедленно; из callback — попадает в очередь мутаций и исполняется в конце кадра (после отложенных удалений предков, поэтому reparent «спасает» виджет из удаляемого в том же кадре поддерева). До следующего forma_window_render сохранённые bounds недействительны. Взаимодействие с удалением Если новый родитель удаляется в том же кадре, виджет уничтожается вместе с ним; если старый — виджет переезжает и выживает. Собственное detached-состояние виджета и descendants не меняется. Порядок детей В Box порядок среди детей нового родителя — конец списка (последним при отрисовке и первым по hit-test среди «верхних»). Для перемещения внутри одного родителя это эквивалент перемещения в конец; точную перестановку выполняет forma_widget_reorder . См. также: forma_widget_add , forma_widget_reorder , forma_widget_delete .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_reparent"
  },
  {
    "title": "forma_widget_detach",
    "text": "forma_widget_detach FORMA_API ⓘ bool forma_widget_detach(FormaWidget *widget); Что делает Скрывает виджет вместе с его поддеревом, не удаляя его из дерева: топология, идентификатор и связи родитель—дети сохраняются. Что передать widget — Виджет, который нужно скрыть. Что вернёт true , если запрос принят; false , если скрытие невозможно. Технические подробности Что отказывается работать Нельзя скрыть root Window и root экрана, закреплённый за FormaScreenManager : функция проверяет это до запроса и возвращает false . Отказ происходит и для NULL , виджета вне дерева, окна без Window-ссылки и окна с destroy_pending . Когда применяется Вне кадра — сразу. Внутри кадра и в области изменений запрос становится отложенным, выполняется по выходе из forma_window_render , а true означает лишь «запрос принят». Владение Скрытие не освобождает память и не передаёт владение: виджет по-прежнему принадлежит Window. Потомки скрытого виджета остаются detached-флагами как обычно. См. также: forma_widget_attach , forma_widget_is_detached , матрица времени жизни .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_detach"
  },
  {
    "title": "forma_widget_attach",
    "text": "forma_widget_attach FORMA_API ⓘ bool forma_widget_attach(FormaWidget *widget); Что делает Снова показывает виджет, ранее скрытый forma_widget_detach . Что передать widget — Виджет, который нужно показать. Что вернёт true , если запрос принят; false , если восстановление невозможно. Технические подробности Видимость предков Если скрыт хотя бы один предок, виджет после вызова остаётся невидимым: восстанавливается только его собственный флаг. Те же отказы Root Window и root экрана, закреплённого менеджером экранов, функция не трогает и возвращает false ; отказывает и окну с destroy_pending . Когда применяется Вне кадра — сразу, внутри кадра — по выходе из forma_window_render . См. также: forma_widget_detach , forma_widget_is_detached .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_attach"
  },
  {
    "title": "forma_widget_is_detached",
    "text": "forma_widget_is_detached FORMA_API ⓘ bool forma_widget_is_detached(const FormaWidget *widget); Что делает Проверяет, был ли сам виджет скрыт вызовом forma_widget_detach . Что передать widget — Виджет, собственный флаг скрытия которого проверяется. Что вернёт true , если скрыт сам виджет; иначе false . Технические подробности Что именно проверяется Только собственный флаг виджета, установленный forma_widget_detach : скрытый предок здесь не учитывается, хотя кадр такой виджет не рисует. Для NULL и виджета вне дерева — false .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_is_detached"
  },
  {
    "title": "forma_widget_delete",
    "text": "forma_widget_delete FORMA_API ⓘ bool forma_widget_delete(FormaWidget *widget); Что делает Удаляет виджет вместе со всеми дочерними элементами. Во время отрисовки удаление выполняется после кадра. Что передать widget — Виджет, который удаляется вместе со всем поддеревом. Что вернёт true , если запрос принят; false , если выполнить его нельзя. Технические подробности Что удаляется Виджет и всё его поддерево; память освобождается немедленно, указатель становится недействительным. Отказывает NULL , виджету вне дерева и окну с destroy_pending . Удаление из обработчика Запрос кладётся в очередь дерева и исполняется по выходе из forma_window_render : true означает «принято», а не «уже удалено». Указатель при этом всё равно больше нельзя использовать для операций с деревом. Скрытый, но не удалённый виджет — forma_widget_detach . Последствия для окружения Если удалялся root экрана, менеджер снимает экран с регистрации; если удалялся виджет собственной строки заголовка, окно возвращается к системной. Для замены root Window используйте forma_window_set_root . См. также: forma_widget_destroy , forma_widget_detach , матрица времени жизни .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_delete"
  },
  {
    "title": "forma_widget_destroy",
    "text": "forma_widget_destroy FORMA_API ⓘ bool forma_widget_destroy(FormaWidget *widget); Что делает Уничтожает виджет, который не назначен root Window и не находится в дереве. Что передать widget — Неприсоединённый виджет, память которого освобождается. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Кому отказ Виджет, назначенный root или находящийся в дереву, функция не трогает: для него предназначен forma_widget_delete . Во время кадра, активной декларативной сессии ( forma_ui_build / forma_ui_add / forma_ui_popup , включая component-колбэки), traversal и при destroy_pending вызов запрещён: операции удерживают сырые указатели на виджеты, nonrecursive-освобождение под ними рвёт ссылки. Повторный запрос после завершения операции штатен; отказ попадает в диагностический журнал. Что освобождается Память самого виджета и ресурсы его класса; потомков у неприсоединённого виджета нет, поддерево он не уносит.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_destroy"
  },
  {
    "title": "forma_widget_set_layout",
    "text": "forma_widget_set_layout FORMA_API ⓘ bool forma_widget_set_layout(FormaWidget *widget, FormaLayout layout); Что делает Заменяет правила вычисления ширины и высоты виджета. Что передать widget — Виджет, которому назначаются правила размеров. layout — Новые правила ширины и высоты. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Требования Обе оси FormaLayout обязаны быть заданы ( set == true ) и допустимы: FIXED — конечное значение ≥ 0. Частичного обновления нет, false не меняет прежнюю компоновку. Кого это не касается Размер root-контейнера этим не задаётся: Window отдаёт корню всю клиентскую область, см. forma_window_set_root .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_layout"
  },
  {
    "title": "forma_widget_get_layout",
    "text": "forma_widget_get_layout FORMA_API ⓘ FormaLayout forma_widget_get_layout(const FormaWidget *widget); Что делает Возвращает действующие правила ширины и высоты виджета. Что передать widget — Виджет, чьи правила размеров читаются. Что вернёт Текущие правила ширины и высоты; для NULL возвращаются два значения AUTO . Технические подробности Результат Возвращает структуру целиком, все поля с set == true . Для NULL — AUTO/AUTO. Удобно как основа для изменения одной оси перед forma_widget_set_layout .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_layout"
  },
  {
    "title": "forma_widget_set_position",
    "text": "forma_widget_set_position FORMA_API ⓘ bool forma_widget_set_position(FormaWidget *widget, FormaPos x, FormaPos y); Что делает Сохраняет позиционные hint'ы виджета относительно внутренней области его родителя. Что именно из них используется, решает контейнер: Float применяет обе оси, Box — только поперечную. Что передать widget — Виджет, который нужно позиционировать (не сам контейнер-родитель). x — Hint по горизонтали: forma_pos_px() , forma_pos_percent() , forma_pos_center() либо (FormaPos){0} для позиционирования по умолчанию. y — Hint по вертикали в тех же режимах. Что вернёт true , если оба hint'а приняты; false для NULL виджета, NaN, бесконечности или неизвестного режима — в этом случае прежние значения сохраняются. Технические подробности Что проверяется Каждая ось допустима, если set == false либо значение конечно, а режим — один из трёх известных. Нулевая структура (FormaPos){0} валидна и означает снятие hint'а. Размер не затрагивается Позиция не меняет ни выделенный размер виджета, ни intrinsic-размер родителя: она участвует только в раскладке ( формулы ). Кому передавать Вызов над контейнером-родителем координат его детей не задаёт — hint хранится у каждого child отдельно и переживает forma_widget_detach / forma_widget_attach . См. также: forma_widget_get_position , FormaPos , прикрепление детей .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_position"
  },
  {
    "title": "forma_widget_get_position",
    "text": "forma_widget_get_position FORMA_API ⓘ bool forma_widget_get_position(const FormaWidget *widget, FormaPos *x, FormaPos *y); Что делает Читает сохранённые позиционные hint'ы виджета. Что передать widget — Виджет, чьи hint'ы читаются. x — Адрес для hint'а по горизонтали; может быть NULL . y — Адрес для hint'а по вертикали; может быть NULL . Что вернёт true , если хотя бы один указатель задан; false для NULL виджета или двух NULL выходов. Технические подробности Не путать с координатами Возвращаются запрошенные hint'ы, а не фактические logical-координаты: разрешение PX/PERCENT/CENTER происходит в родителе во время раскладки и наружу не отдаётся. Частичное чтение Нулевой выход пропускается, второй всё равно записывается; поэтому forma_widget_get_position(w, 0, &y) корректен. См. также: forma_widget_set_position , позиции и их формулы .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_position"
  },
  {
    "title": "forma_widget_set_weight",
    "text": "forma_widget_set_weight FORMA_API ⓘ bool forma_widget_set_weight(FormaWidget *widget, float weight); Что делает Задаёт вес виджета в распределении FILL-пространства родительского Box по главной оси: остаток делится между FILL-детьми пропорционально весам. Что передать widget — Виджет-ребёнок Box, чей вес задаётся. weight — Конечное значение > 0 : вес 2 при равных ограничениях получает вдвое большую долю, чем вес 1. Что вернёт true при успехе; false для NULL виджета, окна с запрошенным удалением, нулевого, отрицательного, NaN или бесконечного веса — прежнее значение сохраняется. Технические подробности Default 1 — воспроизводит историческое деление остатка поровну, поэтому чтение через forma_widget_get_weight до первого set всегда даёт 1. Где не действует AUTO, FIXED и PERCENT размеры вес не читают; FloatLayout вес игнорирует целиком. Ограничения min / max ребёнка применяются к его доле после умножения на вес; при дефиците (Σmin больше области) веса не применяются — включается режим минимальных размеров.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_weight"
  },
  {
    "title": "forma_widget_get_weight",
    "text": "forma_widget_get_weight FORMA_API ⓘ float forma_widget_get_weight(const FormaWidget *widget); Что делает Возвращает вес виджета в распределении FILL-пространства Box. Что передать widget — Виджет, чей вес читается. Что вернёт Сохранённый вес; для NULL — 1. Технические подробности Default 1 — пока вес не задан явно.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_weight"
  },
  {
    "title": "forma_widget_set_pivot",
    "text": "forma_widget_set_pivot FORMA_API ⓘ bool forma_widget_set_pivot(FormaWidget *widget, float x, float y); Что делает Задаёт точку виджета, которую режимы позиционирования PX и PERCENT ставят в разрешённую координату. Обе оси независимы. Что передать widget — Виджет, чей пивот задаётся. x , y — Доли собственного размера виджета по каждой оси: (0,0) — левый верхний угол (default), (0.5,0.5) — центр; значения > 1 выносят точку за пределы виджета. Что вернёт true при успехе; false для NULL виджета, окна с запрошенным удалением, а также если хотя бы одна из координат NaN, бесконечна или отрицательна — прежний пивот сохраняется целиком. Технические подробности Где применяется В FloatLayout по обеим осям и в Box по поперечной оси. Режимы CENTER и END несут собственные фиксированные якоря и заданный пивот игнорируют; unset-позиция не позиционируется вовсе. Семантика Итоговое начало ребёнка: базовая координата режима минус pivot · S , где S — разрешённый размер по оси. Отсюда forma_pos_center(0.5f) при пивоте (0.5,*) даёт тот же результат, что и без пивота.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_pivot"
  },
  {
    "title": "forma_widget_get_pivot",
    "text": "forma_widget_get_pivot FORMA_API ⓘ bool forma_widget_get_pivot(const FormaWidget *widget, float *x, float *y); Что делает Читает сохранённый пивот виджета. Что передать widget — Виджет, чей пивот читается. x , y — Адреса для долей по осям; оба могут быть NULL (тогда вызов ничего не читает). Что вернёт true , если виджет и хотя бы один выход заданы; false для NULL виджета или двух NULL выходов. Технические подробности Частичное чтение Нулевой выход пропускается, второй всё равно записывается; default до первого set — (0, 0) .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_pivot"
  },
  {
    "title": "forma_widget_reorder",
    "text": "forma_widget_reorder FORMA_API ⓘ bool forma_widget_reorder(FormaWidget *widget, FormaWidgetReorder order); Что делает Меняет позицию виджета в порядке отрисовки среди его siblings: TO_FRONT / TO_BACK переносят в конец/начало цепочки, FORWARD / BACKWARD сдвигают на одну позицию. Что передать widget — Виджет, чей порядок меняется; родитель и поддерево не затрагиваются. order — Целевая позиция из FormaWidgetReorder . Что вернёт true при успехе, включая no-op у крайнего виджета для FORWARD/BACKWARD; false для NULL виджета, окна с запрошенным удалением, неизвестного значения и вызова во время forma_window_render . Технические подробности Что определяет порядок Порядок sibling chain — это порядок отрисовки (последний sibling рисуется поверх) и приоритет hit-test (последний sibling первым получает ввод), а также порядок обхода клавиатурного фокуса. Когда применяется Изменение применяется немедленно и видно со следующего прохода layout; внутри кадра (из обработчиков) вызов отклоняется с false — дерево нельзя менять во время его обхода.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_reorder"
  },
  {
    "title": "forma_widget_get_bounds",
    "text": "forma_widget_get_bounds FORMA_API ⓘ bool forma_widget_get_bounds(const FormaWidget *widget, FormaRect *out_bounds); Что делает Возвращает фактический прямоугольник виджета после layout — layout slot, вычисленный движком в последнем проходе, в котором виджет участвовал. Чтение O(1), без аллокаций и без повторного layout; вызов разрешён из callback. Что передать widget — Виджет, чья геометрия читается. out_bounds — Адрес FormaRect для результата; не может быть NULL . Что вернёт true , если виджет участвовал в последнем завершённом layout-проходе (или уже разложен в текущем незавершённом — при чтении из callback во время traversal). false для NULL widget/out_bounds, виджета вне owning FormaTree, отсутствия геометрии, недостоверного snapshot и detached виджета. Технические подробности Slot, а не hit region Прямоугольник полный, до clipping родительских контейнеров: часть, скрытая прокруткой или выходом за границы, в него входит. Для FILL-ребёнка со сдвигом позицией по поперечной оси hit-регион кликабельной части уже клипан, а bounds остаются полным slot'ом. Snapshot-семантика Функция не выполняет layout и не зависит от мыши: она читает геометрию, зафиксированную во время forma_window_render . Изменения дерева, hints и параметров контейнеров видны со следующего render. До первого прохода с участием виджета — false . Detached Detached виджет (собственное состояние или detached ancestor) даёт false : скрытый виджет не участвует в layout, и сохранённый rect не является фактическим. После forma_widget_attach геометрия снова доступна после следующего render. Виджет в состоянии отложенного удаления возвращает геометрию текущего прохода. Координаты Logical space клиентской области окна, те же единицы, что у событий FormaEvent ; для детей прокручиваемых контейнеров позиция уже включает scroll offset предков. Формат результата — FormaRect .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_bounds"
  },
  {
    "title": "forma_widget_set_constraints",
    "text": "forma_widget_set_constraints FORMA_API ⓘ bool forma_widget_set_constraints(FormaWidget *widget, const FormaConstraints *constraints); Что делает Задаёт ограничения размера виджета по обеим осям: min ограничивает итоговый размер снизу, max — сверху. Unset-поле сохраняет предыдущее значение, поэтому вызов является частичным обновлением. Что передать widget — Виджет, которому назначаются ограничения. constraints — FormaConstraints ; не может быть NULL . Удобно через макрос forma_constraints(...) . Что вернёт true при успехе; false для NULL widget/constraints, destroy_pending Window либо недопустимых значений — отрицательных, NaN, бесконечных или min > max . min == max и max == 0 допустимы. Технические подробности Как действуют Ограничения работают на любой size mode: AUTO и FIXED клампятся после разрешения размера, FILL учитывается родителем при распределении доступного пространства. Новая геометрия видна со следующего forma_window_render . Проверка итога Валидируется итоговое состояние: set-поле рассматривается как значение, unset-поле — как сохранённое ранее ограничение. При отказе прежние ограничения сохраняются без изменений. Одноимённые поля конфигураций Те же четыре поля есть в FormaXConfig ; значения из конфигурации и из set_constraints живут в одном состоянии — поздний вызов перезаписывает только set-поля.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_constraints"
  },
  {
    "title": "forma_widget_get_constraints",
    "text": "forma_widget_get_constraints FORMA_API ⓘ bool forma_widget_get_constraints(const FormaWidget *widget, FormaConstraints *constraints); Что делает Возвращает сохранённые ограничения размера виджета. Что передать widget — Виджет, чьи ограничения читаются. constraints — Адрес FormaConstraints для результата; не может быть NULL . Что вернёт true при успехе; false для NULL widget или NULL output. Unset-поля результата означают отсутствие ограничения. Технические подробности Цикл чтения Типичный способ частично обновить ограничения: прочитать, изменить нужные поля (сбросив остальным set ), записать обратно forma_widget_set_constraints — или forma_widget_clear_constraints , чтобы начать с чистого состояния.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_constraints"
  },
  {
    "title": "forma_widget_clear_constraints",
    "text": "forma_widget_clear_constraints FORMA_API ⓘ bool forma_widget_clear_constraints(FormaWidget *widget); Что делает Сбрасывает все ограничения размера виджета в unset-состояние: по обеим осям снова действуют только правила size mode и контейнера. Что передать widget — Виджет, чьи ограничения снимаются. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Отличие от set Это не установка нулевых ограничений, а перевод всех четырёх полей в unset: unset min — ноль, unset max — отсутствие верхней границы. Повторный вызов при уже сброшенных ограничениях успешен.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_clear_constraints"
  },
  {
    "title": "forma_widget_set_background",
    "text": "forma_widget_set_background FORMA_API ⓘ bool forma_widget_set_background(FormaWidget *widget, FormaColor color); Что делает Задаёт виджету собственный цвет фона. Что передать widget — Виджет, которому назначается фон. color — Цвет в формате RGBA. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Требование FormaColor обязан быть задан явно: (FormaColor){0} с set == false функция отвергает. Прозрачность задавайте через forma_rgba(0,0,0,0) . Кто решает fallback Класс виджета: контейнеры рисуют фон как закрашенную область, Label и Button используют его под текстом, forma_widget_clear_background возвращает обычное оформление.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_background"
  },
  {
    "title": "forma_widget_clear_background",
    "text": "forma_widget_clear_background FORMA_API ⓘ bool forma_widget_clear_background(FormaWidget *widget); Что делает Убирает собственный цвет фона и возвращает обычное оформление виджета. Что передать widget — Виджет, у которого снимается собственный фон. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Деталь Поле переводится во внутреннее состояние «не задано»; это отличается от установки прозрачного или чёрного цвета. Повторный вызов при уже снятом фоне успешен. Состояние «не задано» — допустимое состояние виджета: последующий частичный *_set без background в конфигурации проходит и сохраняет снятый фон, а set с явным background назначает его как обычно.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_clear_background"
  },
  {
    "title": "forma_widget_set_radius",
    "text": "forma_widget_set_radius FORMA_API ⓘ bool forma_widget_set_radius(FormaWidget *widget, float radius); Что делает Задаёт радиус скругления углов в логических пикселях. Что передать widget — Виджет, оформление которого нужно изменить. radius — Неотрицательный конечный радиус. Что вернёт true , если радиус сохранён; false для неверного виджета, отрицательного или бесконечного значения. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_radius"
  },
  {
    "title": "forma_widget_get_radius",
    "text": "forma_widget_get_radius FORMA_API ⓘ float forma_widget_get_radius(const FormaWidget *widget); Что делает Возвращает текущий радиус скругления углов. Что передать widget — Виджет, чей радиус скругления читается. Что вернёт Текущий радиус. Для NULL возвращается 0. Технические подробности Результат Текущий радиус в логических пикселях, для NULL — 0. Radius влияет только на отрисовку скругления и не участвует в измерении, см. forma_widget_set_radius .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_radius"
  },
  {
    "title": "forma_widget_set_font",
    "text": "forma_widget_set_font FORMA_API ⓘ bool forma_widget_set_font(FormaWidget *widget, FormaFont *font); Что делает Назначает шрифт одному виджету. Передача NULL возвращает шрифт окна. Что передать widget — Виджет, которому назначается шрифт. font — Шрифт из этого же окна или NULL , если функция поддерживает возврат к шрифту по умолчанию. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Владение Шрифт обязан принадлежать тому же окну; NULL снимает назначенный шрифт, и виджет снова использует шрифт окна. Ссылка не добавляет виджету владения шрифтом. Когда применяется Сразу, включая вызов из обработчика. После forma_font_destroy ссылка обнуляется автоматически.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_font"
  },
  {
    "title": "forma_widget_get_font",
    "text": "forma_widget_get_font FORMA_API ⓘ FormaFont *forma_widget_get_font(const FormaWidget *widget); Что делает Возвращает шрифт, назначенный непосредственно виджету. NULL означает, что используется шрифт окна. Что передать widget — Виджет, чей собственный шрифт читается. Что вернёт Назначенный непосредственно виджету шрифт или NULL , если используется шрифт окна. Технические подробности Результат Только шрифт, назначенный самому виджету. NULL означает «используется шрифт окна», а не ошибку: фактическое средство отрисовки этой функцией не узнать — см. forma_window_get_font .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_font"
  },
  {
    "title": "forma_widget_set_font_size",
    "text": "forma_widget_set_font_size FORMA_API ⓘ bool forma_widget_set_font_size(FormaWidget *widget, float size); Что делает Задаёт локальный размер текста одного виджета — переопределение поверх его шрифта ( .font виджета либо шрифт окна). Значение 0 снимает переопределение: виджет возвращается к собственному размеру шрифта. Что передать widget — Виджет с текстом (Label/Button/Input/Spinner и др.). size — Размер в пикселях: конечное значение > 0 устанавливает переопределение, 0 — сбрасывает. Что вернёт true при успехе; false , если виджет/окно не валидны, размер не конечный или отрицательный, шрифтов в окне нет либо загрузку варианта создать не удалось. Технические подробности Механика Виджет хранит только скаляр переопределения; фактический шрифт — вариант ( base, size ) из кэша окна: тот же файл и покрытие, зарегистрирован как обычный FormaFont и освобождается вместе с окном. Атлас перестраивается один раз на пару (шрифт, размер), сколько бы виджетов этот размер ни использовали — в отличие от forma_font_set_size , меняющей сам шрифт. Время вызова Вне render размер создаётся синхронно. Во время render кэшированный вариант применяется сразу, новый создаётся в drain-фазе следующего кадра (вызов вернёт true , до применения метрики прежнего размера). Связь с set_font forma_widget_set_font сбрасывает переопределение: размер был подобран под прежний базовый шрифт. Повторный set_font_size после смены шрифта задаёт размер от новой базы.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_font_size"
  },
  {
    "title": "forma_widget_get_font_size",
    "text": "forma_widget_get_font_size FORMA_API ⓘ float forma_widget_get_font_size(const FormaWidget *widget); Что делает Возвращает локальное переопределение размера текста виджета, заданное forma_widget_set_font_size . 0 означает «используется собственный размер шрифта». Что передать widget — Виджет, чей размер читается; NULL даёт 0 . Что вернёт Переопределённый размер в пикселях либо 0 , если переопределения нет. Технические подробности Результат Скаляр переопределения, а не фактический размер средства отрисовки: фактический шрифт — вариант базового шрифта в кэше окна и напрямую не возвращается.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_font_size"
  },
  {
    "title": "forma_widget_set_tooltip",
    "text": "forma_widget_set_tooltip FORMA_API ⓘ bool forma_widget_set_tooltip(FormaWidget *widget, const char *text); Что делает Задаёт текст tooltip виджета: при наведении курсора на виджет и истечении задержки рядом с курсором показывается плавающая неинтерактивная панель с этим текстом. Текст копируется и принадлежит виджету; NULL удаляет tooltip. Пустая строка хранится, но панель не показывает. Что передать widget — виджет, к которому относится подсказка. text — текст подсказки в UTF-8, читается только во время вызова; NULL удаляет tooltip. Что вернёт true , если текст сохранён или tooltip удалён; false — неверный указатель, виджет в отложенном удалении, отказ выделения памяти под копию. Технические подробности Механика показа Панель открывает общий tooltip-механизм Window: hover-кандидат определяется каждый кадр по hit-областям (видимые виджеты с непустым tooltip), показ откладывается на задержку стиля ( delay_ms , по умолчанию 500 мс) и пробуждает forma_window_wait_event — панель появляется и при неподвижной мыши. Закрытие — смена hover-кандидата, клик, начало drag, потеря фокуса окна, уничтожение виджета или окна. Полный контракт — forma_tooltip.h . Смена текста Изменение текста активного tooltip обновляет панель без переоткрытия; текст, превышающий max_width стиля, переносится на несколько строк. Владение Копия строки хранится в виджете и освобождается при forma_widget_destroy / forma_widget_delete и при разрушении окна. Возвращённый forma_widget_get_tooltip указатель живёт до следующего set или destroy виджета. Потоковая модель Вызов только на потоке-владельце runtime: из чужого потока отклоняется guard'ом, состояние не меняется.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_tooltip"
  },
  {
    "title": "forma_widget_get_tooltip",
    "text": "forma_widget_get_tooltip FORMA_API ⓘ const char *forma_widget_get_tooltip(const FormaWidget *widget); Что делает Возвращает текст tooltip виджета, заданный forma_widget_set_tooltip (указатель на внутренний буфер). NULL означает, что tooltip не задан. Что передать widget — виджет, чей текст читается; NULL даёт NULL . Что вернёт Указатель на внутренний буфер виджета, живущий до следующего set/destroy; освобождать нельзя. Технические подробности Время жизни Буфер перезаписывается при каждом set; указатель недействителен после смены текста, удаления tooltip или разрушения виджета. Пустая строка возвращается как \"\" — хранится, но панелью не отображается.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_tooltip"
  },
  {
    "title": "forma_widget_set_draggable",
    "text": "forma_widget_set_draggable FORMA_API ⓘ bool forma_widget_set_draggable(FormaWidget *widget, bool draggable); Что делает Разрешает или запрещает перетаскивать окно за область этого виджета. Что передать widget — Виджет в собственной строке заголовка окна. draggable — true , чтобы разрешить перетаскивание; false , чтобы запретить. Что вернёт true , если признак изменён; false для неверного указателя. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется. Область действия Становится ли область перетаскиванием окна, зависит от собственной строки заголовка: без forma_window_set_custom_titlebar ни одна область окно не перетаскивает. Виджет, назначенный titlebar, перетаскиваем по умолчанию. Наследование Дети draggable-виджета признак не наследуют: hit-области регистрируются для каждого виджета отдельно.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_draggable"
  },
  {
    "title": "forma_widget_is_draggable",
    "text": "forma_widget_is_draggable FORMA_API ⓘ bool forma_widget_is_draggable(const FormaWidget *widget); Что делает Проверяет, разрешено ли перетаскивать окно за область виджета. Что передать widget — Виджет, чей признак перетаскивания проверяется. Что вернёт true , если перетаскивание разрешено; иначе false . Технические подробности Смысл значения Собственный признак виджета. Окно при этом всегда считает областью перетаскивания и виджет, назначенный custom titlebar , — forma_widget_set_draggable для него не обязателен.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_is_draggable"
  },
  {
    "title": "forma_widget_name_valid",
    "text": "forma_widget_name_valid FORMA_API ⓘ bool forma_widget_name_valid(const char *name); Что делает Проверяет имя виджета по формату: непустая строка из ASCII-строчных букв, цифр и символа _ . Что передать name — проверяемая строка; NULL разрешён и означает «имени нет». Что вернёт true , если строка допустима как имя виджета; false для NULL , пустой строки и строк вне формата. Технические подробности Формат Соответствует регулярному выражению ^[a-z0-9_]+$ . Нормализации нет: \"ABC\" , \"a-b\" , \"a b\" и любые не-ASCII символы отклоняются целиком. Чистота Функция ничего не изменяет и не выделяет память; тот же критерий применяют поля name всех Forma*Config при create / set .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_name_valid"
  },
  {
    "title": "forma_widget_set_name",
    "text": "forma_widget_set_name FORMA_API ⓘ bool forma_widget_set_name(FormaWidget *widget, const char *name); Что делает Назначает виджету имя, переименовывает его или снимает имя (передача NULL ). Что передать widget — живой виджет своего окна. name — новое имя по формату forma_widget_name_valid или NULL , чтобы снять имя. Что вернёт true при установке, переименовании, снятии имени и при повторной установке того же имени; false , если имя недопустимо по формату, уже занято другим виджетом окна, не хватило памяти под копию строки или указатели неверны. Технические подробности Атомарность Все отказы происходят до изменения состояния: при false прежнее имя и запись в индексе окна остаются нетронутыми. Совпадение с текущим именем — успешный no-op без выделения памяти. Владение Виджет хранит собственную копию строки и освобождает её при снятии имени, удалении виджета и уничтожении окна. Уникальность Имя уникально в пределах одного Window и принадлежит ему; искать по имени можно через forma_window_find_widget , а NULL снимает имя и удаляет запись индекса. Поле name в Forma*Config при set применяет имя в составе всей конфигурации с той же атомарностью.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_name"
  },
  {
    "title": "forma_widget_get_name",
    "text": "forma_widget_get_name FORMA_API ⓘ const char *forma_widget_get_name(const FormaWidget *widget); Что делает Возвращает имя виджета или NULL , если имени нет. Что передать widget — виджет, чьё имя нужно получить. Что вернёт Не владеющий указатель на имя либо NULL для безымянного виджета и для NULL -аргумента. Технические подробности Время жизни Строка не копируется и принадлежит виджету: указатель действителен до смены или снятия имени, удаления виджета и уничтожения окна. Освобождать его нельзя.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_get_name"
  },
  {
    "title": "forma_widget_set_focus",
    "text": "forma_widget_set_focus FORMA_API ⓘ bool forma_widget_set_focus(FormaWidget *widget); Что делает Передаёт keyboard-фокус окна виджету. Фокус единственный на Window: предыдущий focused виджет теряет его, Input-виджеты деактивируют caret на следующем кадре через reconcile с native edit. Вызов разрешён как вне render, так и из callback доставки событий. Что передать widget — живой виджет этого окна: attached, видимый, не pending delete, focusable и enabled. Detached, скрытые, disabled и не-focusable виджеты фокус не принимают. Что вернёт true — фокус передан; false — NULL widget, окно уничтожается либо виджет не удовлетворяет требованиям. Технические подробности Фокус держится по id Менеджер фокуса хранит FormaObjectId , а не указатель: указатель, возвращённый из callback, разрешается проверкой жизненного цикла при каждом использовании. Удаление или detach focused виджета снимает фокус на ближайшем кадре. Из callback Внутри callback предыдущий focused виджет мог уже получить событие кадра; новый фокус действует с текущего кадра. Для Input-виджетов programmatic set_focus активирует native edit — последующий текстовый ввод попадает в этот Input. Tab-порядок Фокус не обязан совпадать с Tab-порядком: Tab всегда продолжает обход от текущего фокуса, programmatic фокус становится его отправной точкой.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_set_focus"
  },
  {
    "title": "forma_widget_clear_focus",
    "text": "forma_widget_clear_focus FORMA_API ⓘ bool forma_widget_clear_focus(FormaWidget *widget); Что делает Снимает keyboard-фокус окна, если он находится на этом виджете. Вызов разрешён из callback доставки событий. Что передать widget — виджет, чей фокус снимается. Что вернёт true — фокус был на виджете и снят; false — NULL widget либо фокус окна находится на другом виджете. Технические подробности Автоматическое снятие Фокус снимается сам при удалении, detach, скрытии или отключении focused виджета, при переключении экрана и при потере фокуса окна платформой; явный вызов нужен для программных сценариев.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_clear_focus"
  },
  {
    "title": "forma_widget_is_focused",
    "text": "forma_widget_is_focused FORMA_API ⓘ bool forma_widget_is_focused(const FormaWidget *widget); Что делает Сообщает, находится ли keyboard-фокус окна на этом виджете. Что передать widget — проверяемый виджет. Что вернёт true , если фокус этого окна на виджете; false — для NULL widget или виджета другого Window. Технические подробности Проверка Сравнение выполняется по id фокуса окна без обхода дерева; для виджета из другого окна всегда false .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_is_focused"
  },
  {
    "title": "forma_widget_on",
    "text": "forma_widget_on FORMA_API ⓘ FormaSubscription forma_widget_on(FormaWidget *widget, FormaEventType type, FormaEventCallbackFn callback, void *userdata); Что делает Подписывает callback на события type виджета. Событие получает каждый подписчик целевого виджета в порядке регистрации; одно raw-событие доставляется один раз, дублирования с существующими callbacks (on_click, on_change и т.п.) нет. Подписчиков на один тип может быть сколько угодно. Что передать widget — Виджет, чьи события нужно получать. type — Один из FormaEventType . callback — Функция-обработчик FormaEventCallbackFn ; NULL недопустим. userdata — Необязательный пользовательский контекст, передаётся обработчику без изменений. Что вернёт Id подписки в пределах owning Window; 0 при отказе — NULL widget/callback, недопустимый type , уничтожающееся окно или нехватка памяти. Полузарегистрированной подписки при OOM не остаётся. Технические подробности Время жизни Указатели на callback и userdata не копируются: они обязаны пережить виджет или обработчик, снятый до его уничтожения. При уничтожении виджета или окна все подписки освобождаются автоматически, id становится недействительным. Диапазон type type обязан быть одним из известных значений FormaEventType ; произвольные числа за пределами диапазона отклоняются и дают 0 . Widget-level типы (мышь, drag, enter/leave) подписываются только здесь; window-level типы (KEY_DOWN, KEY_UP, TEXT_INPUT, WINDOW_FOCUS, WINDOW_RESIZED, WINDOW_CLOSE_REQUESTED, DROP_FILE, DROP_TEXT) отклоняются — для них используется forma_window_on . Разрешён из callback Подписка, сделанная во время доставки, не получает уже обрабатываемое событие, но действует со следующего события кадра. Хранение Heap-аллокация — один массив подписок на виджет, растёт по мере добавления; пустой список не выделяет память.",
    "kind": "API",
    "url": "api-widget.html#forma_widget_on"
  },
  {
    "title": "forma_widget_off",
    "text": "forma_widget_off FORMA_API ⓘ bool forma_widget_off(FormaWidget *widget, FormaSubscription subscription); Что делает Отменяет подписку, полученную от forma_widget_on . Вне доставки подписка удаляется немедленно; во время доставки callback текущего события — отписка отложена до конца кадра: эта подписка больше не вызывается для текущего и последующих событий кадра. Что передать widget — Виджет, чья подписка отменяется (владелец id). subscription — Идентификатор подписки; 0 недопустим и не выдаётся. Что вернёт true — подписка деактивирована; false — NULL widget, нулевой id либо подписка не существует или уже отменена. Успешной отписка бывает ровно один раз. Технические подробности Отложенная отписка Отписка из callback текущего события не трогает массив доставки: очередь применяется в конце кадра, поэтому пары on/off в одном кадре безопасны. Автоочистка При уничтожении виджета или owning Window подписки исчезают вместе с ними; повторная отписка тех же id после этого возвращает false .",
    "kind": "API",
    "url": "api-widget.html#forma_widget_off"
  },
  {
    "title": "Виджеты",
    "text": "Виджеты",
    "kind": "Раздел",
    "url": "api-widget.html#api-widget-title"
  },
  {
    "title": "forma_widget.h",
    "text": "forma_widget.h",
    "kind": "Раздел",
    "url": "api-widget.html#header-forma_widget"
  },
  {
    "title": "forma_event.h",
    "text": "forma_event.h",
    "kind": "Раздел",
    "url": "api-widget.html#header-forma_event"
  },
  {
    "title": "forma_window_create",
    "text": "forma_window_create FORMA_API ⓘ FormaWindow *forma_window_create(const FormaWindowConfig *config); Что делает Создаёт окно FormaGUI с указанным заголовком, размером и ограничениями. Что передать config — Заголовок, начальный размер и ограничения нового окна; указатель не может быть NULL . Что вернёт Указатель на созданный объект или NULL , если создать его не удалось. Технические подробности Ограничение Реализация поддерживает только одно одновременно живое Window. Проверка Размеры должны быть положительными и находиться между ненулевыми min/max ограничениями. Единственное окно Среда выполнения хранит один корень: второе окно не создать, пока живёт первое. Проверка конфигурации config обязана быть ненулевой; width и height положительны; отрицательные min_* / max_* недопустимы, нулевой потолок означает «без ограничения», а заданный диапазон обязан включать начальный размер. Заголовок title == NULL допустим и даёт пустой заголовок; строка копируется.",
    "kind": "API",
    "url": "api-window.html#forma_window_create"
  },
  {
    "title": "forma_window_destroy",
    "text": "forma_window_destroy FORMA_API ⓘ void forma_window_destroy(FormaWindow *window); Что делает Закрывает окно и освобождает его дерево, экраны, шрифты и изображения. Вне кадра освобождение происходит сразу; во время кадра функция только закрывает окно, а память освободит повторный вызов после возврата из forma_window_render . Что передать window — Ранее созданное окно. Что вернёт Функция ничего не возвращает. Технические подробности Два разных случая Вызов из обработчика или из любого места внутри кадра ( render_depth , обход дерева или область изменений активны) выставляет destroy_pending , закрывает окно и оставляет его память нетронутой. Освобождение выполняется вторым вызовом этой же функции, когда кадр уже завершился. См. закрытие и освобождение окна . После запроса Пока destroy_pending не снят, окно закрыто, кадры игнорируются, виджеты и ресурсы целы, а forma_window_get_root возвращает NULL . Никакая другая функция окно не освободит. Владение Window владеет всеми своими виджетами, менеджерами экранов, изображениями и шрифтами и освобождает их при очистке. Все их указатели после этого недействительны.",
    "kind": "API",
    "url": "api-window.html#forma_window_destroy"
  },
  {
    "title": "forma_window_is_open",
    "text": "forma_window_is_open FORMA_API ⓘ bool forma_window_is_open(const FormaWindow *window); Что делает Сообщает, нужно ли продолжать главный цикл окна. Что передать window — Ранее созданное окно. Что вернёт true , пока окно открыто; иначе false . Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-window.html#forma_window_is_open"
  },
  {
    "title": "forma_window_render",
    "text": "forma_window_render FORMA_API ⓘ void forma_window_render(FormaWindow *window); Что делает Обрабатывает события и рисует один кадр интерфейса: обход дерева, всплывающие элементы, затем применение отложенных изменений дерева и переключения экрана. Что передать window — Ранее созданное окно. Что вернёт Функция ничего не возвращает. Технические подробности Ничего не освобождает Даже при выставленном destroy_pending функция не уничтожает Window — освобождение делает только повторный forma_window_destroy . Когда кадр пропускается Для NULL , закрытого окна, окна с destroy_pending , а также при рекурсивном вызове (ненулевой render_depth ) функция возвращается немедленно. Границы кадра Весь кадр обёрнут в область изменений: запросы отсоединения , присоединения и удаления , сделанные в обработчиках, применяются после nk_end и завершения обхода — то есть по выходе из этой функции, а не по выходе из обработчика. Обработчики событий вызываются внутри кадра. См. время жизни объектов . Кеш измерения Действует только внутри кадра и сбрасывается при входе и выходе виджета.",
    "kind": "API",
    "url": "api-window.html#forma_window_render"
  },
  {
    "title": "forma_window_invalidate",
    "text": "forma_window_invalidate FORMA_API ⓘ void forma_window_invalidate(FormaWindow *window); Что делает Помечает форму изменённой: следующий forma_window_wait_event завершится немедленно, а кадр будет отрисован при следующем forma_window_render . Что передать window — Ранее созданное окно. Что вернёт Функция ничего не возвращает. Технические подробности Когда обязательна После любых вызовов FormaGUI между кадрами, изменяющих видимое состояние (свойства виджетов, перестроения declarative-слоя, пересборка шрифтов, экраны), если основной цикл использует forma_window_wait_event . Автоматические отметки Изменения внутри forma_window_render (колбэки) и ввод пользователя помечают кадр нужным сами — вызов не требуется. Повторные вызовы Идемпотентна: повторная отметка уже изменённой формы ничего не меняет.",
    "kind": "API",
    "url": "api-window.html#forma_window_invalidate"
  },
  {
    "title": "forma_window_wait_event",
    "text": "forma_window_wait_event FORMA_API ⓘ bool forma_window_wait_event(FormaWindow *window, uint32_t timeout_ms); Что делает Блокирует поток до появления события окна либо до отметки forma_window_invalidate . Сообщает, нужен ли сейчас рендер. Что передать window — Ранее созданное окно. timeout_ms — Таймаут ожидания в миллисекундах: 0 проверяет состояние без ожидания; FORMA_WINDOW_WAIT_FOREVER ждёт неограниченно долго. Что вернёт true , если рендер сейчас нужен: есть событие в очереди либо форма помечена изменённой; false , если истёк timeout_ms без событий — приложение может пропустить forma_window_render и подождать снова. Технические подробности События не потребляются Ожидание не доставляет и не обрабатывает события — их обработает следующий forma_window_render . Независимость от рендера Возврат false не изменяет состояние Window: ожидание и рендер независимы. Дежурный цикл while (forma_window_is_open(window)) { if (forma_window_wait_event(window, 16)) forma_window_render(window); } . Задержка Пробуждение ограничено системным таймером (~10–15 мс); приложениям с самыми низкими требованиями к задержке ввода следует рендерить каждый кадр. Tooltip-дедлайн Ожидание показа tooltip (наведён виджет с tooltip, задержка не истекла) клампит таймаут: даже FORMA_WINDOW_WAIT_FOREVER вернётся к истечению задержки, чтобы кадр открыл панель при неподвижной мыши. Без ожидающего tooltip поведение цикла не меняется.",
    "kind": "API",
    "url": "api-window.html#forma_window_wait_event"
  },
  {
    "title": "forma_window_set_root",
    "text": "forma_window_set_root FORMA_API ⓘ bool forma_window_set_root(FormaWindow *window, FormaWidget *root); Что делает Назначает, заменяет или очищает единственный корневой layout-контейнер Window. Что передать window — Ранее созданное окно. root — неприсоединённые Box/Float из этого же окна или NULL для удаления текущего root. Что вернёт true при успешном назначении, замене, очистке или повторном назначении того же root; false при нарушении ограничений или невозможности присоединить виджет. Технические подробности Ограничения Root должен принадлежать Window, иметь признак layout root и отсутствовать в дереве. Такой признак есть только у Box и Float. Вызов запрещён во время отрисовки, обхода дерева, области изменений и уничтожения Window. Геометрия Root получает всю логическую клиентскую область без внешнего отступа Nuklear. Его сохранённые width/height не определяют размер области root. Замена и владение Новый root сначала присоединяется к дереву. После успеха прежний root и всё его поддерево уничтожаются; при ошибке прежний root сохраняется. Window владеет возвращенными create-функциями виджетами и уничтожает оставшиеся объекты при очистке. NULL Передача NULL уничтожает текущее поддерево root. Повторная очистка пустого Window успешна.",
    "kind": "API",
    "url": "api-window.html#forma_window_set_root"
  },
  {
    "title": "forma_window_get_root",
    "text": "forma_window_get_root FORMA_API ⓘ FormaWidget *forma_window_get_root(const FormaWindow *window); Что делает Возвращает текущий корневой layout-контейнер Window. Что передать window — Окно, root которого нужно получить. Что вернёт Принадлежащий Window указатель на root либо NULL , если root отсутствует, ожидает удаления или Window ожидает уничтожения. Технические подробности Отложенное удаление Функция чтения проверяет узел дерева и возвращает NULL сразу после принятого отложенного запроса на удаление root, до физического освобождения в конце области изменений. Время жизни Указатель становится недействительным после удаления или замены root; освобождать его отдельно нельзя.",
    "kind": "API",
    "url": "api-window.html#forma_window_get_root"
  },
  {
    "title": "forma_window_set_font",
    "text": "forma_window_set_font FORMA_API ⓘ bool forma_window_set_font(FormaWindow *window, FormaFont *font); Что делает Выбирает основной шрифт окна. Передача NULL возвращает стандартный шрифт. Что передать window — Ранее созданное окно. font — Шрифт из этого же окна или NULL , если функция поддерживает возврат к шрифту по умолчанию. Что вернёт true при успехе; false , если аргументы или состояние объекта не позволяют выполнить операцию. Технические подробности Проверка Для нулевого указателя или объекта неподходящего вида возвращается false ; состояние объекта не меняется.",
    "kind": "API",
    "url": "api-window.html#forma_window_set_font"
  },
  {
    "title": "forma_window_get_font",
    "text": "forma_window_get_font FORMA_API ⓘ FormaFont *forma_window_get_font(const FormaWindow *window); Что делает Возвращает основной шрифт окна или NULL , если используется стандартный. Что передать window — Ранее созданное окно. Что вернёт Основной шрифт окна или NULL , если используется встроенный шрифт. Технические подробности Проверка Для нулевого или недействительного указателя возвращается NULL .",
    "kind": "API",
    "url": "api-window.html#forma_window_get_font"
  },
  {
    "title": "forma_window_set_custom_titlebar",
    "text": "forma_window_set_custom_titlebar FORMA_API ⓘ bool forma_window_set_custom_titlebar(FormaWindow *window, FormaWidget *widget); Что делает Назначает виджет в качестве собственной строки заголовка. Передача NULL возвращает системное оформление окна. Что передать window — Ранее созданное окно. widget — Виджет для строки заголовка или NULL , чтобы вернуть системную строку. Что вернёт true при успехе; false , если виджет принадлежит другому окну или не может быть строкой заголовка. Технические подробности Условия Виджет должен принадлежать окну, находиться в дереве и быть видимым. Во время отрисовки функция возвращает false. Удаление Удаление назначенного titlebar автоматически возвращает системное оформление.",
    "kind": "API",
    "url": "api-window.html#forma_window_set_custom_titlebar"
  },
  {
    "title": "forma_window_get_custom_titlebar",
    "text": "forma_window_get_custom_titlebar FORMA_API ⓘ FormaWidget *forma_window_get_custom_titlebar(const FormaWindow *window); Что делает Возвращает виджет собственной строки заголовка или NULL . Что передать window — Ранее созданное окно. Что вернёт Виджет собственной строки заголовка или NULL , если используется системная строка. Технические подробности Проверка Для нулевого или недействительного указателя возвращается NULL .",
    "kind": "API",
    "url": "api-window.html#forma_window_get_custom_titlebar"
  },
  {
    "title": "forma_window_set_title",
    "text": "forma_window_set_title FORMA_API ⓘ bool forma_window_set_title(FormaWindow *window, const char *title); Что делает Задаёт заголовок окна. Изменение видно в строке заголовка ОС сразу (до следующего кадра). Что передать window — ранее созданное окно. title — новая строка заголовка, UTF-8; NULL означает пустой заголовок. Что вернёт true при установке; false — NULL window, окно уничтожается или поток не владелец. Технические подробности Поток Только поток-владелец runtime, вне кадра и из callback — как остальные платформенные мутации окна. Строка копируется платформой при вызове.",
    "kind": "API",
    "url": "api-window.html#forma_window_set_title"
  },
  {
    "title": "forma_window_set_progress_state",
    "text": "forma_window_set_progress_state FORMA_API ⓘ bool forma_window_set_progress_state(FormaWindow *window, FormaProgressState state); Что делает Устанавливает состояние индикатора прогресса кнопки окна в панели задач ( FormaProgressState ). Что передать window — ранее созданное окно. state — значение FormaProgressState ; прочие значения отклоняются. Что вернёт true при установке; false — NULL window, неизвестное состояние, окно уничтожается, поток не владелец либо платформа не поддерживает индикатор. Технические подробности Платформы Windows отображает состояния различимо (PAUSED — жёлтый, ERROR — красный); на Linux вид индикатора зависит от окружения. Значение передаётся платформе как есть, FORMA_PROGRESS_NORMAL работает вместе с forma_window_set_progress_value .",
    "kind": "API",
    "url": "api-window.html#forma_window_set_progress_state"
  },
  {
    "title": "forma_window_set_progress_value",
    "text": "forma_window_set_progress_value FORMA_API ⓘ bool forma_window_set_progress_value(FormaWindow *window, float value); Что делает Задаёт значение обычного прогресса панели задач; влияет на отображение при состоянии FORMA_PROGRESS_NORMAL . Что передать window — ранее созданное окно. value — доля выполнения в диапазоне 0.0…1.0; вне диапазона, NaN и бесконечность отклоняются. Что вернёт true при установке; false — NULL window, недопустимое значение, окно уничтожается, поток не владелец либо платформа не поддерживает индикатор. Технические подробности Диапазон Проверка строгая: value < 0.0f , value > 1.0f , NaN и INFINITY отклоняются с false без изменения состояния.",
    "kind": "API",
    "url": "api-window.html#forma_window_set_progress_value"
  },
  {
    "title": "forma_window_set_icon",
    "text": "forma_window_set_icon FORMA_API ⓘ bool forma_window_set_icon(FormaWindow *window, const char *path); Что делает Устанавливает иконку окна из файла изображения (форматы stb_image: PNG, JPEG, BMP и другие). Изображение декодируется в RGBA и копируется платформе: файл после возврата может быть удалён, пиксели освобождаются функцией. Что передать window — ранее созданное окно. path — путь к изображению, UTF-8; NULL — отказ (сброс иконки платформой не поддерживается). Что вернёт true при установке; false — NULL window/path, файл не читается или не декодируется, окно уничтожается, поток не владелец. Технические подробности Платформы Вид иконки панели задач на Linux зависит от окружения (Window Manager). Декодирование выполняет stb_image в потоке-владельце; большой файл увеличивает длительность вызова.",
    "kind": "API",
    "url": "api-window.html#forma_window_set_icon"
  },
  {
    "title": "forma_window_flash",
    "text": "forma_window_flash FORMA_API ⓘ bool forma_window_flash(FormaWindow *window, FormaFlashOperation operation); Что делает Привлекает внимание к окну миганием в панели задач ( FormaFlashOperation ). Что передать window — ранее созданное окно. operation — CANCEL (остановить), BRIEFLY (однократно) или UNTIL_FOCUSED (до фокуса); прочие значения отклоняются. Что вернёт true при выполнении; false — NULL window, неизвестная операция, окно уничтожается, поток не владелец либо платформа не поддерживает мигание. Технические подробности Поток Только поток-владелец runtime. Повторный вызов заменяет активную операцию; FORMA_FLASH_CANCEL останавливает мигание и возвращает true .",
    "kind": "API",
    "url": "api-window.html#forma_window_flash"
  },
  {
    "title": "forma_window_hide",
    "text": "forma_window_hide FORMA_API ⓘ void forma_window_hide(FormaWindow *window); Что делает Скрывает окно. Скрытое окно не разрушено: forma_window_render продолжает выполняться — pump событий, очередь задач forma_window_post , dispatch и подписки живы; пропускаются traversal, отрисовка и swap. Диалоги и tray-доставки продолжают приходить. Что передать window — ранее созданное окно. Что вернёт Ничего; повторный hide — no-op. Технические подробности Закрытие Поведение закрытия не меняется: подписчик WINDOW_CLOSE_REQUESTED решает сам — показать окно ( forma_window_show ) или уничтожить ( forma_window_destroy ); перехват закрытия ради сворачивания в tray — задача приложения. QUIT без отмены закрывает скрытое окно штатно. Ограничения Вызов во время render/callback отклоняется (как мутации дерева). Поток — только владелец runtime.",
    "kind": "API",
    "url": "api-window.html#forma_window_hide"
  },
  {
    "title": "forma_window_show",
    "text": "forma_window_show FORMA_API ⓘ void forma_window_show(FormaWindow *window); Что делает Показывает ранее скрытое окно и помечает кадр нужным (invalidate). Что передать window — ранее созданное окно. Что вернёт Ничего; повторный show для видимого окна — no-op. Технические подробности Ограничения Вызов во время render/callback отклоняется. Поток — только владелец runtime. Состояние проверяется forma_window_is_hidden .",
    "kind": "API",
    "url": "api-window.html#forma_window_show"
  },
  {
    "title": "forma_window_is_hidden",
    "text": "forma_window_is_hidden FORMA_API ⓘ bool forma_window_is_hidden(const FormaWindow *window); Что делает Возвращает true , если окно скрыто forma_window_hide и ещё не показано обратно. Что передать window — ранее созданное окно. Что вернёт Признак скрытия; NULL window даёт false . Технические подробности Семантика Флаг именно FormaGUI: свёрнутое пользователем окно не «hidden». Скрытие не разрушает окно и не отменяет подписки, задачи и tray — см. forma_window_hide .",
    "kind": "API",
    "url": "api-window.html#forma_window_is_hidden"
  },
  {
    "title": "forma_window_find_widget",
    "text": "forma_window_find_widget FORMA_API ⓘ FormaWidget *forma_window_find_widget(FormaWindow *window, const char *name); Что делает Ищет в окне живой виджет по имени и возвращает его указатель. Что передать window — ранее созданное окно. name — имя виджета в этом окне. Что вернёт Указатель на виджет или NULL , если имя не назначено ни одному живому виджету окна либо аргументы неверны. Технические подробности Область действия Индексы имён принадлежат конкретному Window, глобального реестра нет: одно и то же имя может быть занято в разных окнах. Имена не пересекаются со служебными именами внутренних контейнеров Nuklear. Отсоединённые виджеты Найдутся и отсоединённые (detached) живые виджеты; после удаления виджета или уничтожения окна имя в индексе не остаётся. Результат указывает на объект, которым владеет Window, — освобождать его нельзя. Проверка Функция не выделяет память; NULL -окно, NULL или пустое имя дают NULL .",
    "kind": "API",
    "url": "api-window.html#forma_window_find_widget"
  },
  {
    "title": "forma_window_on",
    "text": "forma_window_on FORMA_API ⓘ FormaSubscription forma_window_on(FormaWindow *window, FormaEventType type, FormaEventCallbackFn callback, void *userdata); Что делает Подписывает callback на window-level события окна: KEY_DOWN, KEY_UP, TEXT_INPUT, WINDOW_FOCUS, WINDOW_RESIZED, WINDOW_CLOSE_REQUESTED, DROP_FILE, DROP_TEXT. Доставка — в порядке регистрации вместе с доставкой событий кадра, до traversal. Подписчики виджета и window-level подписчики — независимые уровни, bubbling между ними отсутствует. Что передать window — ранее созданное окно. type — window-level тип FormaEventType ; widget-level типы (мышь, drag, enter/leave) отклоняются — их подписка выполняется через forma_widget_on . callback — функция-обработчик FormaEventCallbackFn ; NULL недопустим. userdata — необязательный пользовательский контекст, передаётся обработчику без изменений. Что вернёт Id подписки в пределах окна; 0 при отказе — NULL window/callback, недопустимый type , окно уничтожается или нехватка памяти. Полузарегистрированной подписки при OOM не остаётся. Технические подробности Фильтр windowID События платформы чужих окон (windowID не совпадает с окном) отбраковываются до dispatch; события без привязки к windowID доходят. Payload WINDOW_RESIZED передаёт логический размер клиентской области; TEXT_INPUT — UTF-8 текст платформенного ввода, указатель валиден только внутри callback; WINDOW_CLOSE_REQUESTED — запрос закрытия: подписчик отменяет его через default_prevented (окно остаётся открытым, следующий запрос доставляется заново); без отмены окно закрывается штатно; DROP_FILE/DROP_TEXT — as.drop с UTF-8 строкой и точкой drop, строки валидны до следующего кадра. Подписка из callback Подписка, сделанная во время доставки события, не получает уже обрабатываемое событие, но действует со следующего. Отписка во время доставки отложена до конца dispatch. Heap-аллокация — один массив на окно, растёт по мере подписок.",
    "kind": "API",
    "url": "api-window.html#forma_window_on"
  },
  {
    "title": "forma_window_off",
    "text": "forma_window_off FORMA_API ⓘ bool forma_window_off(FormaWindow *window, FormaSubscription id); Что делает Отменяет window-level подписку, полученную от forma_window_on . Семантика совпадает с forma_widget_off : вне доставки — немедленно, во время доставки callback текущего события — отложена до конца кадра. Что передать window — окно-владелец подписки. id — идентификатор подписки; 0 недопустим и не выдаётся. Что вернёт true — подписка деактивирована; false — NULL window, нулевой id либо подписка не существует или уже отменена. Повторная отписка того же id возвращает false ; подписки виджетов отменяются только forma_widget_off . Технические подробности Автоочистка При уничтожении окна все window-level подписки освобождаются автоматически; id после этого недействителен. Отложенная отписка не трогает массив доставки текущего кадра.",
    "kind": "API",
    "url": "api-window.html#forma_window_off"
  },
  {
    "title": "forma_window_get_focused",
    "text": "forma_window_get_focused FORMA_API ⓘ FormaWidget *forma_window_get_focused(FormaWindow *window); Что делает Возвращает виджет, на котором сейчас находится keyboard-фокус окна. Что передать window — ранее созданное окно. Что вернёт Указатель на focused виджет или NULL , если фокуса нет либо аргументы неверны. Технические подробности Время жизни Указатель разрешается поиском по дереву в момент вызова и принадлежит Window: хранить его между кадрами запрещено, освобождать нельзя. Для NULL -окна возвращается NULL .",
    "kind": "API",
    "url": "api-window.html#forma_window_get_focused"
  },
  {
    "title": "forma_window_post",
    "text": "forma_window_post FORMA_API ⓘ bool forma_window_post(FormaWindow *window, FormaWindowTaskFn task, void *userdata); Что делает Ставит задачу FormaWindowTaskFn в потокобезопасную очередь Window из любого потока. Задача выполняется в UI-потоке в начале следующего forma_window_render , до dispatch событий кадра и traversal. Это единственный потокобезопасный вход в API Window. Что передать window — ранее созданное окно. task — функция задачи FormaWindowTaskFn ; NULL недопустим. userdata — необязательный пользовательский контекст, передаётся задаче без изменений; библиотека его не копирует и не освобождает. Что вернёт true при постановке в очередь; false — NULL window/task, окно уничтожается или нехватка памяти узла очереди (задача не выполняется ни в каком кадре). Технические подробности Потоковая модель Window и всё его содержимое принадлежат одному потоку-владельцу runtime — тому, который создал окно и вызывает forma_window_render . Прямые вызовы любого другого API Window из других потоков отклоняются guard'ом до доступа к объектам (см. потоковую модель ). Очередь FIFO, порядок постов сохраняется; выполнение задач помечает кадр нужным. Ограничения Задача не должна уничтожать Window синхронно: forma_window_destroy из задачи откладывается штатным образом (destroy_pending), оставшиеся задачи кадра пропускаются. Владелец приложения обязан завершить (join) все worker-потоки до forma_window_destroy — пост в уже уничтоженное окно не определён. Задача не может отменить своё выполнение: очередь не очищается API пользователя. Доступ из задачи В момент выполнения колбэк находится в UI-потоке в начале кадра и получает полный доступ к API Window, как обычный колбэк рендера.",
    "kind": "API",
    "url": "api-window.html#forma_window_post"
  },
  {
    "title": "forma_window_set_tooltip_style",
    "text": "forma_window_set_tooltip_style FORMA_API ⓘ bool forma_window_set_tooltip_style(FormaWindow *window, const FormaTooltipStyle *style); Что делает Задаёт стиль tooltip окна: фон, цвет текста, шрифт и его размер, padding, radius, максимальную ширину панели и задержку показа ( FormaTooltipStyle ). Строка копируется семантически; NULL style возвращает стиль по умолчанию. Что передать window — ранее созданное окно. style — конфигурация FormaTooltipStyle (удобен макрос forma_tooltip_config ); читается только во время вызова; NULL — сброс к дефолтам. Что вернёт true , если стиль применён; false — NULL window, окно в destroy_pending, font чужого окна. Технические подробности Применение к активной панели Изменение стиля применяется к уже показанному tooltip: цвета и radius панель читает каждый кадр; текстовые метрики (padding/font/font_size/max_width) пересчитывают размер и положение панели; delay_ms действует на последующие задержки (текущее ожидание показа не пере-planning'ается). Шрифт font — существующий handle этого же окна (см. forma_font_load ); шрифт чужого окна отклоняется. font_size unset/0 использует собственный размер шрифта. Дефолты Unset-поля: фон forma_rgb(38,38,38) , текст forma_rgb(235,235,235) , padding 6, radius 3, max_width 280 (текст шире переносится), delay_ms 500.",
    "kind": "API",
    "url": "api-window.html#forma_window_set_tooltip_style"
  },
  {
    "title": "forma_window_get_tooltip_style",
    "text": "forma_window_get_tooltip_style FORMA_API ⓘ bool forma_window_get_tooltip_style(const FormaWindow *window, FormaTooltipStyle *style); Что делает Копирует текущий стиль tooltip окна, включая unresolved поля: set-поля возвращаются как заданные, unset — как unset. Что передать window — ранее созданное окно. style — структура, в которую копируется стиль. Что вернёт true , если стиль скопирован; false — NULL window/style. Технические подробности Симметрия Результат можно передать в forma_window_set_tooltip_style без изменений (round-trip). Handle шрифта возвращается как есть, без проверки живости — проверку выполняет set.",
    "kind": "API",
    "url": "api-window.html#forma_window_get_tooltip_style"
  },
  {
    "title": "Окно",
    "text": "Окно",
    "kind": "Раздел",
    "url": "api-window.html#api-window-title"
  },
  {
    "title": "forma_window.h",
    "text": "forma_window.h",
    "kind": "Раздел",
    "url": "api-window.html#header-forma_window"
  },
  {
    "title": "forma_tooltip.h",
    "text": "forma_tooltip.h",
    "kind": "Раздел",
    "url": "api-window.html#header-forma_tooltip"
  },
  {
    "title": "Справочник API",
    "text": "Справочник API",
    "kind": "Раздел",
    "url": "api.html#api-reference-title"
  },
  {
    "title": "Модули справочника",
    "text": "Модули справочника",
    "kind": "Раздел",
    "url": "api.html#api-modules-title"
  },
  {
    "title": "Публичные объявления заголовков",
    "text": "Публичные объявления заголовков",
    "kind": "Раздел",
    "url": "api.html#public-declarations-title"
  },
  {
    "title": "Архитектура",
    "text": "Архитектура",
    "kind": "Раздел",
    "url": "architecture.html#architecture-title"
  },
  {
    "title": "Кадр и обработка событий",
    "text": "Кадр и обработка событий",
    "kind": "Раздел",
    "url": "architecture.html#render-cycle-title"
  },
  {
    "title": "Потоки и повторный вход",
    "text": "Потоки и повторный вход",
    "kind": "Раздел",
    "url": "architecture.html#threading-title"
  },
  {
    "title": "FormaBoxDirectionValue direction;",
    "text": "FormaBoxDirectionValue FormaSize width; FormaSize FormaSize height; FormaSize </tr",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-direction"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric <t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric </td",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetric </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaPadding padding; FormaPadding </a",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaPadding padding; FormaPadding FormaSpacing spacing; FormaSpacing </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-max_height"
  },
  {
    "title": "FormaPadding padding;",
    "text": "FormaPadding FormaSpacing spacing; FormaSpacing FormaColor background; FormaColor",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-padding"
  },
  {
    "title": "FormaSpacing spacing;",
    "text": "FormaSpacing FormaColor background; FormaColor FormaMetric radius; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-spacing"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaMetric radius; FormaMetric FormaBool scrollable; FormaBool <t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-background"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaBool scrollable; FormaBool FormaEffects effects; FormaEffects",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-radius"
  },
  {
    "title": "FormaBool scrollable;",
    "text": "FormaBool FormaEffects effects; FormaEffects const char *name; const char * <code id=\"c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-scrollable"
  },
  {
    "title": "FormaEffects effects;",
    "text": "FormaEffects const char *name; const char * FormaBoxJustifyValue justify; FormaBoxJustifyValue </a",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-effects"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaBoxJustifyValue justify; FormaBoxJustifyValue FormaFloatConfig width , height — AUTO; padding — For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-name"
  },
  {
    "title": "FormaBoxJustifyValue justify;",
    "text": "FormaBoxJustifyValue FormaFloatConfig width , height — AUTO; padding — FormaPadding , четыре стороны (top/right/bottom/left), все конечные ≥ 0; radius — конечная ≥ 0; background — фон; scro",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaBoxConfig-justify"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric <t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaPadding padding; FormaPadding</code",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaPadding padding; FormaPadding FormaColor background; FormaColor </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-max_height"
  },
  {
    "title": "FormaPadding padding;",
    "text": "FormaPadding FormaColor background; FormaColor FormaMetric radius; FormaMetric <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-padding"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaMetric radius; FormaMetric FormaBool scrollable; FormaBool </t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-background"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaBool scrollable; FormaBool FormaEffects effects; FormaEffects <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-radius"
  },
  {
    "title": "FormaBool scrollable;",
    "text": "FormaBool FormaEffects effects; FormaEffects const char *name; const char * </table",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-scrollable"
  },
  {
    "title": "FormaEffects effects;",
    "text": "FormaEffects const char *name; const char * FormaLabelConfig text копируется (NULL создаёт пустой текст и при set не меняет); размеры AUTO; background<",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-effects"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaLabelConfig text копируется (NULL создаёт пустой текст и при set не меняет); размеры AUTO; background / text_color — overrides; padding/radius ≥ 0, default 0; alignment default LEFT; vertical_alignment MIDDLE; <cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFloatConfig-name"
  },
  {
    "title": "const char *text;",
    "text": "const char * FormaSize width; FormaSize FormaSize height; FormaSize <code id=\"cf-Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-text"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric <t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaColor background; FormaColor</code",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaColor background; FormaColor FormaColor text_color; FormaColor </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-max_height"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaColor text_color; FormaColor FormaMetric padding_x; FormaMetric </a",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-background"
  },
  {
    "title": "FormaColor text_color;",
    "text": "FormaColor FormaMetric padding_x; FormaMetric FormaMetric padding_y; FormaMetric </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-text_color"
  },
  {
    "title": "FormaMetric padding_x;",
    "text": "FormaMetric FormaMetric padding_y; FormaMetric FormaMetric radius; FormaMetric </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-padding_x"
  },
  {
    "title": "FormaMetric padding_y;",
    "text": "FormaMetric FormaMetric radius; FormaMetric FormaTextAlign alignment; FormaTextAlign</co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-padding_y"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaTextAlign alignment; FormaTextAlign FormaTextVerticalAlign vertical_alignment; <a href=\"api-types.html#t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-radius"
  },
  {
    "title": "FormaTextAlign alignment;",
    "text": "FormaTextAlign FormaTextVerticalAlign vertical_alignment; FormaTextVerticalAlign FormaTextOverflow overflow; <a",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-alignment"
  },
  {
    "title": "FormaTextVerticalAlign vertical_alignment;",
    "text": "FormaTextVerticalAlign FormaTextOverflow overflow; FormaTextOverflow FormaEffects effects; <a href=\"api-types.html#t-Fo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-vertical_alignment"
  },
  {
    "title": "FormaTextOverflow overflow;",
    "text": "FormaTextOverflow FormaEffects effects; FormaEffects const char *name; const char * </tr",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-overflow"
  },
  {
    "title": "FormaEffects effects;",
    "text": "FormaEffects const char *name; const char * FormaButtonConfig text копируется; размеры AUTO. Семь цветов задают normal/hover/active фон и текст плюс border.",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-effects"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaButtonConfig text копируется; размеры AUTO. Семь цветов задают normal/hover/active фон и текст плюс border. border_width , padding и radius конечны ≥ 0; default реализации: border 1, padding 2×2, radius 0. Выравнивание CENTER, overflow CLIP, disabled",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaLabelConfig-name"
  },
  {
    "title": "const char *text;",
    "text": "const char * FormaSize width; FormaSize FormaSize height; FormaSize <code id=\"cf-For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-text"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMetric<",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaColor background; FormaColor</co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaColor background; FormaColor FormaColor hover_background; Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-max_height"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaColor hover_background; FormaColor FormaColor active_background; <a href=\"api-types.html#t-FormaColor\"",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-background"
  },
  {
    "title": "FormaColor hover_background;",
    "text": "FormaColor FormaColor active_background; FormaColor FormaColor text_color; Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-hover_background"
  },
  {
    "title": "FormaColor active_background;",
    "text": "FormaColor FormaColor text_color; FormaColor FormaColor hover_text_color; FormaCo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-active_background"
  },
  {
    "title": "FormaColor text_color;",
    "text": "FormaColor FormaColor hover_text_color; FormaColor FormaColor active_text_color; <a href=\"api-types.html#t-FormaColor\"",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-text_color"
  },
  {
    "title": "FormaColor hover_text_color;",
    "text": "FormaColor FormaColor active_text_color; FormaColor FormaColor border_color; F",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-hover_text_color"
  },
  {
    "title": "FormaColor active_text_color;",
    "text": "FormaColor FormaColor border_color; FormaColor FormaMetric border_width; FormaMetr",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-active_text_color"
  },
  {
    "title": "FormaColor border_color;",
    "text": "FormaColor FormaMetric border_width; FormaMetric FormaMetric padding_x; FormaMetric<",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-border_color"
  },
  {
    "title": "FormaMetric border_width;",
    "text": "FormaMetric FormaMetric padding_x; FormaMetric FormaMetric padding_y; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-border_width"
  },
  {
    "title": "FormaMetric padding_x;",
    "text": "FormaMetric FormaMetric padding_y; FormaMetric FormaMetric radius; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-padding_x"
  },
  {
    "title": "FormaMetric padding_y;",
    "text": "FormaMetric FormaMetric radius; FormaMetric FormaButtonAlign alignment; FormaButtonA",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-padding_y"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaButtonAlign alignment; FormaButtonAlign FormaTextOverflow overflow; <a href=\"api-types.html#t-FormaTextOverflo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-radius"
  },
  {
    "title": "FormaButtonAlign alignment;",
    "text": "FormaButtonAlign FormaTextOverflow overflow; FormaTextOverflow FormaBool disabled; <c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-alignment"
  },
  {
    "title": "FormaTextOverflow overflow;",
    "text": "FormaTextOverflow FormaBool disabled; FormaBool FormaEffects effects; FormaEffects</",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-overflow"
  },
  {
    "title": "FormaBool disabled;",
    "text": "FormaBool FormaEffects effects; FormaEffects FormaButtonClickFn on_click; FormaButtonCli",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-disabled"
  },
  {
    "title": "FormaEffects effects;",
    "text": "FormaEffects FormaButtonClickFn on_click; FormaButtonClickFn void *userdata; void *",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-effects"
  },
  {
    "title": "FormaButtonClickFn on_click;",
    "text": "FormaButtonClickFn void *userdata; void * const char *name; const char * </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-on_click"
  },
  {
    "title": "void *userdata;",
    "text": "void * const char *name; const char * FormaInputConfig text / placeholder копируются; NULL при set сохраняет. Размеры AUTO. Цвета покрывают фон",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-userdata"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaInputConfig text / placeholder копируются; NULL при set сохраняет. Размеры AUTO. Цвета покрывают фон normal/hover/focus, текст, placeholder, border, cursor, selection и selected text. Метрики ≥ 0; значения по умолчанию: border 1, padding 10×4, cursor 2,",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaButtonConfig-name"
  },
  {
    "title": "const char *text;",
    "text": "const char * const char *placeholder; const char * FormaSize width; FormaSize <code id=\"cf-For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-text"
  },
  {
    "title": "const char *placeholder;",
    "text": "const char * FormaSize width; FormaSize FormaSize height; FormaSize <code id=\"cf-Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-placeholder"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric <t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaColor background; FormaColor</code",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaColor background; FormaColor FormaColor hover_background; FormaCo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-max_height"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaColor hover_background; FormaColor FormaColor focus_background; <co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-background"
  },
  {
    "title": "FormaColor hover_background;",
    "text": "FormaColor FormaColor focus_background; FormaColor FormaColor text_color; FormaColo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-hover_background"
  },
  {
    "title": "FormaColor focus_background;",
    "text": "FormaColor FormaColor text_color; FormaColor FormaColor placeholder_color; FormaCo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-focus_background"
  },
  {
    "title": "FormaColor text_color;",
    "text": "FormaColor FormaColor placeholder_color; FormaColor FormaColor border_color; For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-text_color"
  },
  {
    "title": "FormaColor placeholder_color;",
    "text": "FormaColor FormaColor border_color; FormaColor FormaColor cursor_color; FormaColor</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-placeholder_color"
  },
  {
    "title": "FormaColor border_color;",
    "text": "FormaColor FormaColor cursor_color; FormaColor FormaColor selection_color; FormaCo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-border_color"
  },
  {
    "title": "FormaColor cursor_color;",
    "text": "FormaColor FormaColor selection_color; FormaColor FormaColor selected_text_color; <a href=\"api-types.html#t-FormaColor\"",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-cursor_color"
  },
  {
    "title": "FormaColor selection_color;",
    "text": "FormaColor FormaColor selected_text_color; FormaColor FormaMetric border_width; <co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-selection_color"
  },
  {
    "title": "FormaColor selected_text_color;",
    "text": "FormaColor FormaMetric border_width; FormaMetric FormaMetric padding_x; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-selected_text_color"
  },
  {
    "title": "FormaMetric border_width;",
    "text": "FormaMetric FormaMetric padding_x; FormaMetric FormaMetric padding_y; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-border_width"
  },
  {
    "title": "FormaMetric padding_x;",
    "text": "FormaMetric FormaMetric padding_y; FormaMetric FormaMetric cursor_width; FormaMetric<",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-padding_x"
  },
  {
    "title": "FormaMetric padding_y;",
    "text": "FormaMetric FormaMetric cursor_width; FormaMetric FormaInputCaret caret; FormaInputCa",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-padding_y"
  },
  {
    "title": "FormaMetric cursor_width;",
    "text": "FormaMetric FormaInputCaret caret; FormaInputCaret FormaMetric radius; FormaMetric </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-cursor_width"
  },
  {
    "title": "FormaInputCaret caret;",
    "text": "FormaInputCaret FormaMetric radius; FormaMetric size_t max_length; size_t <code id=\"cf-FormaInputConf",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-caret"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric size_t max_length; size_t FormaBool read_only; FormaBool <code id=\"cf-FormaInputConfig-selec",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-radius"
  },
  {
    "title": "size_t max_length;",
    "text": "size_t FormaBool read_only; FormaBool FormaBool select_all_on_focus; FormaBool <code id=\"cf-Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-max_length"
  },
  {
    "title": "FormaBool read_only;",
    "text": "FormaBool FormaBool select_all_on_focus; FormaBool FormaBool multiline; FormaBool</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-read_only"
  },
  {
    "title": "FormaBool select_all_on_focus;",
    "text": "FormaBool FormaBool multiline; FormaBool FormaInputFilter filter; FormaInputFilter <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-select_all_on_focus"
  },
  {
    "title": "FormaBool multiline;",
    "text": "FormaBool FormaInputFilter filter; FormaInputFilter FormaInputChangeFn on_change; Form",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-multiline"
  },
  {
    "title": "FormaInputFilter filter;",
    "text": "FormaInputFilter FormaInputChangeFn on_change; FormaInputChangeFn FormaInputSubmitFn on_submit; <a href=\"api-types.html#types-",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-filter"
  },
  {
    "title": "FormaInputChangeFn on_change;",
    "text": "FormaInputChangeFn FormaInputSubmitFn on_submit; FormaInputSubmitFn void *userdata; <code",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-on_change"
  },
  {
    "title": "FormaInputSubmitFn on_submit;",
    "text": "FormaInputSubmitFn void *userdata; void * const char *name; const char * </ta",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-on_submit"
  },
  {
    "title": "void *userdata;",
    "text": "void * const char *name; const char * FormaSliderConfig min , max , value , step — конечные; default 0, 1, 0, 0.01. Тре",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-userdata"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaSliderConfig min , max , value , step — конечные; default 0, 1, 0, 0.01. Требуются min < max, step > 0, value затем ограничивается диапазоном. Размеры AUTO; track/radius/thumb border ≥ 0, thumb width/height строго > 0.",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaInputConfig-name"
  },
  {
    "title": "FormaFloat min;",
    "text": "FormaFloat FormaFloat max; FormaFloat FormaFloat value; FormaFloat <cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-min"
  },
  {
    "title": "FormaFloat max;",
    "text": "FormaFloat FormaFloat value; FormaFloat FormaFloat step; FormaFloat <c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-max"
  },
  {
    "title": "FormaFloat value;",
    "text": "FormaFloat FormaFloat step; FormaFloat FormaSize width; FormaSize <code",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-value"
  },
  {
    "title": "FormaFloat step;",
    "text": "FormaFloat FormaSize width; FormaSize FormaSize height; FormaSize <cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-step"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMetric<",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaColor background; FormaColor</co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaColor background; FormaColor FormaColor hover_background; Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-max_height"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaColor hover_background; FormaColor FormaColor active_background; <a href=\"api-types.html#t-FormaColor\"",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-background"
  },
  {
    "title": "FormaColor hover_background;",
    "text": "FormaColor FormaColor active_background; FormaColor FormaColor fill_color; Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-hover_background"
  },
  {
    "title": "FormaColor active_background;",
    "text": "FormaColor FormaColor fill_color; FormaColor FormaColor fill_hover_color; FormaCo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-active_background"
  },
  {
    "title": "FormaColor fill_color;",
    "text": "FormaColor FormaColor fill_hover_color; FormaColor FormaColor fill_active_color; <a href=\"api-types.html#t-FormaColor\"",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-fill_color"
  },
  {
    "title": "FormaColor fill_hover_color;",
    "text": "FormaColor FormaColor fill_active_color; FormaColor FormaColor thumb_color; For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-fill_hover_color"
  },
  {
    "title": "FormaColor fill_active_color;",
    "text": "FormaColor FormaColor thumb_color; FormaColor FormaColor thumb_hover_color; For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-fill_active_color"
  },
  {
    "title": "FormaColor thumb_color;",
    "text": "FormaColor FormaColor thumb_hover_color; FormaColor FormaColor thumb_active_color; <a href=\"api-types.html#t-FormaCo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-thumb_color"
  },
  {
    "title": "FormaColor thumb_hover_color;",
    "text": "FormaColor FormaColor thumb_active_color; FormaColor FormaColor thumb_border_color; <a href=\"api-types.html#t-Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-thumb_hover_color"
  },
  {
    "title": "FormaColor thumb_active_color;",
    "text": "FormaColor FormaColor thumb_border_color; FormaColor FormaMetric track_height; <co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-thumb_active_color"
  },
  {
    "title": "FormaColor thumb_border_color;",
    "text": "FormaColor FormaMetric track_height; FormaMetric FormaMetric radius; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-thumb_border_color"
  },
  {
    "title": "FormaMetric track_height;",
    "text": "FormaMetric FormaMetric radius; FormaMetric FormaMetric thumb_width; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-track_height"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaMetric thumb_width; FormaMetric FormaMetric thumb_height; FormaM",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-radius"
  },
  {
    "title": "FormaMetric thumb_width;",
    "text": "FormaMetric FormaMetric thumb_height; FormaMetric FormaMetric thumb_radius; Form",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-thumb_width"
  },
  {
    "title": "FormaMetric thumb_height;",
    "text": "FormaMetric FormaMetric thumb_radius; FormaMetric FormaMetric thumb_border_width; <a href=\"api-types.html#t-FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-thumb_height"
  },
  {
    "title": "FormaMetric thumb_radius;",
    "text": "FormaMetric FormaMetric thumb_border_width; FormaMetric FormaBool disabled; Form",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-thumb_radius"
  },
  {
    "title": "FormaMetric thumb_border_width;",
    "text": "FormaMetric FormaBool disabled; FormaBool FormaSliderChangeFn on_change; FormaSliderCha",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-thumb_border_width"
  },
  {
    "title": "FormaBool disabled;",
    "text": "FormaBool FormaSliderChangeFn on_change; FormaSliderChangeFn void *userdata; void *</",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-disabled"
  },
  {
    "title": "FormaSliderChangeFn on_change;",
    "text": "FormaSliderChangeFn void *userdata; void * const char *name; const char * <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-on_change"
  },
  {
    "title": "void *userdata;",
    "text": "void * const char *name; const char * FormaSeparatorConfig Размеры AUTO; color default RGBA(255,255,255,24); thickness 1, dash_length 6, gap_length 4.",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-userdata"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaSeparatorConfig Размеры AUTO; color default RGBA(255,255,255,24); thickness 1, dash_length 6, gap_length 4. Метрики конечны, thickness/gap ≥ 0, dash_length > 0. Style SOLID(default), DASHED или DOTTED; orientation HORIZONTAL(default) или VERTICAL. <table",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSliderConfig-name"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric </td",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMet",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaM",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaColor color; FormaColor <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaColor color; FormaColor FormaMetric thickness; FormaMetric </a",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-max_height"
  },
  {
    "title": "FormaColor color;",
    "text": "FormaColor FormaMetric thickness; FormaMetric FormaMetric dash_length; FormaMet",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-color"
  },
  {
    "title": "FormaMetric thickness;",
    "text": "FormaMetric FormaMetric dash_length; FormaMetric FormaMetric gap_length; Form",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-thickness"
  },
  {
    "title": "FormaMetric dash_length;",
    "text": "FormaMetric FormaMetric gap_length; FormaMetric FormaSeparatorStyle style;",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-dash_length"
  },
  {
    "title": "FormaMetric gap_length;",
    "text": "FormaMetric FormaSeparatorStyle style; FormaSeparatorStyle FormaSeparatorOrientation orientation; <a href=\"api-types.ht",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-gap_length"
  },
  {
    "title": "FormaSeparatorStyle style;",
    "text": "FormaSeparatorStyle FormaSeparatorOrientation orientation; FormaSeparatorOrientation const char *name; <a",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-style"
  },
  {
    "title": "FormaSeparatorOrientation orientation;",
    "text": "FormaSeparatorOrientation const char *name; const char * FormaCheckboxConfig checked/disabled false, размеры AUTO. Цвета: normal/hover/active, checked",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-orientation"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaCheckboxConfig checked/disabled false, размеры AUTO. Цвета: normal/hover/active, checked track и mark. indicator_size , mark_inset , radius — конечные ≥ 0; при indicator_size = 0 индикатор не рисуется, а mark_inset</co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSeparatorConfig-name"
  },
  {
    "title": "FormaBool checked;",
    "text": "FormaBool FormaSize width; FormaSize FormaSize height; FormaSize <c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-checked"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetri",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMet",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaColor background; FormaColor",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaColor background; FormaColor FormaColor hover_background; F",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-max_height"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaColor hover_background; FormaColor FormaColor active_background; <a href=\"api-types.html#t-FormaCo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-background"
  },
  {
    "title": "FormaColor hover_background;",
    "text": "FormaColor FormaColor active_background; FormaColor FormaColor checked_background; <a href=\"api-types.html#t-For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-hover_background"
  },
  {
    "title": "FormaColor active_background;",
    "text": "FormaColor FormaColor checked_background; FormaColor FormaColor mark_color; <code",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-active_background"
  },
  {
    "title": "FormaColor checked_background;",
    "text": "FormaColor FormaColor mark_color; FormaColor FormaMetric indicator_size; Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-checked_background"
  },
  {
    "title": "FormaColor mark_color;",
    "text": "FormaColor FormaMetric indicator_size; FormaMetric FormaMetric mark_inset; Fo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-mark_color"
  },
  {
    "title": "FormaMetric indicator_size;",
    "text": "FormaMetric FormaMetric mark_inset; FormaMetric FormaMetric radius; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-indicator_size"
  },
  {
    "title": "FormaMetric mark_inset;",
    "text": "FormaMetric FormaMetric radius; FormaMetric FormaBool disabled; FormaBool </td",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-mark_inset"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaBool disabled; FormaBool FormaCheckboxChangeFn on_change; FormaChe",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-radius"
  },
  {
    "title": "FormaBool disabled;",
    "text": "FormaBool FormaCheckboxChangeFn on_change; FormaCheckboxChangeFn void *userdata;",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-disabled"
  },
  {
    "title": "FormaCheckboxChangeFn on_change;",
    "text": "FormaCheckboxChangeFn void *userdata; void * const char *name; const char * </t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-on_change"
  },
  {
    "title": "void *userdata;",
    "text": "void * const char *name; const char * FormaSwitchConfig checked/disabled false, размеры AUTO (если размеры не заданы, виджет занимает 42×22 логических пикселя). Цвет",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-userdata"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaSwitchConfig checked/disabled false, размеры AUTO (если размеры не заданы, виджет занимает 42×22 логических пикселя). Цвета: normal/hover/active, checked track и thumb. radius / thumb_padding — конечные ≥ 0, default 11 и 3; отрицательное значение откло",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaCheckboxConfig-name"
  },
  {
    "title": "FormaBool checked;",
    "text": "FormaBool FormaSize width; FormaSize FormaSize height; FormaSize <code",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-checked"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMetric<",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaColor background; FormaColor</co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaColor background; FormaColor FormaColor hover_background; Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-max_height"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaColor hover_background; FormaColor FormaColor active_background; <a href=\"api-types.html#t-FormaColor\"",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-background"
  },
  {
    "title": "FormaColor hover_background;",
    "text": "FormaColor FormaColor active_background; FormaColor FormaColor checked_background; <a href=\"api-types.html#t-FormaCo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-hover_background"
  },
  {
    "title": "FormaColor active_background;",
    "text": "FormaColor FormaColor checked_background; FormaColor FormaColor thumb_color; F",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-active_background"
  },
  {
    "title": "FormaColor checked_background;",
    "text": "FormaColor FormaColor thumb_color; FormaColor FormaMetric radius; FormaMetric <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-checked_background"
  },
  {
    "title": "FormaColor thumb_color;",
    "text": "FormaColor FormaMetric radius; FormaMetric FormaMetric thumb_padding; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-thumb_color"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaMetric thumb_padding; FormaMetric FormaBool disabled; FormaBool</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-radius"
  },
  {
    "title": "FormaMetric thumb_padding;",
    "text": "FormaMetric FormaBool disabled; FormaBool FormaSwitchChangeFn on_change; FormaSwitchCha",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-thumb_padding"
  },
  {
    "title": "FormaBool disabled;",
    "text": "FormaBool FormaSwitchChangeFn on_change; FormaSwitchChangeFn void *userdata; void *</",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-disabled"
  },
  {
    "title": "FormaSwitchChangeFn on_change;",
    "text": "FormaSwitchChangeFn void *userdata; void * const char *name; const char * <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-on_change"
  },
  {
    "title": "void *userdata;",
    "text": "void * const char *name; const char * FormaProgressConfig min/max/value default 0/1/0; значения конечны, min < max, value ограничивается диапазоном ( forma_p",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-userdata"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaProgressConfig min/max/value default 0/1/0; значения конечны, min < max, value ограничивается диапазоном ( forma_progress.c:96 ). Размеры AUTO. Если цвета не заданы, фон — RGB(48,48,48), заполнение — RGB(80,100,220) ( forma_primitives.h:21-22 ). <co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSwitchConfig-name"
  },
  {
    "title": "FormaFloat min;",
    "text": "FormaFloat FormaFloat max; FormaFloat FormaFloat value; FormaFloat",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-min"
  },
  {
    "title": "FormaFloat max;",
    "text": "FormaFloat FormaFloat value; FormaFloat FormaSize width; FormaSize <td",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-max"
  },
  {
    "title": "FormaFloat value;",
    "text": "FormaFloat FormaSize width; FormaSize FormaSize height; FormaSize",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-value"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetri",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMet",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaColor background; FormaColor",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaColor background; FormaColor FormaColor fill_color; FormaColor</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-max_height"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaColor fill_color; FormaColor FormaMetric track_height; FormaMetr",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-background"
  },
  {
    "title": "FormaColor fill_color;",
    "text": "FormaColor FormaMetric track_height; FormaMetric FormaMetric radius; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-fill_color"
  },
  {
    "title": "FormaMetric track_height;",
    "text": "FormaMetric FormaMetric radius; FormaMetric const char *name; const char * </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-track_height"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric const char *name; const char * FormaSpinnerConfig values и строки копируются; wrapper требует согласованную пару items/count. selected<",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-radius"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaSpinnerConfig values и строки копируются; wrapper требует согласованную пару items/count. selected — допустимый индекс либо forma_spinner_no_selection() ; замена values сбрасывает выбор. placeholder копируется. Размеры AUTO.",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaProgressConfig-name"
  },
  {
    "title": "FormaSpinnerValues values;",
    "text": "FormaSpinnerValues FormaSpinnerSelection selected; FormaSpinnerSelection const char *placeholder; <a href=\"#com",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-values"
  },
  {
    "title": "FormaSpinnerSelection selected;",
    "text": "FormaSpinnerSelection const char *placeholder; const char * FormaSize width; FormaSize",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-selected"
  },
  {
    "title": "const char *placeholder;",
    "text": "const char * FormaSize width; FormaSize FormaSize height; FormaSize <code id=\"cf-F",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-placeholder"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric </t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetric<",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMetri",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaColor background; FormaColor</",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaColor background; FormaColor FormaColor hover_background; For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-max_height"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaColor hover_background; FormaColor FormaColor active_background; <a href=\"api-types.html#t-FormaColo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-background"
  },
  {
    "title": "FormaColor hover_background;",
    "text": "FormaColor FormaColor active_background; FormaColor FormaColor open_background; <a href=\"api-types.html#t-FormaColor\"",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-hover_background"
  },
  {
    "title": "FormaColor active_background;",
    "text": "FormaColor FormaColor open_background; FormaColor FormaColor text_color; FormaCo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-active_background"
  },
  {
    "title": "FormaColor open_background;",
    "text": "FormaColor FormaColor text_color; FormaColor FormaColor placeholder_color; For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-open_background"
  },
  {
    "title": "FormaColor text_color;",
    "text": "FormaColor FormaColor placeholder_color; FormaColor FormaColor border_color; <code",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-text_color"
  },
  {
    "title": "FormaColor placeholder_color;",
    "text": "FormaColor FormaColor border_color; FormaColor FormaMetric border_width; FormaMe",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-placeholder_color"
  },
  {
    "title": "FormaColor border_color;",
    "text": "FormaColor FormaMetric border_width; FormaMetric FormaMetric padding_x; FormaMetri",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-border_color"
  },
  {
    "title": "FormaMetric border_width;",
    "text": "FormaMetric FormaMetric padding_x; FormaMetric FormaMetric padding_y; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-border_width"
  },
  {
    "title": "FormaMetric padding_x;",
    "text": "FormaMetric FormaMetric padding_y; FormaMetric FormaMetric radius; FormaMetric </",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-padding_x"
  },
  {
    "title": "FormaMetric padding_y;",
    "text": "FormaMetric FormaMetric radius; FormaMetric FormaSpinnerAlign alignment; FormaSpi",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-padding_y"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaSpinnerAlign alignment; FormaSpinnerAlign FormaBool disabled; Fo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-radius"
  },
  {
    "title": "FormaSpinnerAlign alignment;",
    "text": "FormaSpinnerAlign FormaBool disabled; FormaBool FormaColor indicator_color;",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-alignment"
  },
  {
    "title": "FormaBool disabled;",
    "text": "FormaBool FormaColor indicator_color; FormaColor FormaMetric indicator_size; <code",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-disabled"
  },
  {
    "title": "FormaColor indicator_color;",
    "text": "FormaColor FormaMetric indicator_size; FormaMetric FormaMetric indicator_spacing; <a href=\"api-types.html#t-FormaMetr",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-indicator_color"
  },
  {
    "title": "FormaMetric indicator_size;",
    "text": "FormaMetric FormaMetric indicator_spacing; FormaMetric FormaColor popup_background; <a href=\"api-types.html#t-Form",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-indicator_size"
  },
  {
    "title": "FormaMetric indicator_spacing;",
    "text": "FormaMetric FormaColor popup_background; FormaColor FormaColor popup_border_color; <a href=\"api-types.html#t-Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-indicator_spacing"
  },
  {
    "title": "FormaColor popup_background;",
    "text": "FormaColor FormaColor popup_border_color; FormaColor FormaMetric popup_border_width; <a href=\"api-types.html#t-Fo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-popup_background"
  },
  {
    "title": "FormaColor popup_border_color;",
    "text": "FormaColor FormaMetric popup_border_width; FormaMetric FormaMetric popup_padding; <a href=\"api-types.html#t-FormaMetr",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-popup_border_color"
  },
  {
    "title": "FormaMetric popup_border_width;",
    "text": "FormaMetric FormaMetric popup_padding; FormaMetric FormaMetric popup_offset;",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-popup_border_width"
  },
  {
    "title": "FormaMetric popup_padding;",
    "text": "FormaMetric FormaMetric popup_offset; FormaMetric FormaMetric popup_radius; Fo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-popup_padding"
  },
  {
    "title": "FormaMetric popup_offset;",
    "text": "FormaMetric FormaMetric popup_radius; FormaMetric FormaColor item_background; <cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-popup_offset"
  },
  {
    "title": "FormaMetric popup_radius;",
    "text": "FormaMetric FormaColor item_background; FormaColor FormaColor item_hover_background; <a href=\"api-types.html#t-F",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-popup_radius"
  },
  {
    "title": "FormaColor item_background;",
    "text": "FormaColor FormaColor item_hover_background; FormaColor FormaColor item_active_background; <a href=\"api-ty",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-item_background"
  },
  {
    "title": "FormaColor item_hover_background;",
    "text": "FormaColor FormaColor item_active_background; FormaColor FormaColor selected_item_background; <a href=\"",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-item_hover_background"
  },
  {
    "title": "FormaColor item_active_background;",
    "text": "FormaColor FormaColor selected_item_background; FormaColor FormaColor item_text_color; <a href=\"api-types.html",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-item_active_background"
  },
  {
    "title": "FormaColor selected_item_background;",
    "text": "FormaColor FormaColor item_text_color; FormaColor FormaColor item_hover_text_color; <a href=\"api-types.html#t-For",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-selected_item_background"
  },
  {
    "title": "FormaColor item_text_color;",
    "text": "FormaColor FormaColor item_hover_text_color; FormaColor FormaColor selected_item_text_color; <a href=\"ap",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-item_text_color"
  },
  {
    "title": "FormaColor item_hover_text_color;",
    "text": "FormaColor FormaColor selected_item_text_color; FormaColor FormaMetric item_height; <a href=\"api-types.html#t-Form",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-item_hover_text_color"
  },
  {
    "title": "FormaColor selected_item_text_color;",
    "text": "FormaColor FormaMetric item_height; FormaMetric FormaMetric item_padding_x; Fo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-selected_item_text_color"
  },
  {
    "title": "FormaMetric item_height;",
    "text": "FormaMetric FormaMetric item_padding_x; FormaMetric FormaMetric item_spacing; <cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-item_height"
  },
  {
    "title": "FormaMetric item_padding_x;",
    "text": "FormaMetric FormaMetric item_spacing; FormaMetric FormaMetric item_radius; Form",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-item_padding_x"
  },
  {
    "title": "FormaMetric item_spacing;",
    "text": "FormaMetric FormaMetric item_radius; FormaMetric size_t max_visible_items; size_t <code i",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-item_spacing"
  },
  {
    "title": "FormaMetric item_radius;",
    "text": "FormaMetric size_t max_visible_items; size_t FormaSpinnerSelectFn on_select; FormaSpinnerSelectFn </tr",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-item_radius"
  },
  {
    "title": "size_t max_visible_items;",
    "text": "size_t FormaSpinnerSelectFn on_select; FormaSpinnerSelectFn void *userdata; void * <code id=\"cf-",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-max_visible_items"
  },
  {
    "title": "FormaSpinnerSelectFn on_select;",
    "text": "FormaSpinnerSelectFn void *userdata; void * const char *name; const char * </tbod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-on_select"
  },
  {
    "title": "void *userdata;",
    "text": "void * const char *name; const char * FormaImageConfig source должен принадлежать тому же окну; NULL при set сохраняет, очистка — forma_image_clear_",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-userdata"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaImageConfig source должен принадлежать тому же окну; NULL при set сохраняет, очистка — forma_image_clear_source . Размеры AUTO. Fit CONTAIN(default), FILL, COVER, NONE, SCALE_DOWN; horizontal CENTER, vertical MIDDLE. region задаётся",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaSpinnerConfig-name"
  },
  {
    "title": "FormaImage *source;",
    "text": "FormaImage * FormaSize width; FormaSize FormaSize height; FormaSize <cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-source"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric <t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMetric</c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaImageFit fit; FormaImageFit",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaImageFit fit; FormaImageFit FormaImageHorizontalAlign horizontal_alignment; <a href=\"api-types.html#t-FormaIm",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-max_height"
  },
  {
    "title": "FormaImageFit fit;",
    "text": "FormaImageFit FormaImageHorizontalAlign horizontal_alignment; FormaImageHorizontalAlign FormaImageVerticalAlign",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-fit"
  },
  {
    "title": "FormaImageHorizontalAlign horizontal_alignment;",
    "text": "FormaImageHorizontalAlign FormaImageVerticalAlign vertical_alignment; FormaImageVerticalAlign FormaImageRegion regio",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-horizontal_alignment"
  },
  {
    "title": "FormaImageVerticalAlign vertical_alignment;",
    "text": "FormaImageVerticalAlign FormaImageRegion region; FormaImageRegion FormaColor tint; <co",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-vertical_alignment"
  },
  {
    "title": "FormaImageRegion region;",
    "text": "FormaImageRegion FormaColor tint; FormaColor const char *name; const char * </tab",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-region"
  },
  {
    "title": "FormaColor tint;",
    "text": "FormaColor const char *name; const char * FormaPopupConfig Popup, Context Menu и Dialog — один компонент: modal включает Dialog-режим, fullscreen-щит перехваты",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-tint"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaPopupConfig Popup, Context Menu и Dialog — один компонент: modal включает Dialog-режим, fullscreen-щит перехватывает весь указатель (click/hover/wheel) и клавиатурный обход вне панели, Tab-порядок ограничен содержимым. close_on_outside_click закрывает",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaImageConfig-name"
  },
  {
    "title": "bool forma_reserved;",
    "text": "bool bool modal; bool bool close_on_outside_click; bool <code id=\"cf-FormaPopupConfig-close_on_e",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaPopupConfig-forma_reserved"
  },
  {
    "title": "bool modal;",
    "text": "bool bool close_on_outside_click; bool bool close_on_escape; bool <code id=\"cf-FormaPo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaPopupConfig-modal"
  },
  {
    "title": "bool close_on_outside_click;",
    "text": "bool bool close_on_escape; bool FormaColor background; FormaColor <code id=\"cf-Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaPopupConfig-close_on_outside_click"
  },
  {
    "title": "bool close_on_escape;",
    "text": "bool FormaColor background; FormaColor FormaMetric radius; FormaMetric </table",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaPopupConfig-close_on_escape"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaMetric radius; FormaMetric FormaRecyclerConfig RecyclerView — виртуализированный список, обычный widget в Box/FloatLayout; записи описыв",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaPopupConfig-background"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaRecyclerConfig RecyclerView — виртуализированный список, обычный widget в Box/FloatLayout; записи описываются высотой и шаблоном, физически существуют только экземпляры видимой области (+ overscan ). name — имя widget'а. Размеры AUTO;",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaPopupConfig-radius"
  },
  {
    "title": "const char *name;",
    "text": "const char * FormaSize width; FormaSize FormaSize height; FormaSize <code id=\"cf",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-name"
  },
  {
    "title": "FormaSize width;",
    "text": "FormaSize FormaSize height; FormaSize FormaMetric min_width; FormaMetric <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-width"
  },
  {
    "title": "FormaSize height;",
    "text": "FormaSize FormaMetric min_width; FormaMetric FormaMetric max_width; FormaMetric</cod",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-height"
  },
  {
    "title": "FormaMetric min_width;",
    "text": "FormaMetric FormaMetric max_width; FormaMetric FormaMetric min_height; FormaMetri",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-min_width"
  },
  {
    "title": "FormaMetric max_width;",
    "text": "FormaMetric FormaMetric min_height; FormaMetric FormaMetric max_height; FormaMet",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-max_width"
  },
  {
    "title": "FormaMetric min_height;",
    "text": "FormaMetric FormaMetric max_height; FormaMetric FormaMetric default_item_height; <a href=\"api-types.html#t-FormaMetr",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-min_height"
  },
  {
    "title": "FormaMetric max_height;",
    "text": "FormaMetric FormaMetric default_item_height; FormaMetric FormaRecyclerHeightFn height_fn; <a href=\"api-types.html#typ",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-max_height"
  },
  {
    "title": "FormaMetric default_item_height;",
    "text": "FormaMetric FormaRecyclerHeightFn height_fn; FormaRecyclerHeightFn void *height_userdata; <a href=\"api-types.html#types",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-default_item_height"
  },
  {
    "title": "FormaRecyclerHeightFn height_fn;",
    "text": "FormaRecyclerHeightFn void *height_userdata; void * FormaRecyclerTemplateFn template_fn; <a href=\"api-types.html#ty",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-height_fn"
  },
  {
    "title": "void *height_userdata;",
    "text": "void * FormaRecyclerTemplateFn template_fn; FormaRecyclerTemplateFn void *template_userdata; <a href=\"api-types.h",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-height_userdata"
  },
  {
    "title": "FormaRecyclerTemplateFn template_fn;",
    "text": "FormaRecyclerTemplateFn void *template_userdata; void * uint32_t max_instances; uint32_t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-template_fn"
  },
  {
    "title": "void *template_userdata;",
    "text": "void * uint32_t max_instances; uint32_t FormaMetric overscan; FormaMetric <code id=\"cf-Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-template_userdata"
  },
  {
    "title": "uint32_t max_instances;",
    "text": "uint32_t FormaMetric overscan; FormaMetric FormaColor background; FormaColor <code id=\"cf-FormaRec",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-max_instances"
  },
  {
    "title": "FormaMetric overscan;",
    "text": "FormaMetric FormaColor background; FormaColor FormaMetric radius; FormaMetric <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-overscan"
  },
  {
    "title": "FormaColor background;",
    "text": "FormaColor FormaMetric radius; FormaMetric FormaTrayConfig Конфигурация forma_window_tray_create :",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-background"
  },
  {
    "title": "FormaMetric radius;",
    "text": "FormaMetric FormaTrayConfig Конфигурация forma_window_tray_create : иконка в области уведомлений и плоское меню пунктов (подменю — расширение на будущее). icon_path — PNG/иное растровое изображение, декодируется st",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaRecyclerConfig-radius"
  },
  {
    "title": "bool forma_reserved;",
    "text": "bool const char *icon_path; const char * const char *tooltip; const char * <code id=\"cf-FormaTrayConfig-entri",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayConfig-forma_reserved"
  },
  {
    "title": "const char *icon_path;",
    "text": "const char * const char *tooltip; const char * const FormaTrayEntryConfig *entries; FormaTrayEntryConfig <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayConfig-icon_path"
  },
  {
    "title": "const char *tooltip;",
    "text": "const char * const FormaTrayEntryConfig *entries; FormaTrayEntryConfig size_t entry_count; size_t <h3 id=\"tray-entry-conf",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayConfig-tooltip"
  },
  {
    "title": "const FormaTrayEntryConfig *entries;",
    "text": "FormaTrayEntryConfig size_t entry_count; size_t FormaTrayEntryConfig Пункт меню tray ( структура ). type — <a href=\"api-types.html#t-Fo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayConfig-entries"
  },
  {
    "title": "size_t entry_count;",
    "text": "size_t FormaTrayEntryConfig Пункт меню tray ( структура ). type — FormaTrayEntryType : BUTTON (default), CHECKBOX, SEPARATOR. Для BUTTON/CHECKBOX label обязателен (непустая строка), иначе <a hr",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayConfig-entry_count"
  },
  {
    "title": "FormaTrayEntryType type;",
    "text": "FormaTrayEntryType const char *label; const char * bool checked; bool <code id=\"c",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayEntryConfig-type"
  },
  {
    "title": "const char *label;",
    "text": "const char * bool checked; bool bool disabled; bool Form",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayEntryConfig-label"
  },
  {
    "title": "bool checked;",
    "text": "bool bool disabled; bool FormaTrayEntryCallbackFn callback; FormaTrayEntryCallbackFn </td",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayEntryConfig-checked"
  },
  {
    "title": "bool disabled;",
    "text": "bool FormaTrayEntryCallbackFn callback; FormaTrayEntryCallbackFn void *userdata; void * <",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayEntryConfig-disabled"
  },
  {
    "title": "FormaTrayEntryCallbackFn callback;",
    "text": "FormaTrayEntryCallbackFn void *userdata; void * FormaFileDialogConfig Конфигурация forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayEntryConfig-callback"
  },
  {
    "title": "void *userdata;",
    "text": "void * FormaFileDialogConfig Конфигурация forma_window_show_file_dialog (async-нативный диалог). kind — FormaFileDialogKind : OPEN (default), SAVE, OPEN_FOLDER (фильт",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaTrayEntryConfig-userdata"
  },
  {
    "title": "FormaFileDialogKind kind;",
    "text": "FormaFileDialogKind const char *title; const char * const char *accept; const char * <t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-kind"
  },
  {
    "title": "const char *title;",
    "text": "const char * const char *accept; const char * const char *cancel; const char * <code id=\"cf-FormaFile",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-title"
  },
  {
    "title": "const char *accept;",
    "text": "const char * const char *cancel; const char * const char *location; const char * <code id=\"cf-Forma",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-accept"
  },
  {
    "title": "const char *cancel;",
    "text": "const char * const char *location; const char * const FormaFileDialogFilter *filters; FormaFileDialog",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-cancel"
  },
  {
    "title": "const char *location;",
    "text": "const char * const FormaFileDialogFilter *filters; FormaFileDialogFilter size_t filter_count; size_t",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-location"
  },
  {
    "title": "const FormaFileDialogFilter *filters;",
    "text": "FormaFileDialogFilter size_t filter_count; size_t bool many; bool <code id=\"cf-FormaFileDialogConfig",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-filters"
  },
  {
    "title": "size_t filter_count;",
    "text": "size_t bool many; bool FormaFileDialogCallbackFn callback; FormaFileDialogCallbackFn <code id=\"cf-Fo",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-filter_count"
  },
  {
    "title": "bool many;",
    "text": "bool FormaFileDialogCallbackFn callback; FormaFileDialogCallbackFn void *userdata; void *",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-many"
  },
  {
    "title": "FormaFileDialogCallbackFn callback;",
    "text": "FormaFileDialogCallbackFn void *userdata; void * FormaWindowConfig Это единственная публичная конфигурация без обёрток частичного обновления д",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-callback"
  },
  {
    "title": "void *userdata;",
    "text": "void * FormaWindowConfig Это единственная публичная конфигурация без обёрток частичного обновления для большинства полей. Полный контракт, значения по умолчанию, DPI и пример находятся в руководстве по окну . const char *title; int widt",
    "kind": "Поле конфигурации",
    "url": "configurations.html#cf-FormaFileDialogConfig-userdata"
  },
  {
    "title": "Optional wrapper и явный ноль",
    "text": "Optional wrapper и явный ноль",
    "kind": "Раздел",
    "url": "configurations.html#optional-values"
  },
  {
    "title": "Использование из C++",
    "text": "Использование из C++",
    "kind": "Раздел",
    "url": "configurations.html#cpp-consumption"
  },
  {
    "title": "Общие правила create/set/get",
    "text": "Общие правила create/set/get",
    "kind": "Раздел",
    "url": "configurations.html#common-rules"
  },
  {
    "title": "Эффекты: Gaussian Backdrop",
    "text": "Эффекты: Gaussian Backdrop",
    "kind": "Раздел",
    "url": "configurations.html#effects"
  },
  {
    "title": "Что видно на экране",
    "text": "Что видно на экране",
    "kind": "Раздел",
    "url": "configurations.html#effects-guarantees"
  },
  {
    "title": "Как задать и как снять",
    "text": "Как задать и как снять",
    "kind": "Раздел",
    "url": "configurations.html#effects-rules"
  },
  {
    "title": "Ограничения",
    "text": "Ограничения",
    "kind": "Раздел",
    "url": "configurations.html#effects-limits"
  },
  {
    "title": "Все публичные Forma*Config",
    "text": "Все публичные Forma*Config",
    "kind": "Раздел",
    "url": "configurations.html#config-index"
  },
  {
    "title": "FormaBoxConfig",
    "text": "FormaBoxConfig",
    "kind": "Раздел",
    "url": "configurations.html#box-config"
  },
  {
    "title": "FormaFloatConfig",
    "text": "FormaFloatConfig",
    "kind": "Раздел",
    "url": "configurations.html#float-config"
  },
  {
    "title": "FormaLabelConfig",
    "text": "FormaLabelConfig",
    "kind": "Раздел",
    "url": "configurations.html#label-config"
  },
  {
    "title": "FormaButtonConfig",
    "text": "FormaButtonConfig",
    "kind": "Раздел",
    "url": "configurations.html#button-config"
  },
  {
    "title": "FormaInputConfig",
    "text": "FormaInputConfig",
    "kind": "Раздел",
    "url": "configurations.html#input-config"
  },
  {
    "title": "FormaSliderConfig",
    "text": "FormaSliderConfig",
    "kind": "Раздел",
    "url": "configurations.html#slider-config"
  },
  {
    "title": "FormaSeparatorConfig",
    "text": "FormaSeparatorConfig",
    "kind": "Раздел",
    "url": "configurations.html#separator-config"
  },
  {
    "title": "FormaCheckboxConfig",
    "text": "FormaCheckboxConfig",
    "kind": "Раздел",
    "url": "configurations.html#checkbox-config"
  },
  {
    "title": "FormaSwitchConfig",
    "text": "FormaSwitchConfig",
    "kind": "Раздел",
    "url": "configurations.html#switch-config"
  },
  {
    "title": "FormaProgressConfig",
    "text": "FormaProgressConfig",
    "kind": "Раздел",
    "url": "configurations.html#progress-config"
  },
  {
    "title": "FormaSpinnerConfig",
    "text": "FormaSpinnerConfig",
    "kind": "Раздел",
    "url": "configurations.html#spinner-config"
  },
  {
    "title": "FormaImageConfig",
    "text": "FormaImageConfig",
    "kind": "Раздел",
    "url": "configurations.html#image-config"
  },
  {
    "title": "FormaPopupConfig",
    "text": "FormaPopupConfig",
    "kind": "Раздел",
    "url": "configurations.html#popup-config"
  },
  {
    "title": "FormaRecyclerConfig",
    "text": "FormaRecyclerConfig",
    "kind": "Раздел",
    "url": "configurations.html#recycler-config"
  },
  {
    "title": "FormaTrayConfig",
    "text": "FormaTrayConfig",
    "kind": "Раздел",
    "url": "configurations.html#tray-config"
  },
  {
    "title": "FormaTrayEntryConfig",
    "text": "FormaTrayEntryConfig",
    "kind": "Раздел",
    "url": "configurations.html#tray-entry-config"
  },
  {
    "title": "FormaFileDialogConfig",
    "text": "FormaFileDialogConfig",
    "kind": "Раздел",
    "url": "configurations.html#file-dialog-config"
  },
  {
    "title": "FormaWindowConfig",
    "text": "FormaWindowConfig",
    "kind": "Раздел",
    "url": "configurations.html#window-config-link"
  },
  {
    "title": "Box",
    "text": "Box Располагает дочерние виджеты столбцом или строкой. Подходит для большинства форм и панелей. Поля FormaBoxConfig Точное объявление поля FormaBoxDirectionValue direction; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaPadding padding; FormaSpacing spacing; FormaColor background; FormaMetric radius; FormaBool scrollable; FormaEffects effects; const char *name; FormaBoxJustifyValue justify; События: Событий нет. Особенности: Только Box и Float принимают дочерние виджеты. Прокрутка включается полем scrollable . Поле justify распределяет свободное место вдоль главной оси ( FormaBoxJustify ); веса детей задаются через forma_widget_set_weight ; индивидуальные внешние отступы — вложенными Box с padding. Поле padding — FormaPadding : задайте один отступ ( forma_padding ), отдельные горизонтали/вертикали ( forma_padding_xy ) или четыре стороны в порядке top, right, bottom, left ( forma_padding_trbl ); позиции детей всегда учитывают именно left и top. Поле spacing — FormaSpacing ( forma_spacing , forma_spacing_xy ): зазор между видимыми детьми только по главной оси — x при горизонтальном Box, y при вертикальном. FormaWidget *column = forma_box_create(window, forma_box_config( .direction = forma_box_direction(FORMA_BOX_VERTICAL), .width = forma_size_fill(), .height = forma_size_fill(), .padding = forma_padding(16.0f), .spacing = forma_spacing(8.0f) )); После успешного создания назначьте Box root Window или присоедините его к уже присоединённому контейнеру. Если создание вернуло NULL , не передавайте этот указатель другим функциям.",
    "kind": "Виджет",
    "url": "containers.html#widget-box"
  },
  {
    "title": "Float",
    "text": "Float Размещает дочерние виджеты по координатам внутри своей области. Поля FormaFloatConfig Точное объявление поля FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaPadding padding; FormaColor background; FormaMetric radius; FormaBool scrollable; FormaEffects effects; const char *name; События: Событий нет. Особенности: Позицию задаёт сам ребёнок — forma_widget_set_position с forma_pos_px , forma_pos_percent или forma_pos_center ; отсчёт идёт от внутренней области после padding. Поле padding — FormaPadding ( forma_padding , forma_padding_xy , forma_padding_trbl — стороны в порядке top, right, bottom, left); позиции детей учитывают именно left и top. По осям, где ребёнок не занимает всю область, позиция не влияет на его размер: FILL в Float равен всей доступной области, а не остатку от координаты до края. Подробно о Float . FormaWidget *canvas = forma_float_create(window, forma_float_config( .width = forma_size_fill(), .height = forma_size_fixed(240.0f), .padding = forma_padding(8.0f) )); FormaWidget *label = forma_label_create(window, forma_label_config(.text = \"Точка\")); if (canvas && label && forma_window_set_root(window, canvas) && forma_widget_add(canvas, label)) forma_widget_set_position(label, forma_pos_px(24.0f), forma_pos_px(32.0f)); После успешного создания назначьте Float root Window или присоедините его к уже присоединённому контейнеру. Если создание вернуло NULL , не передавайте этот указатель другим функциям.",
    "kind": "Виджет",
    "url": "containers.html#widget-float"
  },
  {
    "title": "Вложенные контейнеры",
    "text": "Вложенные контейнеры",
    "kind": "Раздел",
    "url": "containers.html#containers-title"
  },
  {
    "title": "Правила вложенности",
    "text": "Правила вложенности",
    "kind": "Раздел",
    "url": "containers.html#nesting-rules"
  },
  {
    "title": "Как область передаётся вниз",
    "text": "Как область передаётся вниз",
    "kind": "Раздел",
    "url": "containers.html#size-propagation"
  },
  {
    "title": "Числовая цепочка",
    "text": "Числовая цепочка",
    "kind": "Раздел",
    "url": "containers.html#propagation-numbers"
  },
  {
    "title": "FILL сквозь несколько уровней",
    "text": "FILL сквозь несколько уровней",
    "kind": "Раздел",
    "url": "containers.html#nested-fill"
  },
  {
    "title": "AUTO сквозь несколько уровней",
    "text": "AUTO сквозь несколько уровней",
    "kind": "Раздел",
    "url": "containers.html#nested-auto"
  },
  {
    "title": "Box внутри Float и Float внутри Box",
    "text": "Box внутри Float и Float внутри Box",
    "kind": "Раздел",
    "url": "containers.html#box-in-float"
  },
  {
    "title": "Float как ребёнок Box",
    "text": "Float как ребёнок Box",
    "kind": "Раздел",
    "url": "containers.html#float-inside-box"
  },
  {
    "title": "Отрицательные координаты и выступ",
    "text": "Отрицательные координаты и выступ",
    "kind": "Раздел",
    "url": "containers.html#negative-coordinates"
  },
  {
    "title": "Box как ребёнок Float",
    "text": "Box как ребёнок Float",
    "kind": "Раздел",
    "url": "containers.html#box-inside-float"
  },
  {
    "title": "Ограничения доступной области: бюджет вложенности",
    "text": "Ограничения доступной области: бюджет вложенности",
    "kind": "Раздел",
    "url": "containers.html#available-limits"
  },
  {
    "title": "Вложенная прокрутка",
    "text": "Вложенная прокрутка",
    "kind": "Раздел",
    "url": "containers.html#nested-scroll"
  },
  {
    "title": "Примеры composition",
    "text": "Примеры composition",
    "kind": "Раздел",
    "url": "containers.html#composition-recipes"
  },
  {
    "title": "Типичные проблемные ситуации",
    "text": "Типичные проблемные ситуации",
    "kind": "Раздел",
    "url": "containers.html#container-pitfalls"
  },
  {
    "title": "Конфигурации Box и Float",
    "text": "Конфигурации Box и Float",
    "kind": "Раздел",
    "url": "containers.html#container-configs-title"
  },
  {
    "title": "Технические подробности",
    "text": "Технические подробности",
    "kind": "Раздел",
    "url": "containers.html#container-internals"
  },
  {
    "title": "Декларативный UI",
    "text": "Декларативный UI",
    "kind": "Раздел",
    "url": "declarative.html#declarative-title"
  },
  {
    "title": "Макросы FUI_*: как читать описание",
    "text": "Макросы FUI_*: как читать описание",
    "kind": "Раздел",
    "url": "declarative.html#syntax"
  },
  {
    "title": "Миграция с вложенного синтаксиса",
    "text": "Миграция с вложенного синтаксиса",
    "kind": "Раздел",
    "url": "declarative.html#migration"
  },
  {
    "title": "Свойства узла: .out, .events, pos, weight, font, font_size, tooltip, draggable, meta_titlebar_self",
    "text": "Свойства узла: .out, .events, pos, weight, font, font_size, tooltip, draggable, meta_titlebar_self",
    "kind": "Раздел",
    "url": "declarative.html#properties"
  },
  {
    "title": "Компоненты",
    "text": "Компоненты",
    "kind": "Раздел",
    "url": "declarative.html#components"
  },
  {
    "title": "Ошибки и откат",
    "text": "Ошибки и откат",
    "kind": "Раздел",
    "url": "declarative.html#errors"
  },
  {
    "title": "Динамические изменения и dispatch",
    "text": "Динамические изменения и dispatch",
    "kind": "Раздел",
    "url": "declarative.html#dynamic"
  },
  {
    "title": "Popup с декларативным содержимым",
    "text": "Popup с декларативным содержимым",
    "kind": "Раздел",
    "url": "declarative.html#popup"
  },
  {
    "title": "RecyclerView",
    "text": "RecyclerView",
    "kind": "Раздел",
    "url": "declarative.html#recycler"
  },
  {
    "title": "Смешение с императивным API",
    "text": "Смешение с императивным API",
    "kind": "Раздел",
    "url": "declarative.html#mixing"
  },
  {
    "title": "Производительность",
    "text": "Производительность",
    "kind": "Раздел",
    "url": "declarative.html#perf"
  },
  {
    "title": "Desktop Integration",
    "text": "Desktop Integration",
    "kind": "Раздел",
    "url": "desktop.html#desktop-title"
  },
  {
    "title": "Пути, каталоги и ссылки",
    "text": "Пути, каталоги и ссылки",
    "kind": "Раздел",
    "url": "desktop.html#desktop-paths-title"
  },
  {
    "title": "Буфер обмена",
    "text": "Буфер обмена",
    "kind": "Раздел",
    "url": "desktop.html#desktop-clipboard-title"
  },
  {
    "title": "Текст",
    "text": "Текст",
    "kind": "Раздел",
    "url": "desktop.html#desktop-clipboard-text"
  },
  {
    "title": "Данные произвольного типа (MIME)",
    "text": "Данные произвольного типа (MIME)",
    "kind": "Раздел",
    "url": "desktop.html#desktop-clipboard-mime"
  },
  {
    "title": "Чтение чужих данных",
    "text": "Чтение чужих данных",
    "kind": "Раздел",
    "url": "desktop.html#desktop-clipboard-read"
  },
  {
    "title": "Файловые диалоги",
    "text": "Файловые диалоги",
    "kind": "Раздел",
    "url": "desktop.html#desktop-dialogs-title"
  },
  {
    "title": "System Tray",
    "text": "System Tray",
    "kind": "Раздел",
    "url": "desktop.html#desktop-tray-title"
  },
  {
    "title": "Панель задач и иконка окна",
    "text": "Панель задач и иконка окна",
    "kind": "Раздел",
    "url": "desktop.html#desktop-window-title"
  },
  {
    "title": "Drag & Drop из ОС",
    "text": "Drag & Drop из ОС",
    "kind": "Раздел",
    "url": "desktop.html#desktop-dnd-title"
  },
  {
    "title": "События: модель и подписки",
    "text": "События: модель и подписки",
    "kind": "Раздел",
    "url": "events.html#events-title"
  },
  {
    "title": "Подписки",
    "text": "Подписки",
    "kind": "Раздел",
    "url": "events.html#event-subscriptions-title"
  },
  {
    "title": "Подписка виджета",
    "text": "Подписка виджета",
    "kind": "Раздел",
    "url": "events.html#event-widget-subscription"
  },
  {
    "title": "Подписка окна",
    "text": "Подписка окна",
    "kind": "Раздел",
    "url": "events.html#event-window-subscription"
  },
  {
    "title": "Подписки внутри callback",
    "text": "Подписки внутри callback",
    "kind": "Раздел",
    "url": "events.html#event-subscription-rules"
  },
  {
    "title": "Цель и порядок доставки",
    "text": "Цель и порядок доставки",
    "kind": "Раздел",
    "url": "events.html#event-delivery-title"
  },
  {
    "title": "Payload событий",
    "text": "Payload событий",
    "kind": "Раздел",
    "url": "events.html#event-payload-title"
  },
  {
    "title": "Мышь и перетаскивание",
    "text": "Мышь и перетаскивание",
    "kind": "Раздел",
    "url": "events.html#event-mouse-title"
  },
  {
    "title": "Протокол DRAG_*",
    "text": "Протокол DRAG_*",
    "kind": "Раздел",
    "url": "events.html#event-drag"
  },
  {
    "title": "Клавиатура, текст и фокус",
    "text": "Клавиатура, текст и фокус",
    "kind": "Раздел",
    "url": "events.html#event-keyboard-title"
  },
  {
    "title": "Фокус",
    "text": "Фокус",
    "kind": "Раздел",
    "url": "events.html#event-focus"
  },
  {
    "title": "События окна и Drag & Drop файлов",
    "text": "События окна и Drag & Drop файлов",
    "kind": "Раздел",
    "url": "events.html#event-window-title"
  },
  {
    "title": "Отмена встроенных действий",
    "text": "Отмена встроенных действий",
    "kind": "Раздел",
    "url": "events.html#event-prevention-title"
  },
  {
    "title": "Правила внутри callback",
    "text": "Правила внутри callback",
    "kind": "Раздел",
    "url": "events.html#event-callback-rules-title"
  },
  {
    "title": "FIXED, AUTO и FILL в одном контейнере",
    "text": "FIXED, AUTO и FILL в одном контейнере",
    "kind": "Раздел",
    "url": "examples.html#size-modes"
  },
  {
    "title": "Нулевая собственная ширина: Slider, Progress, Separator",
    "text": "Нулевая собственная ширина: Slider, Progress, Separator",
    "kind": "Раздел",
    "url": "examples.html#intrinsic-trap"
  },
  {
    "title": "Выравнивание и переполнение текста",
    "text": "Выравнивание и переполнение текста",
    "kind": "Раздел",
    "url": "examples.html#label-alignment"
  },
  {
    "title": "Вложенные Box",
    "text": "Вложенные Box",
    "kind": "Раздел",
    "url": "examples.html#nested-boxes"
  },
  {
    "title": "Прокручиваемый контейнер",
    "text": "Прокручиваемый контейнер",
    "kind": "Раздел",
    "url": "examples.html#scrollable-box"
  },
  {
    "title": "Slider, Progress, Checkbox и Switch со связкой",
    "text": "Slider, Progress, Checkbox и Switch со связкой",
    "kind": "Раздел",
    "url": "examples.html#interactive-widgets"
  },
  {
    "title": "Менеджер экранов и переключение",
    "text": "Менеджер экранов и переключение",
    "kind": "Раздел",
    "url": "examples.html#screen-switching"
  },
  {
    "title": "Удаление виджета из обработчика",
    "text": "Удаление виджета из обработчика",
    "kind": "Раздел",
    "url": "examples.html#safe-delete"
  },
  {
    "title": "Spinner и выбор пункта",
    "text": "Spinner и выбор пункта",
    "kind": "Раздел",
    "url": "examples.html#spinner-example"
  },
  {
    "title": "Input: фильтр, submit и чтение текста",
    "text": "Input: фильтр, submit и чтение текста",
    "kind": "Раздел",
    "url": "examples.html#input-example"
  },
  {
    "title": "Свой шрифт и изображение",
    "text": "Свой шрифт и изображение",
    "kind": "Раздел",
    "url": "examples.html#font-image"
  },
  {
    "title": "Декларативная сборка интерфейса",
    "text": "Декларативная сборка интерфейса",
    "kind": "Раздел",
    "url": "examples.html#declarative-example"
  },
  {
    "title": "DPI: ничего отдельно задавать не нужно",
    "text": "DPI: ничего отдельно задавать не нужно",
    "kind": "Раздел",
    "url": "examples.html#dpi"
  },
  {
    "title": "Жизненный цикл ресурсов",
    "text": "Жизненный цикл ресурсов",
    "kind": "Раздел",
    "url": "examples.html#resource-lifecycle"
  },
  {
    "title": "RecyclerView: виртуализированный список",
    "text": "RecyclerView: виртуализированный список",
    "kind": "Раздел",
    "url": "examples.html#recycler-example"
  },
  {
    "title": "Popup, Context Menu и Dialog",
    "text": "Popup, Context Menu и Dialog",
    "kind": "Раздел",
    "url": "examples.html#popup-example"
  },
  {
    "title": "Начало работы",
    "text": "Начало работы",
    "kind": "Раздел",
    "url": "getting-started.html#getting-started-title"
  },
  {
    "title": "Дистрибутив SDK",
    "text": "Дистрибутив SDK",
    "kind": "Раздел",
    "url": "getting-started.html#sdk-package"
  },
  {
    "title": "Обновление FormaGUI",
    "text": "Обновление FormaGUI",
    "kind": "Раздел",
    "url": "getting-started.html#updating"
  },
  {
    "title": "Использование без CMake",
    "text": "Использование без CMake",
    "kind": "Раздел",
    "url": "getting-started.html#no-cmake"
  },
  {
    "title": "API Inventory",
    "text": "API Inventory",
    "kind": "Раздел",
    "url": "index.html#inventory-title"
  },
  {
    "title": "Сборка и тестирование изнутри",
    "text": "Сборка и тестирование изнутри",
    "kind": "Раздел",
    "url": "internals.html#internals-title"
  },
  {
    "title": "Список исходников",
    "text": "Список исходников",
    "kind": "Раздел",
    "url": "internals.html#internals-build-list"
  },
  {
    "title": "Слои тестов",
    "text": "Слои тестов",
    "kind": "Раздел",
    "url": "internals.html#internals-tests"
  },
  {
    "title": "Раскладка, прокрутка и Nuklear изнутри",
    "text": "Раскладка, прокрутка и Nuklear изнутри",
    "kind": "Раздел",
    "url": "internals.html#internals-layout-title"
  },
  {
    "title": "Один глобальный Window",
    "text": "Один глобальный Window",
    "kind": "Раздел",
    "url": "known-issues.html#single-window"
  },
  {
    "title": "Значение перечисления, объявленное, но не поддерживаемое",
    "text": "Значение перечисления, объявленное, но не поддерживаемое",
    "kind": "Раздел",
    "url": "known-issues.html#dead-enum-values"
  },
  {
    "title": "Фактическая семантика FormaInputFilter",
    "text": "Фактическая семантика FormaInputFilter",
    "kind": "Раздел",
    "url": "known-issues.html#input-filter-semantics"
  },
  {
    "title": "Колбэки не проходят через set и не возвращаются из get",
    "text": "Колбэки не проходят через set и не возвращаются из get",
    "kind": "Раздел",
    "url": "known-issues.html#callbacks-not-round-tripped"
  },
  {
    "title": "После forma_widget_clear_background вызов set отказывает",
    "text": "После forma_widget_clear_background вызов set отказывает",
    "kind": "Раздел",
    "url": "known-issues.html#set-after-cleared-background"
  },
  {
    "title": "У загрузки изображения нет проверки фазы кадра",
    "text": "У загрузки изображения нет проверки фазы кадра",
    "kind": "Раздел",
    "url": "known-issues.html#image-load-phase-guard"
  },
  {
    "title": "Конкурентность верифицирована без TSan",
    "text": "Конкурентность верифицирована без TSan",
    "kind": "Раздел",
    "url": "known-issues.html#concurrency-verification"
  },
  {
    "title": "Linux-цель: валидация в CI, локальный прогон на Windows",
    "text": "Linux-цель: валидация в CI, локальный прогон на Windows",
    "kind": "Раздел",
    "url": "known-issues.html#linux-validation"
  },
  {
    "title": "C++-потребление: шум -Wmissing-field-initializers",
    "text": "C++-потребление: шум -Wmissing-field-initializers",
    "kind": "Раздел",
    "url": "known-issues.html#cpp-extra-noise"
  },
  {
    "title": "Python ABI: версия библиотеки есть, описания раскладки структур нет",
    "text": "Python ABI: версия библиотеки есть, описания раскладки структур нет",
    "kind": "Раздел",
    "url": "known-issues.html#python-abi"
  },
  {
    "title": "Индекс имён: компакция tombstone'ов требует нового блока",
    "text": "Индекс имён: компакция tombstone'ов требует нового блока",
    "kind": "Раздел",
    "url": "known-issues.html#widget-name-oom"
  },
  {
    "title": "Диагностика ошибок",
    "text": "Диагностика ошибок",
    "kind": "Раздел",
    "url": "known-issues.html#error-diagnostics"
  },
  {
    "title": "Компоновка и размеры",
    "text": "Компоновка и размеры",
    "kind": "Раздел",
    "url": "layout.html#layout-title"
  },
  {
    "title": "Три разных размера одного виджета",
    "text": "Три разных размера одного виджета",
    "kind": "Раздел",
    "url": "layout.html#three-sizes"
  },
  {
    "title": "Два прохода компоновки",
    "text": "Два прохода компоновки",
    "kind": "Раздел",
    "url": "layout.html#two-passes"
  },
  {
    "title": "Числовой пример: три стадии на одном дереве",
    "text": "Числовой пример: три стадии на одном дереве",
    "kind": "Раздел",
    "url": "layout.html#worked-example"
  },
  {
    "title": "Как виджету задают размер",
    "text": "Как виджету задают размер",
    "kind": "Раздел",
    "url": "layout.html#how-sizes-work"
  },
  {
    "title": "Главная и поперечная оси в Box",
    "text": "Главная и поперечная оси в Box",
    "kind": "Раздел",
    "url": "layout.html#axis-semantics"
  },
  {
    "title": "Justify: распределение свободного места вдоль главной оси",
    "text": "Justify: распределение свободного места вдоль главной оси",
    "kind": "Раздел",
    "url": "layout.html#justify"
  },
  {
    "title": "Позиции: FormaPos и форма расстановки",
    "text": "Позиции: FormaPos и форма расстановки",
    "kind": "Раздел",
    "url": "layout.html#positions"
  },
  {
    "title": "Что даёт AUTO у самого Box",
    "text": "Что даёт AUTO у самого Box",
    "kind": "Раздел",
    "url": "layout.html#box-measure"
  },
  {
    "title": "Intrinsic-размеры конкретных виджетов",
    "text": "Intrinsic-размеры конкретных виджетов",
    "kind": "Раздел",
    "url": "layout.html#intrinsic-sizes"
  },
  {
    "title": "Float: свободные координаты и наложение",
    "text": "Float: свободные координаты и наложение",
    "kind": "Раздел",
    "url": "layout.html#float-semantics"
  },
  {
    "title": "Выделенный прямоугольник и область отсечения",
    "text": "Выделенный прямоугольник и область отсечения",
    "kind": "Раздел",
    "url": "layout.html#allocated-area"
  },
  {
    "title": "Padding, spacing и служебные отступы",
    "text": "Padding, spacing и служебные отступы",
    "kind": "Раздел",
    "url": "layout.html#padding-spacing"
  },
  {
    "title": "Прокручиваемые контейнеры и предел доступной области",
    "text": "Прокручиваемые контейнеры и предел доступной области",
    "kind": "Раздел",
    "url": "layout.html#scroll"
  },
  {
    "title": "Root и клиентская область окна",
    "text": "Root и клиентская область окна",
    "kind": "Раздел",
    "url": "layout.html#root-area"
  },
  {
    "title": "DPI: логические и физические пиксели",
    "text": "DPI: логические и физические пиксели",
    "kind": "Раздел",
    "url": "layout.html#dpi"
  },
  {
    "title": "Примеры на C",
    "text": "Примеры на C",
    "kind": "Раздел",
    "url": "layout.html#sizing-examples"
  },
  {
    "title": "Неочевидные сценарии и частые ошибки",
    "text": "Неочевидные сценарии и частые ошибки",
    "kind": "Раздел",
    "url": "layout.html#sizing-mistakes"
  },
  {
    "title": "Технические подробности",
    "text": "Технические подробности",
    "kind": "Раздел",
    "url": "layout.html#sizing-internals"
  },
  {
    "title": "Владение объектами и жизненный цикл",
    "text": "Владение объектами и жизненный цикл",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#lifetime-title"
  },
  {
    "title": "Кто чем владеет",
    "text": "Кто чем владеет",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#ownership-model"
  },
  {
    "title": "Одно окно и один runtime",
    "text": "Одно окно и один runtime",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#single-window"
  },
  {
    "title": "ObjectId как настоящее имя объекта",
    "text": "ObjectId как настоящее имя объекта",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#object-identity"
  },
  {
    "title": "Пример: владение с первого вызова",
    "text": "Пример: владение с первого вызова",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#ownership-transfer"
  },
  {
    "title": "Три способа убрать виджет: detach, delete, destroy",
    "text": "Три способа убрать виджет: detach, delete, destroy",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#removals-title"
  },
  {
    "title": "Скрытие вместо удаления",
    "text": "Скрытие вместо удаления",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#detach-vs-hide"
  },
  {
    "title": "Что происходит с детьми при удалении родителя",
    "text": "Что происходит с детьми при удалении родителя",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#children-when-parent-removed"
  },
  {
    "title": "Перенос поддерева: forma_widget_reparent",
    "text": "Перенос поддерева: forma_widget_reparent",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#reparent"
  },
  {
    "title": "Отложенное удаление: логическое против фактического",
    "text": "Отложенное удаление: логическое против фактического",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#deferred-title"
  },
  {
    "title": "Таймлайн одного кадра",
    "text": "Таймлайн одного кадра",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#frame-timeline"
  },
  {
    "title": "Состояния одного объекта в отложенном режиме",
    "text": "Состояния одного объекта в отложенном режиме",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#logical-vs-physical"
  },
  {
    "title": "Удаление из собственного обработчика",
    "text": "Удаление из собственного обработчика",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#delete-from-callback"
  },
  {
    "title": "Что ещё влечёт запрос на удаление",
    "text": "Что ещё влечёт запрос на удаление",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#pending-delete-effects"
  },
  {
    "title": "Жизненный цикл окна",
    "text": "Жизненный цикл окна",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#window-lifecycle-title"
  },
  {
    "title": "Что происходит при forma_window_create",
    "text": "Что происходит при forma_window_create",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#window-creation"
  },
  {
    "title": "Root окна",
    "text": "Root окна",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#window-root-lifetime"
  },
  {
    "title": "Уничтожение окна во время отрисовки",
    "text": "Уничтожение окна во время отрисовки",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#destroy-during-render"
  },
  {
    "title": "Порядок освобождения при закрытии",
    "text": "Порядок освобождения при закрытии",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#cleanup-order"
  },
  {
    "title": "Custom titlebar",
    "text": "Custom titlebar",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#titlebar-lifetime"
  },
  {
    "title": "Шрифты, изображения и эффекты",
    "text": "Шрифты, изображения и эффекты",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#resources-title"
  },
  {
    "title": "Время жизни ресурсов",
    "text": "Время жизни ресурсов",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#font-image-lifetime"
  },
  {
    "title": "Что разрешено и запрещено внутри кадра",
    "text": "Что разрешено и запрещено внутри кадра",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#resource-during-render"
  },
  {
    "title": "Эффекты живут внутри виджета",
    "text": "Эффекты живут внутри виджета",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#effects-lifetime"
  },
  {
    "title": "Заимствованные указатели: что возвращают *_get",
    "text": "Заимствованные указатели: что возвращают *_get",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#borrowed-pointers-title"
  },
  {
    "title": "Что кому принадлежит",
    "text": "Что кому принадлежит",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#borrowed-table"
  },
  {
    "title": "Снимок состояния: правильный и неправильный",
    "text": "Снимок состояния: правильный и неправильный",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#get-snapshots"
  },
  {
    "title": "Обратная сторона: входные данные копируются",
    "text": "Обратная сторона: входные данные копируются",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#config-literals"
  },
  {
    "title": "Обработчики и userdata",
    "text": "Обработчики и userdata",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#callback-userdata"
  },
  {
    "title": "Время жизни экранов",
    "text": "Время жизни экранов",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#screens-lifecycle-title"
  },
  {
    "title": "Матрица допустимых операций",
    "text": "Матрица допустимых операций",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#lifecycle-matrix-title"
  },
  {
    "title": "Механика удаления поддерева",
    "text": "Механика удаления поддерева",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#subtree-removal"
  },
  {
    "title": "Реестры окна при закрытии",
    "text": "Реестры окна при закрытии",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#resource-registry-cleanup"
  },
  {
    "title": "Частичная инициализация и сбои выделения памяти",
    "text": "Частичная инициализация и сбои выделения памяти",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#failure-handling-title"
  },
  {
    "title": "Типичные ошибки: симптом, причина, исправление",
    "text": "Типичные ошибки: симптом, причина, исправление",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#lifecycle-mistakes-title"
  },
  {
    "title": "Ошибочные сценарии в формате «нельзя»",
    "text": "Ошибочные сценарии в формате «нельзя»",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#failure-scenarios"
  },
  {
    "title": "Python FFI через ctypes",
    "text": "Python FFI через ctypes",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#python-ffi-title"
  },
  {
    "title": "Владение из Python",
    "text": "Владение из Python",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#python-ownership"
  },
  {
    "title": "Технические детали владения",
    "text": "Технические детали владения",
    "kind": "Раздел",
    "url": "resources-lifecycle.html#lifecycle-internals-title"
  },
  {
    "title": "Экраны и всплывающие элементы",
    "text": "Экраны и всплывающие элементы",
    "kind": "Раздел",
    "url": "screens-overlays.html#screens-overlays-title"
  },
  {
    "title": "Правила менеджера экранов",
    "text": "Правила менеджера экранов",
    "kind": "Раздел",
    "url": "screens-overlays.html#screen-rules-title"
  },
  {
    "title": "Раскрывающийся список Spinner",
    "text": "Раскрывающийся список Spinner",
    "kind": "Раздел",
    "url": "screens-overlays.html#spinner-popup"
  },
  {
    "title": "Popup, Context Menu и Dialog",
    "text": "Popup, Context Menu и Dialog",
    "kind": "Раздел",
    "url": "screens-overlays.html#popup-component"
  },
  {
    "title": "Styling & Graphics",
    "text": "Styling & Graphics",
    "kind": "Раздел",
    "url": "styling.html#styling-title"
  },
  {
    "title": "Цвета",
    "text": "Цвета",
    "kind": "Раздел",
    "url": "styling.html#styling-colors-title"
  },
  {
    "title": "Шрифты",
    "text": "Шрифты",
    "kind": "Раздел",
    "url": "styling.html#styling-fonts-title"
  },
  {
    "title": "Изображения",
    "text": "Изображения",
    "kind": "Раздел",
    "url": "styling.html#styling-images-title"
  },
  {
    "title": "Эффекты",
    "text": "Эффекты",
    "kind": "Раздел",
    "url": "styling.html#styling-effects-title"
  },
  {
    "title": "Внешний вид конкретных виджетов",
    "text": "Внешний вид конкретных виджетов",
    "kind": "Раздел",
    "url": "styling.html#styling-widgets-title"
  },
  {
    "title": "Button",
    "text": "Button Показывает текстовую кнопку и вызывает назначенный обработчик при нажатии. Поля FormaButtonConfig Точное объявление поля const char *text; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaColor background; FormaColor hover_background; FormaColor active_background; FormaColor text_color; FormaColor hover_text_color; FormaColor active_text_color; FormaColor border_color; FormaMetric border_width; FormaMetric padding_x; FormaMetric padding_y; FormaMetric radius; FormaButtonAlign alignment; FormaTextOverflow overflow; FormaBool disabled; FormaEffects effects; FormaButtonClickFn on_click; void *userdata; const char *name; События: FormaButtonClickFn вызывается при нажатии. Особенности: Передайте forma_bool(true) в disabled , чтобы запретить нажатия. static void on_save(FormaWidget *widget, void *userdata) { (void)widget; (void)userdata; } void add_save_button(FormaWindow *window, FormaWidget *parent) { FormaWidget *button = forma_button_create(window, forma_button_config( .text = \"Сохранить\", .width = forma_size_fixed(140.0f), .padding_x = forma_metric(12.0f), .padding_y = forma_metric(8.0f) )); if (!button) return; forma_button_set_on_click(button, on_save, NULL); forma_widget_add(parent, button); } Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-button.html#widget-button"
  },
  {
    "title": "Button",
    "text": "Button",
    "kind": "Раздел",
    "url": "widget-button.html#button-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-button.html#button-create-title"
  },
  {
    "title": "Конфигурация: FormaButtonConfig",
    "text": "Конфигурация: FormaButtonConfig",
    "kind": "Раздел",
    "url": "widget-button.html#button-config-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-button.html#button-update-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-button.html#button-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-button.html#button-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-button.html#button-limits-title"
  },
  {
    "title": "Checkbox",
    "text": "Checkbox Хранит логическое состояние: при включении внутри индикатора рисуется закрашенный квадрат цвета mark_color , уменьшенный на mark_inset ( forma_checkbox.c:198-216 ). Поля FormaCheckboxConfig Точное объявление поля FormaBool checked; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaColor background; FormaColor hover_background; FormaColor active_background; FormaColor checked_background; FormaColor mark_color; FormaMetric indicator_size; FormaMetric mark_inset; FormaMetric radius; FormaBool disabled; FormaCheckboxChangeFn on_change; void *userdata; const char *name; События: FormaCheckboxChangeFn получает новое состояние. Особенности: У Checkbox нет встроенной подписи; разместите рядом отдельный Label. По обеим осям intrinsic-размер равен indicator_size — см. intrinsic-размеры . static void on_enabled(FormaWidget *widget, bool checked, void *userdata) { (void)widget; (void)checked; (void)userdata; } void add_enabled_checkbox(FormaWindow *window, FormaWidget *parent) { FormaWidget *checkbox = forma_checkbox_create(window, forma_checkbox_config( .checked = forma_bool(false), .indicator_size = forma_metric(20.0f) )); if (!checkbox) return; forma_checkbox_set_on_change(checkbox, on_enabled, NULL); forma_widget_add(parent, checkbox); } Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-checkbox.html#widget-checkbox"
  },
  {
    "title": "Checkbox",
    "text": "Checkbox",
    "kind": "Раздел",
    "url": "widget-checkbox.html#checkbox-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-checkbox.html#checkbox-create-title"
  },
  {
    "title": "Конфигурация: FormaCheckboxConfig",
    "text": "Конфигурация: FormaCheckboxConfig",
    "kind": "Раздел",
    "url": "widget-checkbox.html#checkbox-config-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-checkbox.html#checkbox-update-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-checkbox.html#checkbox-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-checkbox.html#checkbox-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-checkbox.html#checkbox-limits-title"
  },
  {
    "title": "Image",
    "text": "Image Показывает загруженное изображение с выбранным масштабированием и выравниванием. Поля FormaImageConfig Точное объявление поля FormaImage *source; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaImageFit fit; FormaImageHorizontalAlign horizontal_alignment; FormaImageVerticalAlign vertical_alignment; FormaImageRegion region; FormaColor tint; const char *name; События: Событий нет. Особенности: Ресурс изображения и виджет должны принадлежать одному окну. Если одна ось задана как FIXED , а вторая оставлена AUTO , вторая ось вычисляется с сохранением пропорций источника — см. intrinsic-размеры . FormaImage *source = forma_image_load(window, \"assets/logo.png\"); FormaWidget *picture = source ? forma_image_create(window, forma_image_config( .source = source, .fit = FORMA_IMAGE_FIT_CONTAIN, .width = forma_size_fixed(200.0f), .height = forma_size_fixed(120.0f) )) : NULL; Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-image.html#widget-image"
  },
  {
    "title": "Image",
    "text": "Image",
    "kind": "Раздел",
    "url": "widget-image.html#image-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-image.html#image-create-title"
  },
  {
    "title": "Конфигурация",
    "text": "Конфигурация",
    "kind": "Раздел",
    "url": "widget-image.html#image-config-title"
  },
  {
    "title": "Fit, выравнивание, кроп",
    "text": "Fit, выравнивание, кроп",
    "kind": "Раздел",
    "url": "widget-image.html#image-fit-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-image.html#image-update-title"
  },
  {
    "title": "Ресурс и время жизни",
    "text": "Ресурс и время жизни",
    "kind": "Раздел",
    "url": "widget-image.html#image-lifetime-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-image.html#image-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-image.html#image-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-image.html#image-limits-title"
  },
  {
    "title": "Input",
    "text": "Input Принимает текст в одну строку либо многострочно ( .multiline ), показывает текст-подсказку и умеет фильтровать ввод. Поля FormaInputConfig Точное объявление поля const char *text; const char *placeholder; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaColor background; FormaColor hover_background; FormaColor focus_background; FormaColor text_color; FormaColor placeholder_color; FormaColor border_color; FormaColor cursor_color; FormaColor selection_color; FormaColor selected_text_color; FormaMetric border_width; FormaMetric padding_x; FormaMetric padding_y; FormaMetric cursor_width; FormaInputCaret caret; FormaMetric radius; size_t max_length; FormaBool read_only; FormaBool select_all_on_focus; FormaBool multiline; FormaInputFilter filter; FormaInputChangeFn on_change; FormaInputSubmitFn on_submit; void *userdata; const char *name; События: FormaInputChangeFn сообщает об изменении, FormaInputSubmitFn — о подтверждении. Особенности: Обработчики задаются отдельными функциями. Ноль в max_length при обновлении означает «не менять». .multiline = true включает многострочный режим: Enter вставляет перевод строки вместо подтверждения, on_submit не вызывается; высоту задавайте так, чтобы вмещались строки — подробнее в конфигурации . Стиль каретки задаётся полем caret ( FormaInputCaret ): по умолчанию LINE — тонкая вертикальная линия шириной cursor_width ; BLOCK — прямоугольный курсор с инверсией глифа. Логика редактирования от стиля не зависит. В многострочном режиме избыток строк скроллит встроенный вертикальный scrollbar в едином стиле FormaGUI (hover-reveal: прозрачный трек, светлый бегунок при наведении); колесо прокручивает текст, только пока указатель над полем, и не дублируется в родительский контейнер. static void on_name_submitted(FormaWidget *widget, void *userdata) { (void)widget; (void)userdata; } void add_name_input(FormaWindow *window, FormaWidget *parent) { FormaWidget *input = forma_input_create(window, forma_input_config( .placeholder = \"Введите имя\", .width = forma_size_fill(), .max_length = 64, .filter = FORMA_INPUT_FILTER_TEXT )); if (!input) return; forma_input_set_on_submit(input, on_name_submitted, NULL); forma_widget_add(parent, input); } Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-input.html#widget-input"
  },
  {
    "title": "Input",
    "text": "Input",
    "kind": "Раздел",
    "url": "widget-input.html#input-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-input.html#input-create-title"
  },
  {
    "title": "Конфигурация",
    "text": "Конфигурация",
    "kind": "Раздел",
    "url": "widget-input.html#input-config-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-input.html#input-update-title"
  },
  {
    "title": "Редактирование, фильтры, multiline",
    "text": "Редактирование, фильтры, multiline",
    "kind": "Раздел",
    "url": "widget-input.html#input-editing-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-input.html#input-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-input.html#input-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-input.html#input-limits-title"
  },
  {
    "title": "Label",
    "text": "Label Показывает текст с выбранным выравниванием, фоном и обработкой переполнения. Поля FormaLabelConfig Точное объявление поля const char *text; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaColor background; FormaColor text_color; FormaMetric padding_x; FormaMetric padding_y; FormaMetric radius; FormaTextAlign alignment; FormaTextVerticalAlign vertical_alignment; FormaTextOverflow overflow; FormaEffects effects; const char *name; События: Событий нет. Особенности: Текст копируется при создании и изменении. Длинный текст можно обрезать ( CLIP ), сократить с многоточием ( ELLIPSIS ) или включить перенос по словам ( WRAP ): высота должна вмещать строки, строки за нижней границей не рисуются. В режиме WRAP перенос по словам идёт по пробелам, а \\n даёт жёсткий разрыв строки. Режим VISIBLE отклоняется — см. известные проблемы . FormaWidget *label = forma_label_create(window, forma_label_config( .text = \"Состояние: готово\", .width = forma_size_fill(), .alignment = FORMA_TEXT_ALIGN_LEFT, .overflow = FORMA_TEXT_OVERFLOW_ELLIPSIS )); Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-label.html#widget-label"
  },
  {
    "title": "Label",
    "text": "Label",
    "kind": "Раздел",
    "url": "widget-label.html#label-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-label.html#label-create-title"
  },
  {
    "title": "Конфигурация: FormaLabelConfig",
    "text": "Конфигурация: FormaLabelConfig",
    "kind": "Раздел",
    "url": "widget-label.html#label-config-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-label.html#label-update-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-label.html#label-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-label.html#label-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-label.html#label-limits-title"
  },
  {
    "title": "Progress",
    "text": "Progress Показывает, какая часть числового диапазона уже пройдена. Поля FormaProgressConfig Точное объявление поля FormaFloat min; FormaFloat max; FormaFloat value; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaColor background; FormaColor fill_color; FormaMetric track_height; FormaMetric radius; const char *name; События: Событий нет. Особенности: Виджет не принимает ввод; значение меняется через forma_progress_set . Диапазон требует max > min , а value при записи прижимается к границам диапазона. Intrinsic width равен 0 , поэтому ширину необходимо задавать явно — см. intrinsic-размеры . FormaWidget *progress = forma_progress_create(window, forma_progress_config( .min = forma_float(0.0f), .max = forma_float(1.0f), .value = forma_float(0.35f), .width = forma_size_fill() )); Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-progress.html#widget-progress"
  },
  {
    "title": "Progress",
    "text": "Progress",
    "kind": "Раздел",
    "url": "widget-progress.html#progress-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-progress.html#progress-create-title"
  },
  {
    "title": "Конфигурация: FormaProgressConfig",
    "text": "Конфигурация: FormaProgressConfig",
    "kind": "Раздел",
    "url": "widget-progress.html#progress-config-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-progress.html#progress-update-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-progress.html#progress-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-progress.html#progress-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-progress.html#progress-limits-title"
  },
  {
    "title": "RecyclerView",
    "text": "RecyclerView Виртуализированный список: физически существуют только экземпляры видимой области плюс overscan, логические записи описываются высотой и переиспользуемым экземпляром шаблона. Поля FormaRecyclerConfig Точное объявление поля const char *name; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaMetric default_item_height; FormaRecyclerHeightFn height_fn; void *height_userdata; FormaRecyclerTemplateFn template_fn; void *template_userdata; uint32_t max_instances; FormaMetric overscan; FormaColor background; FormaMetric radius; События: Собственных событий нет: содержимое экземпляров заполняет bind-функция шаблона, события детей работают как обычно. Особенности: Intrinsic-высоты нет — задавайте height как FILL или FIXED . Записи не являются виджетами: обращение к данным идёт через forma_recycler_set_count , notify_inserted/removed/changed и refresh ( справочник , конфигурация ). Bind обязан задавать состояние экземпляра целиком — экземпляры переиспользуются между записями. Полный пример — RecyclerView: виртуализированный список . При переполнении RecyclerView показывает вертикальный scrollbar в едином стиле FormaGUI (hover-reveal: прозрачный трек, светлый бегунок при наведении, перетаскивание мышью); полоса целиком живёт внутри клипа recycler'а, колесо прокручивает список, пока указатель над ним. FormaWidget *list = forma_recycler_create(window, &(FormaRecyclerConfig){ .height = forma_size_fill(), .default_item_height = forma_metric(28.0f) }); if (list && parent) forma_widget_add(parent, list); Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-recycler.html#widget-recycler"
  },
  {
    "title": "RecyclerView",
    "text": "RecyclerView",
    "kind": "Раздел",
    "url": "widget-recycler.html#recycler-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-recycler.html#recycler-create-title"
  },
  {
    "title": "Конфигурация",
    "text": "Конфигурация",
    "kind": "Раздел",
    "url": "widget-recycler.html#recycler-config-title"
  },
  {
    "title": "Dataset, шаблоны и уведомления",
    "text": "Dataset, шаблоны и уведомления",
    "kind": "Раздел",
    "url": "widget-recycler.html#recycler-dataset-title"
  },
  {
    "title": "Обновление и удаление",
    "text": "Обновление и удаление",
    "kind": "Раздел",
    "url": "widget-recycler.html#recycler-update-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-recycler.html#recycler-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-recycler.html#recycler-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-recycler.html#recycler-limits-title"
  },
  {
    "title": "Separator",
    "text": "Separator Рисует горизонтальную или вертикальную линию между частями интерфейса. Поля FormaSeparatorConfig Точное объявление поля FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaColor color; FormaMetric thickness; FormaMetric dash_length; FormaMetric gap_length; FormaSeparatorStyle style; FormaSeparatorOrientation orientation; const char *name; События: Событий нет. Особенности: Доступны сплошной, штриховой и точечный стили. По длинной оси intrinsic-размер равен 0 , поэтому горизонтальной линии нужно задавать ширину, а вертикальной — высоту: см. intrinsic-размеры . FormaWidget *line = forma_separator_create(window, forma_separator_config( .orientation = FORMA_SEPARATOR_HORIZONTAL, .style = FORMA_SEPARATOR_STYLE_SOLID, .thickness = forma_metric(1.0f), .width = forma_size_fill() )); Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-separator.html#widget-separator"
  },
  {
    "title": "Separator",
    "text": "Separator",
    "kind": "Раздел",
    "url": "widget-separator.html#separator-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-separator.html#separator-create-title"
  },
  {
    "title": "Конфигурация: FormaSeparatorConfig",
    "text": "Конфигурация: FormaSeparatorConfig",
    "kind": "Раздел",
    "url": "widget-separator.html#separator-config-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-separator.html#separator-update-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-separator.html#separator-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-separator.html#separator-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-separator.html#separator-limits-title"
  },
  {
    "title": "Slider",
    "text": "Slider Позволяет выбрать число в заданном диапазоне, перетаскивая ползунок. Поля FormaSliderConfig Точное объявление поля FormaFloat min; FormaFloat max; FormaFloat value; FormaFloat step; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaColor background; FormaColor hover_background; FormaColor active_background; FormaColor fill_color; FormaColor fill_hover_color; FormaColor fill_active_color; FormaColor thumb_color; FormaColor thumb_hover_color; FormaColor thumb_active_color; FormaColor thumb_border_color; FormaMetric track_height; FormaMetric radius; FormaMetric thumb_width; FormaMetric thumb_height; FormaMetric thumb_radius; FormaMetric thumb_border_width; FormaBool disabled; FormaSliderChangeFn on_change; void *userdata; const char *name; События: FormaSliderChangeFn получает новое значение. Особенности: Минимум, максимум, значение и шаг должны образовывать допустимый конечный диапазон. Intrinsic width равен 0 , поэтому ширину необходимо задавать явно — см. intrinsic-размеры . static void on_volume(FormaWidget *widget, float value, void *userdata) { (void)widget; (void)value; (void)userdata; } void add_volume_slider(FormaWindow *window, FormaWidget *parent) { FormaWidget *slider = forma_slider_create(window, forma_slider_config( .min = forma_float(0.0f), .max = forma_float(100.0f), .value = forma_float(50.0f), .step = forma_float(1.0f), .width = forma_size_fill() )); if (!slider) return; forma_slider_set_on_change(slider, on_volume, NULL); forma_widget_add(parent, slider); } Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-slider.html#widget-slider"
  },
  {
    "title": "Slider",
    "text": "Slider",
    "kind": "Раздел",
    "url": "widget-slider.html#slider-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-slider.html#slider-create-title"
  },
  {
    "title": "Конфигурация",
    "text": "Конфигурация",
    "kind": "Раздел",
    "url": "widget-slider.html#slider-config-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-slider.html#slider-update-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-slider.html#slider-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-slider.html#slider-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-slider.html#slider-limits-title"
  },
  {
    "title": "Spinner",
    "text": "Spinner Позволяет выбрать одну строку из раскрывающегося списка. Поля FormaSpinnerConfig Точное объявление поля FormaSpinnerValues values; FormaSpinnerSelection selected; const char *placeholder; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaColor background; FormaColor hover_background; FormaColor active_background; FormaColor open_background; FormaColor text_color; FormaColor placeholder_color; FormaColor border_color; FormaMetric border_width; FormaMetric padding_x; FormaMetric padding_y; FormaMetric radius; FormaSpinnerAlign alignment; FormaBool disabled; FormaColor indicator_color; FormaMetric indicator_size; FormaMetric indicator_spacing; FormaColor popup_background; FormaColor popup_border_color; FormaMetric popup_border_width; FormaMetric popup_padding; FormaMetric popup_offset; FormaMetric popup_radius; FormaColor item_background; FormaColor item_hover_background; FormaColor item_active_background; FormaColor selected_item_background; FormaColor item_text_color; FormaColor item_hover_text_color; FormaColor selected_item_text_color; FormaMetric item_height; FormaMetric item_padding_x; FormaMetric item_spacing; FormaMetric item_radius; size_t max_visible_items; FormaSpinnerSelectFn on_select; void *userdata; const char *name; События: FormaSpinnerSelectFn получает индекс и текст выбранного пункта. Особенности: Spinner копирует массив и строки. forma_spinner_no_selection() снимает выбор. static void on_level(FormaWidget *widget, size_t index, const char *value, void *userdata) { (void)widget; (void)index; (void)value; (void)userdata; } void add_level_spinner(FormaWindow *window, FormaWidget *parent) { static const char *const levels[] = {\"Низкий\", \"Средний\", \"Высокий\"}; FormaWidget *spinner = forma_spinner_create(window, forma_spinner_config( .values = forma_spinner_values(levels, FORMA_COUNT_OF(levels)), .selected = forma_spinner_selection(1), .max_visible_items = 3 )); if (!spinner) return; forma_spinner_set_on_select(spinner, on_level, NULL); forma_widget_add(parent, spinner); } Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-spinner.html#widget-spinner"
  },
  {
    "title": "Spinner",
    "text": "Spinner",
    "kind": "Раздел",
    "url": "widget-spinner.html#spinner-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-spinner.html#spinner-create-title"
  },
  {
    "title": "Конфигурация",
    "text": "Конфигурация",
    "kind": "Раздел",
    "url": "widget-spinner.html#spinner-config-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-spinner.html#spinner-update-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-spinner.html#spinner-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-spinner.html#spinner-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-spinner.html#spinner-limits-title"
  },
  {
    "title": "Switch",
    "text": "Switch Показывает логический переключатель с дорожкой и подвижным индикатором. Поля FormaSwitchConfig Точное объявление поля FormaBool checked; FormaSize width; FormaSize height; FormaMetric min_width; FormaMetric max_width; FormaMetric min_height; FormaMetric max_height; FormaColor background; FormaColor hover_background; FormaColor active_background; FormaColor checked_background; FormaColor thumb_color; FormaMetric radius; FormaMetric thumb_padding; FormaBool disabled; FormaSwitchChangeFn on_change; void *userdata; const char *name; События: FormaSwitchChangeFn получает новое состояние. Особенности: Поле disabled запрещает изменение мышью, но не мешает менять состояние через API. Intrinsic-размер — постоянные 42 × 22, поэтому AUTO не зависит от каких-либо полей конфигурации: см. intrinsic-размеры . static void on_theme_changed(FormaWidget *widget, bool checked, void *userdata) { (void)widget; (void)checked; (void)userdata; } void add_theme_switch(FormaWindow *window, FormaWidget *parent) { FormaWidget *toggle = forma_switch_create(window, forma_switch_config( .checked = forma_bool(true), .width = forma_size_fixed(48.0f), .height = forma_size_fixed(24.0f), .thumb_padding = forma_metric(2.0f) )); if (!toggle) return; forma_switch_set_on_change(toggle, on_theme_changed, NULL); forma_widget_add(parent, toggle); } Созданный виджет ещё не в дереве: присоединить его можно только к родителю, который уже стоит в дереве, — прикрепление и ограничения .",
    "kind": "Виджет",
    "url": "widget-switch.html#widget-switch"
  },
  {
    "title": "Switch",
    "text": "Switch",
    "kind": "Раздел",
    "url": "widget-switch.html#switch-title"
  },
  {
    "title": "Создание",
    "text": "Создание",
    "kind": "Раздел",
    "url": "widget-switch.html#switch-create-title"
  },
  {
    "title": "Конфигурация: FormaSwitchConfig",
    "text": "Конфигурация: FormaSwitchConfig",
    "kind": "Раздел",
    "url": "widget-switch.html#switch-config-title"
  },
  {
    "title": "Обновление и чтение",
    "text": "Обновление и чтение",
    "kind": "Раздел",
    "url": "widget-switch.html#switch-update-title"
  },
  {
    "title": "События",
    "text": "События",
    "kind": "Раздел",
    "url": "widget-switch.html#switch-events-title"
  },
  {
    "title": "Стилизация",
    "text": "Стилизация",
    "kind": "Раздел",
    "url": "widget-switch.html#switch-styling-title"
  },
  {
    "title": "Ограничения и особенности",
    "text": "Ограничения и особенности",
    "kind": "Раздел",
    "url": "widget-switch.html#switch-limits-title"
  },
  {
    "title": "Виджеты",
    "text": "Виджеты",
    "kind": "Раздел",
    "url": "widgets.html#widgets-title"
  },
  {
    "title": "Изменение свойств",
    "text": "Изменение свойств",
    "kind": "Раздел",
    "url": "widgets.html#property-update"
  },
  {
    "title": "Прикрепление детей и позиционирование",
    "text": "Прикрепление детей и позиционирование",
    "kind": "Раздел",
    "url": "widgets.html#attach-rules"
  },
  {
    "title": "Подробный справочник виджетов",
    "text": "Подробный справочник виджетов",
    "kind": "Раздел",
    "url": "widgets.html#widget-guide-title"
  },
  {
    "title": "const char *title",
    "text": "Заголовок native-окна; передаётся платформенному слою при создании окна, FormaGUI его не копирует и не хранит. NULL не проверяется и не отвергается: SDL3 в этом случае заголовок вовсе не устанавливает, и читаемый заголовок остаётся пустым. Любая непустая строка безопаснее для переносимости. int width , <cod",
    "kind": "Поле конфигурации",
    "url": "window.html#cf-FormaWindowConfig-title"
  },
  {
    "title": "int width",
    "text": ", int height Начальный размер клиентской области в логических window coordinates. Оба значения обязаны быть строго положительными и попадать в min/max. Обязательны; ноль и отрицательные значения приводят к NULL . int min_width , <code id=\"cf-FormaWindowConfig-",
    "kind": "Поле конфигурации",
    "url": "window.html#cf-FormaWindowConfig-width"
  },
  {
    "title": "int height",
    "text": "Начальный размер клиентской области в логических window coordinates. Оба значения обязаны быть строго положительными и попадать в min/max. Обязательны; ноль и отрицательные значения приводят к NULL . int min_width , int min_height Нижняя граница к",
    "kind": "Поле конфигурации",
    "url": "window.html#cf-FormaWindowConfig-height"
  },
  {
    "title": "int min_width",
    "text": ", int min_height Нижняя граница клиентской области по каждой оси. Неотрицательна и не больше соответствующего max, если max задан. 0 — ограничения нет. int max_width , int max_height Верхняя границ",
    "kind": "Поле конфигурации",
    "url": "window.html#cf-FormaWindowConfig-min_width"
  },
  {
    "title": "int min_height",
    "text": "Нижняя граница клиентской области по каждой оси. Неотрицательна и не больше соответствующего max, если max задан. 0 — ограничения нет. int max_width , int max_height Верхняя граница клиентской области. Неотрицательна, не меньше min и начального р",
    "kind": "Поле конфигурации",
    "url": "window.html#cf-FormaWindowConfig-min_height"
  },
  {
    "title": "int max_width",
    "text": ", int max_height Верхняя граница клиентской области. Неотрицательна, не меньше min и начального размера. 0 — ограничения нет. bool resizable Добавляет native-флаг изменяемого размера. Ограничения min/max всё равно передаются платформе. <c",
    "kind": "Поле конфигурации",
    "url": "window.html#cf-FormaWindowConfig-max_width"
  },
  {
    "title": "int max_height",
    "text": "Верхняя граница клиентской области. Неотрицательна, не меньше min и начального размера. 0 — ограничения нет. bool resizable Добавляет native-флаг изменяемого размера. Ограничения min/max всё равно передаются платформе. false после нулевой инициализации. <c",
    "kind": "Поле конфигурации",
    "url": "window.html#cf-FormaWindowConfig-max_height"
  },
  {
    "title": "bool resizable",
    "text": "Добавляет native-флаг изменяемого размера. Ограничения min/max всё равно передаются платформе. false после нулевой инициализации. FormaColor root_color Фон корневой GUI-области. Учитывается только при root_color.set == true . Если не задан: forma_rgb(24, 24, 24)</code",
    "kind": "Поле конфигурации",
    "url": "window.html#cf-FormaWindowConfig-resizable"
  },
  {
    "title": "FormaColor root_color",
    "text": "Фон корневой GUI-области. Учитывается только при root_color.set == true . Если не задан: forma_rgb(24, 24, 24) . Прозрачный или чёрный цвет задавайте через конструктор, а не нулевой структурой. Проверка атомарна до создания backend. forma_window_create вернёт NULL</c",
    "kind": "Поле конфигурации",
    "url": "window.html#cf-FormaWindowConfig-root_color"
  },
  {
    "title": "Поля конфигурации",
    "text": "Поля конфигурации",
    "kind": "Раздел",
    "url": "window.html#window-config"
  },
  {
    "title": "DPI и клиентская область",
    "text": "DPI и клиентская область",
    "kind": "Раздел",
    "url": "window.html#dpi-client-area"
  },
  {
    "title": "Минимальное приложение",
    "text": "Минимальное приложение",
    "kind": "Раздел",
    "url": "window.html#minimal-window"
  },
  {
    "title": "Единственный root",
    "text": "Единственный root",
    "kind": "Раздел",
    "url": "window.html#window-root"
  },
  {
    "title": "Runtime и время жизни",
    "text": "Runtime и время жизни",
    "kind": "Раздел",
    "url": "window.html#lifecycle"
  },
  {
    "title": "Состояние окна",
    "text": "Состояние окна",
    "kind": "Раздел",
    "url": "window.html#window-state"
  },
  {
    "title": "Потоковая модель",
    "text": "Потоковая модель",
    "kind": "Раздел",
    "url": "window.html#thread-model"
  },
  {
    "title": "Custom titlebar",
    "text": "Custom titlebar",
    "kind": "Раздел",
    "url": "window.html#custom-titlebar"
  }
];
