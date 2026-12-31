// license:BSD-3-Clause
//
// Общие вспомогательные элементы для окон ImGui, работающих с параметрами XG (редактор, обзор и др.).

#ifndef S_MU2000_UI_XG_UI_H
#define S_MU2000_UI_XG_UI_H

#pragma once

#include "bridge.h"
#include "snapshot.h"
#include "ui/lang.h"
#include "ui/texts.h"
#include "xg/fx_types.h"
#include "xg/model.h"
#include "xg/voices.h"

#include <functional>
#include <string>
#include <vector>

namespace ui {

// Содержимое одного окна ImGui. Класс pc_window создаёт окно и контекст отрисовки и вызывает draw на каждом кадре
class imgui_view
{
public:
	virtual ~imgui_view() = default;
	virtual const wchar_t *title() const = 0;
	virtual int default_width() const = 0;
	virtual int default_height() const = 0;
	// ram — снимок рабочей RAM и состояние входящего MIDI из звукового потока; m — слой параметров, считанный из тех же данных
	virtual void draw(xg::model &m, const xg_snapshot &ram, bridge &br) = 0;
	// Вызывается при закрытии (скрытии) окна — например, чтобы остановить ноты, нажатые мышью
	virtual void hidden(bridge &) {}
	// Обработка перетаскивания (Drag & Drop) нескольких файлов в окно. Возвращает true, если окно приняло файлы
	virtual bool on_drop_files(const std::vector<std::string> &) { return false; }
};

namespace xgui {

const xg::param &P(const char *key);

std::string part_name(int part);        // A1-A16 ... D1-D16
std::string channel_name(int value);    // Канал приёма MIDI. Значение 127 означает OFF (выкл.)
const char *gm_name(int program);       // Стандартное название инструмента General MIDI
const char *gm_group_name(int group);   // Название категории инструментов (0–15, по 8 программ в каждой)
std::string voice_text(int msb, int lsb, int program, bool kit);

// ROM с названиями тембров и иконками инструментов. Передаётся один раз после загрузки синтезатора (если отсутствует, используются имена GM)
void set_voice_rom(std::shared_ptr<const std::vector<u8>> rom);
const xg::voice_rom *voices();

// ---- Строка подсказок: закреплённая панель пояснений в нижней части окна (в окне настроек тембра партии).
// Окна с такой панелью вызывают begin_hint_bar перед отрисовкой и end_hint_bar после неё. Внутри этого блока
// подсказки при наведении на графики или названия выводятся в эту панель, а не во всплывающее окно у курсора (hint). В окнах без панели используются обычные всплывающие подсказки.
void begin_hint_bar();
void end_hint_bar();
bool hint_bar();
// Вывод подсказки: если активна строка подсказок — в неё, иначе — во всплывающую подсказку предыдущего элемента (в формате printf)
#if defined(__GNUC__) || defined(__clang__)
#define UI_PRINTF_FMT(a, b) __attribute__((format(printf, a, b)))
#else
#define UI_PRINTF_FMT(a, b)
#endif
void hint(const char *fmt, ...) UI_PRINTF_FMT(1, 2);
const std::string &hint_text();
// Сбор текстовых подписей точек графика (реальное время или высота тона). Возвращает построчно все подписи, отрисованные между begin_values и end_values, включая те, что не поместились на графике (окно настроек тембра выводит их в строку подсказок при наведении курсора на секцию).
void begin_values();
std::vector<std::string> end_values();
void shape_value(const char *text);

// Отправка значений, изменяемых мышью. Пока кнопка удерживается, отправляется только последнее значение для каждого адреса раз в 60 мс,
// а при отпускании кнопки — немедленно (отправка на каждом кадре переполняет очередь и замедляет отклик). Владелец окна вызывает drag_flush после отрисовки каждого кадра.
void drag_send(bridge &br, std::vector<u8> bytes);
void drag_flush(bridge &br);

// Снимок RAM текущего кадра. Окно устанавливает его перед отрисовкой, а виджеты (читающие параметры тембра) берут отсюда.
void set_current_ram(const xg_snapshot *ram);
const xg_snapshot *current_ram();

// Контекстное меню по правому клику (выбор программы и банка). Если ROM загружен, отображаются названия тембров MU2000.
// Параметр ram нужен для определения способа выбора тембра (если отсутствует, используется стандарт XG).
void program_menu(int part, xg::model &m, const xg_snapshot *ram, bridge &br);

// Меню выбора типа эффекта (встраивается в открытое контекстное меню). Как и для тембров,
// имеет 3 уровня: категория → семейство (MSB) → вариация (LSB). Семейства без вариаций LSB выбираются сразу на втором уровне.
// Если список содержит только одну категорию (например, таблица реверберации), уровень категории пропускается.
// current — текущий тип (MSB << 7 | LSB, или -1, если неизвестен). При выборе записывает результат в chosen и возвращает true.
bool fx_type_menu(const std::vector<xg::fx_type> &types, int current, int &chosen);

// ---- Запрос на открытие окна настроек инсерт-эффекта. Отправляется из окна обзора, а GUI подхватывает его по таймеру и открывает окно
void request_fx(int slot);              // slot: 1–4 — инсерт-эффекты (Insertion), 5–7 — реверберация, хорус и вариация (Reverb, Chorus, Variation)
bool take_fx_request();                 // Возвращает true, если был запрос (срабатывает один раз)
int  fx_window_slot();                         // Эффект, открытый в окне настроек (1–7)
void set_fx_window_slot(int slot);

// ---- Запрос на открытие окна тембра партии (увеличенные графики VIB, FILTER, EG, EQ). Вызывается по двойному клику на график в окне обзора
void request_part(int part);            // part — номер партии от 0 до 63
bool take_part_request();               // Возвращает true, если был запрос (срабатывает один раз)
int  shape_window_part();               // Текущая партия в окне тембра партии (меняется также при выборе строки в окне обзора)
void set_shape_window_part(int part);
// Номер канала мультитембральной платы расширения (порт E, 0–15), если он сейчас открыт в окне тембра; иначе -1.
// При выборе основной партии синтезатора (set_shape_window_part или request_part) сбрасывается обратно в -1.
int  shape_window_board();
void set_shape_window_board(int channel);
void request_board(int channel);        // Запрос на открытие окна тембра партии для указанного канала

// ---- Запрос на открытие окна мастера (общая громкость, транспонирование, возвраты системных эффектов, мастер-эквалайзер).
// Вызывается по двойному клику на строку мастера в окне обзора (название MASTER или график MASTER EQ).
void request_master();
// Окно плат расширения (есть только в GUI). Если программа вызвала set_board_window(true), окно мастера
// не отображает секцию плат, а показывает только кнопку открытия этого окна. У плагина такого окна нет, поэтому секция отображается в окне мастера как раньше.
void set_board_window(bool on);
bool board_window();
void request_board_window();
bool take_board_window_request();       // Возвращает true, если был запрос (срабатывает один раз)
bool take_master_request();             // Возвращает true, если был запрос (срабатывает один раз)

// ---- Настройки ударных (Drum Setup, XG: 3n rr pp). Используются на вкладке ударных в редакторе и в окне тембра партии
// Порядок из 23 параметров совпадает с рабочей RAM (xg::ram::drum_setup_index)
enum class dshow { signed64, plain, alt, pan, assign, toggle, eq_gain, freq, vel };
struct drum_param { u8 addr; const char *head; int lo, hi; dshow show; };
const drum_param *drum_params();                // Массив из XG_DRUM_PARAMS элементов
int  drum_index(u8 addr);                       // Адрес XG → индекс в массиве параметров (или -1, если не найден)
std::string drum_value_text(int idx, int v);
std::string drum_key_text(int key);             // «38 D1» (по нумерации нот Yamaha, где 60 = C3)
const char *gm_drum_name(int key);              // Стандартное название ударного инструмента GM (для нот 35–81; для остальных возвращается "")
// Название инструмента, назначенного на эту клавишу в текущем наборе ударных этой партии (таблица в ROM: xg::voice_rom::drum_key_name).
// Если выбран не набор ударных или на клавишу не назначен звук, возвращается пустая строка.
std::string drum_key_name(xg::model &m, int part, int key);
// Название набора ударных этой партии (пустая строка, если банк не 126 и не 127)
std::string drum_kit_name(xg::model &m, int part);
int  drum_set_of(const xg_snapshot &ram, int part);   // Возвращает 0–3, если режим партии DRUMS1–4, иначе -1
// Текущее значение. Если оно было только что изменено, возвращает записанное значение, пока прошивка не обновит RAM (не дольше 0,5 с)
// (иначе при перетаскивании регулятора значение будет отскакивать назад к старому).
int  drum_value(const xg_snapshot &ram, int set, int key, int idx);
// Запись значения (F0 43 10 4C 3n rr pp vv F7). При перетаскивании (drag) частота отправки прореживается через drag_send
void drum_write(bridge &br, int set, int key, int idx, int value, bool drag = false);

// ---- Вкладка ударных в окне тембра партии. При двойном клике по строке на вкладке ударных в редакторе
// открывается партия, использующая этот набор ударных, и выбранная клавиша.
int  shape_drum_key();                  // Текущая просматриваемая клавиша (13–91)
void set_shape_drum_key(int key);
void request_drum(int part, int key);   // Запрос на открытие окна тембра партии на вкладке ударных (аналогично request_part)
bool take_drum_tab();                   // Нужно ли переключиться на вкладку ударных (окно тембра считывает флаг один раз)

// ---- Отправка во внешний MIDI-выход (Ctrl + правый клик в окне тембра партии). В сам синтезатор не подаётся —
// служит для записи выбранного значения в секвенсор. Меню выбора получателя находится в правом верхнем углу окна.
// Внешние выходы доступны только в gui.exe (в плагине set_out_hooks не вызывается, и этот элемент скрыт).
struct out_hooks {
	std::function<std::vector<std::string>()> devices;   // Доступные MIDI-выходы
	std::function<std::string()> chosen;                 // Имя выбранного выхода (пусто, если используются настройки панели)
	std::function<std::string()> panel_desc;             // Описание настроек панели («A: устройство / B: устройство»)
	std::function<void(int)> choose;                     // Выбор выхода (-1 — настройки панели, от 0 — индекс в списке devices)
	std::function<int(int port)> dest;                   // Порт (0–3) → назначение для bridge::send_out
};
void set_out_hooks(out_hooks h);
bool out_ready();
// Выпадающий список выбора получателя (и краткое сообщение о результате отправки). ctrl_click: true, если в этом окне отправка выполняется только по Ctrl + правому клику.
// Подпись становится «Получатель для Ctrl + правого клика» (в окнах, где есть кнопка «Отправить», используется просто «Получатель»).
void out_port_combo(bool ctrl_click = false);
// Когда курсор наведён на элемент, регистрирует данные для отправки (в начале каждого кадра сбрасывается через out_begin_frame)
void out_begin_frame();
void out_hover_param(const xg::param &p, int part);  // Один параметр партии или общий параметр
void out_hover_drum(int set, int key, int idx);       // Один параметр настроек ударных (Drum Setup)
void out_hover_drum_row(int set, int key);            // Все параметры настроек ударных для одной клавиши (23 пункта)
// Прямой адрес XG (для параметров эффектов). label — статическая строка с названием, которая выводится после отправки
void out_hover_raw(u32 addr, int size, const char *label);
void out_hover_program(int part);                     // Тембр (выбор банка Bank Select и смена программы Program Change)
// Физический контроллер (колесо). slot — входной порт × 16 + ch; если bend == false, это CC1 (value 0–127),
// если true — питч-бенд (value — отклонение от центра: -8192…8191)
void out_hover_live(int slot, bool bend, int value);
void out_hover_group(const std::vector<const char *> &keys, int part);   // Вся секция целиком (при наведении на заголовок, если не выбран отдельный параметр)
// Если был выполнен Ctrl + правый клик, отправляет зарегистрированные данные. Вызывается в конце отрисовки окна
void out_end_frame(xg::model &m, const xg_snapshot &ram, bridge &br);
// Отправляет одно сообщение выбранному получателю (тем же путём, что и Ctrl + правый клик). port — порт канального сообщения (0–3)
bool out_send(bridge &br, std::vector<u8> msg, int port = 0);
void out_note(const std::string &text);      // Краткое примечание, выводимое рядом со списком получателей

// ---- Файловые диалоги (экспорт и импорт .syx).
// Их нельзя открывать прямо во время отрисовки (пока открыт диалог, таймер запускает следующий кадр и повторно входит в ImGui).
// Поэтому здесь только ставится запрос, а владелец окна (pc_window) открывает диалог после завершения кадра и выполняет чтение/запись.
// На платформах, где владелец не поддерживает диалоги (сейчас это macOS), file_dialogs() возвращает false.
enum class file_ask { none, save, open };
void set_file_dialogs(bool on);
bool file_dialogs();
void ask_save_file(std::vector<u8> bytes);          // Передать данные для записи и запросить имя файла у пользователя
void ask_open_file();                               // Запросить файл для чтения у пользователя
void ask_open_wav();                                // То же самое для WAV (окно сэмплирования)
bool file_ask_is_wav();                             // Владелец окна проверяет, относится ли текущий запрос к WAV (вызывается перед take_file_ask)
file_ask take_file_ask(std::vector<u8> &bytes);     // Владелец окна забирает запрос (при сохранении — вместе с данными)
void give_opened_file(std::vector<u8> bytes);       // Владелец окна возвращает прочитанные данные
bool take_opened_file(std::vector<u8> &bytes);      // Запросившая сторона забирает данные (срабатывает один раз)
bool take_opened_wav(std::vector<u8> &bytes);       // Запросившая сторона забирает данные WAV
// Поскольку WAV запрашивают два и более окна, можно указать отправителя запроса (0 = окно сэмплирования = две функции выше). Данные получит только окно, сделавшее запрос
enum { WAV_FOR_SAMPLING = 0, WAV_FOR_HARMONIC = 1 };
void ask_open_wav_for(int who);
bool take_opened_wav_for(int who, std::vector<u8> &bytes);
// Образ карты SmartMedia (кнопка «Карта» в окне сэмплирования). Содержимое не считывается — возвращается только выбранный путь (в UTF-8)
void ask_open_card();
// MIDI-файлы (любое количество). Запрашивается окном плеера и возвращает список путей. midi_dialog возвращает true только у владельца, поддерживающего этот диалог
void ask_open_midi();
bool file_ask_is_midi();
void give_opened_midi(std::vector<std::string> paths);
bool take_midi_paths(std::vector<std::string> &paths);
void set_midi_dialog(bool on);
bool midi_dialog();
bool file_ask_is_card();                            // Владелец окна проверяет, относится ли текущий запрос к образу карты (вызывается перед take_file_ask)
void give_opened_card(const std::string &path);     // Владелец окна возвращает выбранный путь
bool take_opened_card(std::string &path);           // Запросившая сторона забирает результат (срабатывает один раз)
// Файл DLS (секция «Плата DLS» в окне мастера). Также возвращает только путь (в UTF-8)
void ask_open_dls();
bool file_ask_is_dls();
void give_opened_dls(const std::string &path);
bool take_opened_dls(std::string &path);
void set_file_note(std::string text);               // Краткое сообщение о результате (например, «Экспортировано»)
const std::string &file_note();

// ---- Группы параметров партии. Вкладка партий в редакторе и раздел «Все» в окне тембра партии используют одну и ту же таблицу
// (чтобы пункты не добавлялись только в одно место). Массив keys заканчивается nullptr. Заголовки берутся на языке интерфейса,
// поэтому при смене языка таблица перестраивается заново (результат кэшируется в part_groups()).
struct part_group { const char *title; const char *const keys[12]; };
inline const std::vector<part_group> &part_groups()
{
	static std::vector<part_group> g;
	static int built = -1;
	if (built != int(get_lang())) {
		const ui_texts &t = texts();
		std::vector<part_group> fresh = {
			{ t.xgui_group_voice,  { "part.bank_msb", "part.bank_lsb", "part.program", "part.mode", "part.element_reserve" } },
			{ t.xgui_group_vol,    { "part.volume", "part.pan", "part.dry_level", "part.reverb_send", "part.chorus_send", "part.variation_send" } },
			{ t.xgui_group_rcv,    { "part.rcv_channel", "part.mono_poly", "part.key_assign", "part.note_low", "part.note_high",
			                         "part.note_shift", "part.detune", "part.vel_depth", "part.vel_offset",
			                         "part.vel_limit_low", "part.vel_limit_high" } },
			{ t.xgui_group_filter, { "part.cutoff", "part.resonance", "part.hpf_cutoff", "part.attack", "part.decay", "part.release" } },
			{ t.xgui_group_peg,    { "part.peg_init_level", "part.peg_attack_time", "part.peg_rel_level", "part.peg_rel_time" } },
			{ t.xgui_group_porta,  { "part.porta_switch", "part.porta_time" } },
			{ t.xgui_group_vib,    { "part.vib_rate", "part.vib_depth", "part.vib_delay" } },
			{ t.xgui_group_eq,     { "part.eq_bass_gain", "part.eq_bass_freq", "part.eq_treble_gain", "part.eq_treble_freq" } },
			{ t.xgui_group_mod,    { "part.mw_pitch", "part.mw_filter", "part.mw_amp", "part.mw_lfo_pmod", "part.mw_lfo_fmod", "part.mw_lfo_amod" } },
			{ t.xgui_group_bend,   { "part.bend_pitch", "part.bend_filter", "part.bend_amp", "part.bend_lfo_pmod", "part.bend_lfo_fmod", "part.bend_lfo_amod" } },
			{ t.xgui_group_cat,    { "part.cat_pitch", "part.cat_filter", "part.cat_amp", "part.cat_lfo_pmod", "part.cat_lfo_fmod", "part.cat_lfo_amod" } },
			{ t.xgui_group_pat,    { "part.pat_pitch", "part.pat_filter", "part.pat_amp", "part.pat_lfo_pmod", "part.pat_lfo_fmod", "part.pat_lfo_amod" } },
			{ "AC1",               { "part.ac1_cc", "part.ac1_pitch", "part.ac1_filter", "part.ac1_amp", "part.ac1_lfo_pmod", "part.ac1_lfo_fmod", "part.ac1_lfo_amod" } },
			{ "AC2",               { "part.ac2_cc", "part.ac2_pitch", "part.ac2_filter", "part.ac2_amp", "part.ac2_lfo_pmod", "part.ac2_lfo_fmod", "part.ac2_lfo_amod" } },
		};
		g.swap(fresh);
		built = int(get_lang());
	}
	return g;
}

// Один ползунок параметра. Значение отображается по формату слоя (xg::format); по двойному клику или Ctrl + клику можно ввести число с клавиатуры.
// Частота EQ выводится не индексом таблицы, а в Гц, а добротность Q мастер-эквалайзера — в десятых долях. Возвращает true, если значение изменилось.
// Если передан label, он выводится вместо имени параметра (если начинается с «##», подпись скрывается).
bool param_slider(const char *key, int part, xg::model &m, bridge &br, const char *label = nullptr);
// Форматирование значения так же, как на ползунке (частота EQ в Гц и т. д.), и вывод одной строкой «Имя : Значение»
std::string value_text(const char *key, int value);
std::string param_line(const char *key, int part, xg::model &m);

// ---- Масштаб отображения в окне обзора (коэффициент размера шрифта, 0.5–1.5). Сохраняется в editor.ini
float &overview_zoom();
void set_overview_zoom(float zoom);

// ---- Масштаб отображения окна тембра партии (0.4–1.5, по умолчанию 0.6). Сохраняется в editor.ini
float &shapes_zoom();
void set_shapes_zoom(float zoom);
// Режим управления для каждой секции (по индексу) в окне тембра партии: графиком (false) или ручками/ползунками (true). Сохраняется в editor.ini
bool shapes_knobs(int panel);
void set_shapes_knobs(int panel, bool knobs);

// ---- Масштаб отображения окна мастера (0.4–1.5, по умолчанию 0.8). Сохраняется в editor.ini
float &master_zoom();
void set_master_zoom(float zoom);

// Постоянно открытая панель выбора тембров: слева категории, справа сверху тембры, справа снизу вариации банков.
// При нажатии сразу отправляется смена программы (Program Change), поэтому можно перебирать звуки подряд (постоянная версия program_menu).
// Если нажать на другую категорию, выбирается первый тембр в ней (или первый набор ударных, если это ударные).
// После смены тембра на этой партии на 1 секунду воспроизводится звук для прослушивания.
void program_pane(int part, xg::model &m, const xg_snapshot *ram, bridge &br);
// Левая панель на вкладке ударных в окне тембра партии: в левой колонке — наборы (ударные и наборы звуковых эффектов SFX),
// в правой колонке — названия инструментов по клавишам текущего набора. Нажатие на набор меняет тембр партии, а нажатие на клавишу
// делает её текущей на вкладке ударных (shape_drum_key). В обоих случаях текущая клавиша проигрывается один раз.
void drum_pane(int part, xg::model &m, bridge &br);

// Текущее значение питч-бенда, выводимое под группой «Питч-бенд». Берётся не из рабочей RAM,
// а из входящего MIDI-потока (в режиме только SysEx питч-бенд не передаётся в прошивку,
// поэтому значение PART_BEND в RAM остаётся в центре и не меняется). Если ram отсутствует, ничего не выводится.
void bend_now_line(int part, xg::model &m, const xg_snapshot *ram);

// Видимый банк MSB этой партии. В XG ударные выбираются через MSB 127 (звуковые эффекты SFX — 126),
// тогда как в GS даже для ударных MSB остаётся 0, а режим набора определяется параметром MODE партии (08 pp 07).
// Если смотреть только на MSB, ударный канал GS выглядит как мелодический (issue #52),
// поэтому при ударном MODE он обрабатывается как 127. Значения 126/127 из XG возвращаются без изменений.
int shown_bank_msb(int part, xg::model &m, int msb);
// Воспроизводит ли эта партия набор ударных. msb — значение из shown_bank_msb. В режиме XG это банки 126 и 127,
// в режиме GS — только когда параметр MODE партии установлен в режим ударных (банки 127 и 126 в GS относятся к тембрам MT-32 / CM-64, issue #231).
// Если ram не передан, используется current_ram(); если и его нет — считается режимом XG.
bool shown_kit(int part, xg::model &m, int msb, const xg_snapshot *ram = nullptr);
// Останавливает звук предпрослушивания (при закрытии окна)
void audition_stop(bridge &br);
// Смена тембра и запуск предпрослушивания (из панели выбора тембров). audition_tick управляет началом и остановкой звучания (вызывается при каждой отрисовке панели)
void pick_voice(int part, int msb, int lsb, int prog, xg::model &m, bridge &br);
void audition_step(bridge &br);
// Клавиши для предпрослушивания. Правый клик по клавише на клавиатуре в окне тембра партии ставит на ней отметку,
// повторный правый клик — снимает. Можно отметить сколько угодно клавиш, чтобы прослушивать аккорды.
// Набор клавиш хранится отдельно для каждой партии и не сохраняется, поэтому при повторном открытии отметок нет
// (в этом состоянии при смене тембра звук не воспроизводится — пользователь сам решает, должен ли он звучать).
bool audition_key(int part, int note);
void toggle_audition_key(int part, int note);
// Собирает отмеченные клавиши по возрастанию (от нижних к верхним). Возвращает их количество (в out записывается не более max элементов)
int  audition_keys(int part, int *out, int max);
// Отметки можно ставить и на каналы мультитембральной платы расширения (порт E, 0–15) — в part передаётся XG_PARTS + канал.
// audition_board запускает предпрослушивание при смене тембра этого канала (отмеченные клавиши звучат 1 секунду; если отметок нет, звук не подаётся).
// audition_poll управляет началом и остановкой звучания (вызывается при каждой отрисовке).
void audition_board(int channel, bridge &br);
void audition_poll(bridge &br);

// ---- Подсказки (справка). При наведении курсора на заголовок или название параметра показывают, на что он влияет (на японском или английском).
// Поскольку некоторым пользователям они мешают, их можно отключить флажком в верхней части окна. Выбранное состояние
// сохраняется в %LOCALAPPDATA%\S-MU2000\editor.ini (общее для всех окон).
// Язык определяется единым параметром ui::lang (по приоритету: --lang, editor.ini, системная локаль) и совпадает с языком интерфейса в texts().
bool &help_on();
int help_lang();                        // 0 — японский, 1 — английский (индексы совпадают с ui::lang)
// Выбор языка. Значение сохраняется обратно в editor.ini, поэтому при следующем запуске будет выбран этот же язык (аргумент --lang имеет более высокий приоритет)
void set_help_lang(int lang);
// Выводит подсказку, если курсор наведён на предыдущий элемент интерфейса. name — заголовок колонки или ключ параметра
void help_tip(const char *name);
// Сам текст подсказки (возвращает nullptr, если подсказки отключены или текст отсутствует)
const char *help_for(const char *name);
// Название параметра и адрес из спецификации XG («MW LFO PMOD DEPTH（08 pp 20）»). Только для параметров партии; иначе пустая строка
std::string official_name(const char *key);
// Флажок «Показывать подсказки» и выбор языка
void help_checkbox();
// Выводит строку заголовков таблицы с всплывающими подсказками (вместо ImGui::TableHeadersRow).
// keys — ключи подсказок HELP для каждой колонки; они отделены от отображаемого текста заголовков (так как текст меняется при переводе).
void headers_with_help(int columns, const char *const *keys);
// ---- Отдельное окно менеджера плейлистов (вызывается кнопкой «Плейлисты…» из MIDI-плеера)
inline bool &playlist_window_flag() { static bool f = false; return f; }
inline void request_playlist_window() { playlist_window_flag() = true; }
inline bool take_playlist_window_request() { const bool v = playlist_window_flag(); playlist_window_flag() = false; return v; }
// ---- Отдельное окно караоке (вызывается кнопкой «Караоке…» из MIDI-плеера)
inline bool &karaoke_window_flag() { static bool f = false; return f; }
inline void request_karaoke_window() { karaoke_window_flag() = true; }
inline bool take_karaoke_window_request() { const bool v = karaoke_window_flag(); karaoke_window_flag() = false; return v; }

} // namespace xgui
} // namespace ui

#endif // S_MU2000_UI_XG_UI_H
