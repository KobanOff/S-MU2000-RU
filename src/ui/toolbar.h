// license:BSD-3-Clause
//
// Полоса кнопок в верхней части окна, нажимаемых мышью.
//
// Список или редактор можно открыть и горячими клавишами (F3, F2), но
// некоторые DAW перехватывают F3 под свои команды, поэтому в плагине
// открыть окно с клавиатуры удаётся не всегда. Эта панель служит
// универсальным способом открыть нужное окно мышью.
//
// Панель добавляется поверх изображения основного модуля (`panel::set_top_inset`).
// Само изображение занимает всю область 1000 × 385 без свободных полей,
// поэтому наложение поверх скрыло бы часть интерфейса.
//
// Отрисовка и проверка нажатий связаны через прямоугольники, которые
// запоминает paint() и проверяет hit(), поэтому расчёты размеров текста
// никогда не расходятся с зоной клика.

#ifndef S_MU2000_UI_TOOLBAR_H
#define S_MU2000_UI_TOOLBAR_H

#pragma once

#include <string>
#include <vector>

#include "compat/gdi.h"
#include "ui/draw_imgui.h"
#include "ui/texts.h"

namespace ui {

// Элемент панели инструментов. `id` задаётся на стороне окна (возвращается при нажатии)
struct tool_item {
	std::string label;
	int id = 0;
};

// Идентификаторы окон, открываемых кнопками панели. Единый словарь для gui.exe,
// Mac GUI, --shot и плагинов: каждая отрисовка строит панель из window_bar_items()
// и обрабатывает нажатия по этим кодам.
enum bar_window {
	BAR_LIST = 0,     // Список (List)
	BAR_EDITOR = 1,   // Редактор (Editor)
	BAR_FX = 2,       // Настройки эффектов (Effects)
	BAR_SHAPES = 3,   // Тембры партий (Voices)
	BAR_MASTER = 4,   // Мастер-секция (Master)
	BAR_SAMPLING = 5, // Семплирование (Sampling)
	BAR_PLAYER = 6,   // MIDI-плеер (только для standalone GUI, в плагине не выводится)
	BAR_SETTINGS = 8, // Настройки устройства и эмуляции
	BAR_BOARD = 7,    // Плата расширения (в GUI и в окне плагина, задача #221)
	BAR_KEYBOARD = 9, // Окно виртуальной клавиатуры (только для GUI, задача #212)
};

// Набор кнопок панели в едином порядке и с едиными идентификаторами.
// Подписи берутся из таблицы локализации (bar_list и др.), поэтому
// параметр --lang применяется и к верхней панели.
inline std::vector<tool_item> window_bar_items(bool with_player = false, bool with_boards = false)
{
	std::vector<tool_item> items = { { UI_TEXT(bar_list, "List"), BAR_LIST },
	         { UI_TEXT(bar_editor, "Editor"), BAR_EDITOR },
	         { UI_TEXT(bar_shapes, "Voices"), BAR_SHAPES },
	         { UI_TEXT(bar_fx, "Effects"), BAR_FX },
	         { UI_TEXT(bar_master, "Master"), BAR_MASTER },
	         { UI_TEXT(bar_sampling, "Sampling"), BAR_SAMPLING } };
	// Окна только для standalone GUI: MIDI-плеер, клавиатура. Плата расширения есть и в плагине (задача #221)
	if (with_player || with_boards)
		items.push_back({ UI_TEXT(bar_board, "Boards"), BAR_BOARD });
	if (with_player) {
		items.push_back({ UI_TEXT(bar_player, "Player"), BAR_PLAYER });
		items.push_back({ UI_TEXT(bar_keyboard, "Keyboard"), BAR_KEYBOARD });
		items.push_back({ UI_TEXT(settings_title, "Settings..."), BAR_SETTINGS });
	}
	return items;
}

class pc_window; // ui/pc_window.h

// Возвращает указатель на дочернее окно по идентификатору кнопки панели
inline pc_window *window_for_kind(int kind, pc_window &list, pc_window &editor,
                                  pc_window &fx, pc_window &shapes, pc_window &master,
                                  pc_window &sampling)
{
	switch (kind) {
	case BAR_EDITOR:   return &editor;
	case BAR_FX:       return &fx;
	case BAR_SHAPES:   return &shapes;
	case BAR_MASTER:   return &master;
	case BAR_SAMPLING: return &sampling;
	default:           return &list;
	}
}

class toolbar
{
public:
	static constexpr int HEIGHT = 26; // Высота панели в пикселях

	void set_items(std::vector<tool_item> items) { m_items = std::move(items); }
	bool empty() const { return m_items.empty(); }

	// Возвращает `id` кнопки под курсором (или -1, если курсор вне кнопок).
	// Использует прямоугольники, сохранённые при отрисовке в paint();
	// до первого кадра использует приблизительный расчёт ширины.
	int hit(int x, int y) const
	{
		if (m_items.empty() || y < 0 || y >= HEIGHT)
			return -1;
		if (m_rects.size() == m_items.size()) {
			for (size_t i = 0; i < m_items.size(); i++)
				if (x >= m_rects[i].left && x < m_rects[i].right)
					return m_items[i].id;
			return -1;
		}
		int left = PAD;
		for (const tool_item &it : m_items) {
			const int w = width_guess(it.label);
			if (x >= left && x < left + w)
				return it.id;
			left += w + GAP;
		}
		return -1;
	}

	// Запоминает нажатую в данный момент кнопку для визуальной подсветки
	void set_down(int id) { m_down = id; }
	int  down() const { return m_down; }

	// Отрисовывает панель кнопок. Ширина измеряется по реальному шрифту,
	// а области клика сохраняются в m_rects для hit().
	// px — базовый кегль шрифта (для японского языка корректируется в label_px()).
	void paint(ImDrawList *dl, int w, ImFont *font, float px) const
	{
		if (m_items.empty())
			return;
		px = label_px(px);
		im::fill(dl, ImVec2(0, 0), ImVec2(float(w), float(HEIGHT)), BAR_BG);
		im::line(dl, ImVec2(0, float(HEIGHT - 1)), ImVec2(float(w), float(HEIGHT - 1)),
		         BAR_EDGE, 1.0f);

		float left = float(PAD);
		m_rects.clear();
		for (const tool_item &it : m_items) {
			const ImVec2 ts = font ? font->CalcTextSizeA(px, FLT_MAX, 0.0f, it.label.c_str())
			                        : ImVec2(0, 0);
			const float bw = ts.x + SIDE * 2.0f;
			const bool down = it.id == m_down;
			const ImVec2 pos(left, 3.0f), size(bw, float(HEIGHT) - 7.0f);
			im::fill(dl, pos, size, down ? BTN_DOWN : BTN_BG);
			im::line(dl, pos, ImVec2(pos.x + size.x, pos.y), BTN_EDGE, 1.0f);
			im::line(dl, ImVec2(pos.x, pos.y + size.y), ImVec2(pos.x + size.x, pos.y + size.y),
			         BTN_EDGE, 1.0f);
			im::line(dl, pos, ImVec2(pos.x, pos.y + size.y), BTN_EDGE, 1.0f);
			im::line(dl, ImVec2(pos.x + size.x, pos.y), ImVec2(pos.x + size.x, pos.y + size.y),
			         BTN_EDGE, 1.0f);
			im::text_in(dl, pos, size, it.label.c_str(), TEXT, font, px,
			            true, true, false);
			m_rects.push_back(RECT{ int(left), 3, int(left + bw), HEIGHT - 4 });
			left += bw + GAP;
		}
	}

private:
	static constexpr int PAD = 8;     // Левый отступ панели
	static constexpr int GAP = 6;     // Зазор между кнопками
	static constexpr int SIDE = 11;   // Горизонтальные отступы текста внутри кнопки
	static constexpr int CHAR_W = 13; // Приблизительная ширина широкого символа до первого кадра

	// В Windows размер шрифта панели корректируется под язык интерфейса;
	// на остальных платформах используется точное значение 13 px.
	static float label_px(float latin_px)
	{
#ifdef _WIN32
		return get_lang() == lang::ja ? latin_px * (16.5f / 13.0f)
		                              : latin_px * (14.5f / 13.0f);
#else
		return latin_px;
#endif
	}

	static constexpr COLORREF BAR_BG   = RGB(0x1c, 0x1c, 0x20);
	static constexpr COLORREF BAR_EDGE = RGB(0x38, 0x38, 0x40);
	static constexpr COLORREF BTN_BG   = RGB(0x2c, 0x2c, 0x33);
	static constexpr COLORREF BTN_DOWN = RGB(0x4a, 0x4a, 0x56);
	static constexpr COLORREF BTN_EDGE = RGB(0x50, 0x50, 0x5c);
	static constexpr COLORREF TEXT     = RGB(0xe0, 0xe0, 0xe6);

	// Предварительная оценка ширины кнопки по количеству символов UTF-8 до первой отрисовки
	static int width_guess(const std::string &s)
	{
		int n = 0;
		for (size_t i = 0; i < s.size();) {
			const unsigned char c = static_cast<unsigned char>(s[i]);
			if (c < 0x80)      { n += 1; i += 1; }
			else if (c < 0xe0) { n += 2; i += 2; }
			else if (c < 0xf0) { n += 2; i += 3; }
			else               { n += 2; i += 4; }
		}
		return SIDE * 2 + n * CHAR_W / 2;
	}

	std::vector<tool_item> m_items;
	mutable std::vector<RECT> m_rects; // Прямоугольники кнопок, сохранённые в paint()
	int m_down = -1;
};

} // namespace ui

#endif // S_MU2000_UI_TOOLBAR_H
