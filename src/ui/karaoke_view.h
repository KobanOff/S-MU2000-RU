// license:BSD-3-Clause
//
// Окно караоке с интерфейсом S-MU2000.

#ifndef S_MU2000_UI_KARAOKE_VIEW_H
#define S_MU2000_UI_KARAOKE_VIEW_H

#pragma once

#include "lang.h"
#include "player.h"
#include "texts.h"
#include "xg_ui.h"

#include "imgui.h"
#include "imgui_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace ui {

class karaoke_view : public imgui_view
{
public:
	explicit karaoke_view(player &p) : m_play(p) {}

	const wchar_t *title() const override
	{
		if (get_lang() == lang::ja) return L"S-MU2000 カラオケ";
		if (get_lang() == lang::ru) return L"S-MU2000 Караоке";
		return L"S-MU2000 Karaoke";
	}
	int default_width() const override  { return 820; }
	int default_height() const override { return 480; }

	void draw(xg::model &, const xg_snapshot &, bridge &br) override
	{
		const ImGuiViewport *vp = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(vp->WorkPos);
		ImGui::SetNextWindowSize(vp->WorkSize);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		ImGui::Begin("karaoke_window", nullptr,
		             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
		ImGui::PopStyleVar();

		const float base_fs = ImGui::GetFontSize();
		const int cur_idx = m_play.current();
		const unsigned cur_rev = m_play.meta_revision();
		const std::string cur_name = m_play.name();
		const bool active = m_play.playing();
		const player::state st = m_play.status();

		if (cur_idx != m_cached_idx || cur_rev != m_cached_rev || cur_name != m_cached_name) {
			m_cached_idx = cur_idx;
			m_cached_rev = cur_rev;
			m_cached_name = cur_name;
			rebuild_lines();
			m_seek = 0.0f;
			m_dragging = false;
		}

		// ---- Верхняя панель управления воспроизведением, тоном, темпом и масштабом
		const auto list = m_play.list();
		if (st == player::state::paused) {
			if (ImGui::Button(UI_TEXT(ply_play, "Play"), ImVec2(base_fs * 4.2f, 0)))
				m_play.pause(false);
		} else if (active) {
			if (ImGui::Button(UI_TEXT(ply_pause, "Pause"), ImVec2(base_fs * 4.2f, 0)))
				m_play.pause(true);
		} else {
			ImGui::BeginDisabled(list.empty());
			if (ImGui::Button(UI_TEXT(ply_play, "Play"), ImVec2(base_fs * 4.2f, 0)))
				m_play.play(cur_idx >= 0 && cur_idx < int(list.size()) ? cur_idx : 0, br);
			ImGui::EndDisabled();
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(!active);
		if (ImGui::Button(UI_TEXT(ply_stop, "Stop"), ImVec2(base_fs * 3.8f, 0)))
			m_play.stop();
		ImGui::EndDisabled();

		// Тональность (Transpose -12..+12 полутонов)
		ImGui::SameLine();
		ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
		ImGui::SameLine();
		int tr = m_play.transpose();
		ImGui::Text("%s:", UI_TEXT(kar_transpose, "Key"));
		ImGui::SameLine();
		if (ImGui::SmallButton("-##tr")) m_play.set_transpose(tr - 1);
		ImGui::SameLine();
		ImGui::Text("%+d", tr);
		ImGui::SameLine();
		if (ImGui::SmallButton("+##tr")) m_play.set_transpose(tr + 1);
		if (tr != 0) {
			ImGui::SameLine();
			if (ImGui::SmallButton("0##tr")) m_play.set_transpose(0);
		}

		// Темп (Tempo 50%..200%)
		ImGui::SameLine();
		ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
		ImGui::SameLine();
		int pct = int(std::lround(m_play.tempo_scale() * 100.0f));
		ImGui::Text("%s:", UI_TEXT(kar_tempo, "Tempo"));
		ImGui::SameLine();
		if (ImGui::SmallButton("-##tmp")) m_play.set_tempo_scale(float(pct - 5) / 100.0f);
		ImGui::SameLine();
		ImGui::Text("%d%%", pct);
		ImGui::SameLine();
		if (ImGui::SmallButton("+##tmp")) m_play.set_tempo_scale(float(pct + 5) / 100.0f);
		if (pct != 100) {
			ImGui::SameLine();
			if (ImGui::SmallButton("100%##tmp")) m_play.set_tempo_scale(1.0f);
		}

		// Ручная коррекция размера шрифта поверх умного авторасчёта (60%..150%, 100% = авто)
		ImGui::SameLine();
		ImGui::SeparatorEx(ImGuiSeparatorFlags_Vertical);
		ImGui::SameLine();
		ImGui::Text("%s:", UI_TEXT(kar_font_size, "Size"));
		ImGui::SameLine();
		if (ImGui::SmallButton("-##fs")) m_user_zoom = std::max(0.6f, m_user_zoom - 0.1f);
		ImGui::SameLine();
		ImGui::Text("%d%%", int(std::lround(m_user_zoom * 100.0f)));
		ImGui::SameLine();
		if (ImGui::SmallButton("+##fs")) m_user_zoom = std::min(1.5f, m_user_zoom + 0.1f);
		if (std::abs(m_user_zoom - 1.0f) > 0.01f) {
			ImGui::SameLine();
			if (ImGui::SmallButton("100%##fs")) m_user_zoom = 1.0f;
		}
		// Вторая строка настроек: режим смены строк, количество строк и цветовая схема
		ImGui::SetNextItemWidth(base_fs * 11.5f);
		const std::string mode_items =
			std::string(UI_TEXT(kar_mode_page, "Pages")) + '\0' +
			UI_TEXT(kar_mode_scroll, "Scroll") + '\0';
		ImGui::Combo("##kar_mode", &m_display_mode, mode_items.c_str());

		ImGui::SameLine();
		ImGui::SetNextItemWidth(base_fs * 6.5f);
		const std::string lines_items =
			std::string(UI_TEXT(kar_lines_2, "2 lines")) + '\0' +
			UI_TEXT(kar_lines_4, "4 lines") + '\0' +
			UI_TEXT(kar_lines_6, "6 lines") + '\0';
		ImGui::Combo("##kar_lines", &m_lines_idx, lines_items.c_str());

		ImGui::SameLine();
		ImGui::SetNextItemWidth(base_fs * 10.5f);
		const std::string theme_items =
			std::string(UI_TEXT(kar_theme_lcd, "MU2000 LCD Green")) + '\0' +
			UI_TEXT(kar_theme_amber, "MU2000 Amber") + '\0' +
			UI_TEXT(kar_theme_classic, "Classic Blue") + '\0';
		ImGui::Combo("##kar_theme", &m_theme, theme_items.c_str());

		// Интерактивная полоса перемотки со временем
		const double len = m_play.length();
		const double pos = m_play.position();
		if (!m_dragging)
			m_seek = float(pos);
		char time_lbl[48];
		std::snprintf(time_lbl, sizeof(time_lbl), "%d:%02d / %d:%02d",
		              int(m_seek) / 60, int(m_seek) % 60, int(len) / 60, int(len) % 60);
		ImGui::BeginDisabled(!active || len <= 0);
		ImGui::SetNextItemWidth(-1);
		ImGui::SliderFloat("##kar_seek", &m_seek, 0.0f, float(len > 0 ? len : 1.0), time_lbl, ImGuiSliderFlags_AlwaysClamp);
		m_dragging = ImGui::IsItemActive();
		if (ImGui::IsItemDeactivatedAfterEdit())
			m_play.seek(double(m_seek));
		ImGui::EndDisabled();

		// ---- Область отрисовки караоке
		ImVec4 bg_col, idle_col, active_col, shadow_col;
		if (m_theme == 1) {
			bg_col     = ImVec4(0.08f, 0.07f, 0.06f, 1.0f);
			idle_col   = ImVec4(0.62f, 0.56f, 0.48f, 1.0f);
			active_col = ImVec4(1.00f, 0.72f, 0.18f, 1.0f);
			shadow_col = ImVec4(0.00f, 0.00f, 0.00f, 0.85f);
		} else if (m_theme == 2) {
			bg_col     = ImVec4(0.04f, 0.10f, 0.34f, 1.0f);
			idle_col   = ImVec4(0.92f, 0.94f, 1.00f, 1.0f);
			active_col = ImVec4(1.00f, 0.92f, 0.15f, 1.0f);
			shadow_col = ImVec4(0.00f, 0.00f, 0.08f, 0.90f);
		} else {
			bg_col     = ImVec4(0.06f, 0.08f, 0.07f, 1.0f);
			idle_col   = ImVec4(0.45f, 0.58f, 0.50f, 1.0f);
			active_col = ImVec4(0.24f, 0.96f, 0.48f, 1.0f);
			shadow_col = ImVec4(0.00f, 0.02f, 0.01f, 0.90f);
		}

		ImGui::PushStyleColor(ImGuiCol_ChildBg, bg_col);
		ImGui::BeginChild("##karaoke_canvas", ImVec2(0, 0), true, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
		ImGui::PopStyleColor();

		// Подстройка размера шрифта колёсиком мыши с зажатым Ctrl
		if (ImGui::IsWindowHovered() && ImGui::GetIO().KeyCtrl && ImGui::GetIO().MouseWheel != 0.0f) {
			m_user_zoom = std::clamp(m_user_zoom + ImGui::GetIO().MouseWheel * 0.1f, 0.6f, 1.5f);
		}

		// Умный расчёт масштаба шрифта под текущие размеры окна и количество строк (работает от маленького окна до 4K+)
		const ImVec2 avail = ImGui::GetContentRegionAvail();
		const int page_size = (m_lines_idx == 0) ? 2 : (m_lines_idx == 2 ? 6 : 4);
		const float base_line_h = std::max(12.0f, ImGui::GetTextLineHeightWithSpacing());
		const float h_fit = (avail.y * 0.72f) / (float(page_size) * base_line_h * 1.35f);
		const float w_fit = (avail.x * 0.88f) / std::max(260.0f, m_max_line_base_w);
		const float auto_scale = std::clamp(std::min(h_fit, w_fit), 0.7f, 12.0f);
		const float final_scale = std::clamp(auto_scale * m_user_zoom, 0.5f, 18.0f);

		ImGui::SetWindowFontScale(final_scale);

		if (m_lines.empty()) {
			const char *empty_msg = active
				? UI_TEXT(kar_no_lyrics, "No karaoke lyrics in this file")
				: UI_TEXT(ply_idle, "Nothing is playing");
			const ImVec2 ts = ImGui::CalcTextSize(empty_msg);
			ImGui::SetCursorPos(ImVec2(std::max(12.0f, (avail.x - ts.x) * 0.5f),
			                           std::max(12.0f, (avail.y - ts.y) * 0.5f)));
			ImGui::TextColored(idle_col, "%s", empty_msg);
		} else {
			draw_lyrics_canvas(pos, active, page_size, idle_col, active_col, shadow_col, br);
		}

		ImGui::SetWindowFontScale(1.0f);
		ImGui::EndChild();
		ImGui::End();
	}

private:
	struct syllable_view {
		double start = 0.0;
		double end = 0.0;
		std::string text;
	};

	struct lyric_line {
		double start = 0.0;
		double end = 0.0;
		bool new_page = false;
		std::string full_text;
		std::vector<syllable_view> syllables;
	};

	// Перестраивает список строк и вычисляет ширину самой длинной строки при масштабе 1.0 для умного авторазмера шрифта
	void rebuild_lines()
	{
		m_lines.clear();
		m_headers.clear();
		m_max_line_base_w = 260.0f;
		m_meta = m_play.meta();
		m_headers = m_meta.kar_headers;
		if (m_meta.lyrics.empty())
			return;

		const size_t n = m_meta.lyrics.size();
		lyric_line cur_line;

		auto flush_line = [&]() {
			if (!cur_line.syllables.empty()) {
				cur_line.start = cur_line.syllables.front().start;
				cur_line.end = cur_line.syllables.back().end;
				const float w = ImGui::CalcTextSize(cur_line.full_text.c_str()).x;
				if (w > m_max_line_base_w)
					m_max_line_base_w = w;
				m_lines.push_back(std::move(cur_line));
				cur_line = lyric_line{};
			}
		};

		for (size_t i = 0; i < n; i++) {
			const auto &s = m_meta.lyrics[i];
			const double next_t = (i + 1 < n) ? m_meta.lyrics[i + 1].time : (s.time + 1.5);
			const double dur = std::clamp(next_t - s.time, 0.08, 2.5);

			const bool auto_wrap = (cur_line.full_text.size() > 54 && !s.text.empty() && s.text[0] == ' ');
			if ((s.new_line || s.clear_screen || auto_wrap) && !cur_line.syllables.empty())
				flush_line();

			if (s.clear_screen)
				cur_line.new_page = true;

			std::string txt = s.text;
			if (cur_line.syllables.empty()) {
				size_t p = 0;
				while (p < txt.size() && txt[p] == ' ') p++;
				if (p > 0) txt.erase(0, p);
			}
			if (txt.empty())
				continue;

			cur_line.syllables.push_back({ s.time, s.time + dur, txt });
			cur_line.full_text += txt;
		}
		flush_line();
	}

	// Отрисовывает текст караоке в режиме страниц или с плавным опережающим обновлением строк
	void draw_lyrics_canvas(double pos, bool active, int page_size,
	                        const ImVec4 &idle_col, const ImVec4 &active_col,
	                        const ImVec4 &shadow_col, bridge &)
	{
		int active_line = 0;
		for (int i = 0; i < int(m_lines.size()); i++) {
			if (pos >= m_lines[size_t(i)].start)
				active_line = i;
			else
				break;
		}

		// Определяем, нужно ли показать 4 кружочка отсчёта:
		// 1) перед самой первой вокальной строкой песни (всегда, независимо от длины вступления);
		// 2) после инструментального соло или паузы длиннее 3.0 секунд.
		double next_vocal_start = -1.0;
		if (active && !m_lines.empty()) {
			if (pos < m_lines[0].start) {
				next_vocal_start = m_lines[0].start;
			} else if (active_line + 1 < int(m_lines.size())) {
				const double gap = m_lines[size_t(active_line + 1)].start - m_lines[size_t(active_line)].end;
				if (gap >= 3.0 && pos >= m_lines[size_t(active_line)].end + 0.35)
					next_vocal_start = m_lines[size_t(active_line + 1)].start;
			}
		}

		const float line_h = ImGui::GetTextLineHeightWithSpacing() * 1.35f;
		const ImVec2 avail = ImGui::GetContentRegionAvail();
		const float total_h = float(page_size) * line_h;
		const float start_y = std::max(16.0f, (avail.y - total_h) * 0.50f);

		if (next_vocal_start > pos)
			draw_lead_in(pos, next_vocal_start, avail.x, start_y - line_h * 0.85f, active_col);

		if (m_display_mode == 0) {
			// Режим «Страницы»: классическая постраничная смена с ранним перелистыванием последней строки
			int top_line = (active_line / page_size) * page_size;
			if (active_line % page_size >= page_size - 1 && top_line + page_size < int(m_lines.size()))
				top_line += page_size - 1;

			for (int row = 0; row < page_size; row++) {
				const int idx = top_line + row;
				if (idx >= int(m_lines.size()))
					break;
				draw_single_line(m_lines[size_t(idx)], pos, active, avail.x,
				                 start_y + float(row) * line_h, idle_col, active_col, shadow_col);
			}
		} else {
			// Режим «Построчно» (телесуфлёр со сдвигом вверх):
			// строки всегда идут строго по порядку сверху вниз; как только строка допета,
			// весь блок плавно сдвигается на 1 строку вверх, открывая следующую фразу снизу.
			const int total_lines = int(m_lines.size());
			int top_line = active_line;
			if (top_line > 0 && pos < m_lines[size_t(active_line)].start + 0.25)
				top_line = active_line - 1;
			if (total_lines > page_size && top_line > total_lines - page_size)
				top_line = total_lines - page_size;

			for (int row = 0; row < page_size; row++) {
				const int idx = top_line + row;
				if (idx >= total_lines)
					break;
				draw_single_line(m_lines[size_t(idx)], pos, active, avail.x,
				                 start_y + float(row) * line_h, idle_col, active_col, shadow_col);
			}
		}
	}

	// Рисует 4 кружочка обратного отсчёта (4 доли такта) перед вступлением вокала
	void draw_lead_in(double pos, double target_start, float avail_w, float y, const ImVec4 &col)
	{
		int bar = 1, beat = 1;
		double bpm = 120.0;
		m_meta.bar_beat(pos, bar, beat, bpm);
		const double beat_sec = 60.0 / std::max(30.0, bpm);
		const double rem = target_start - pos;
		if (rem <= 0.0 || rem > beat_sec * 4.5)
			return;

		const int dots_left = std::clamp(int(std::ceil(rem / beat_sec)), 1, 4);
		ImDrawList *dl = ImGui::GetWindowDrawList();
		const ImVec2 win_pos = ImGui::GetWindowPos();
		const float r = ImGui::GetFontSize() * 0.24f;
		const float step = r * 3.4f;
		const float cx0 = win_pos.x + (avail_w - step * 3.0f) * 0.5f;
		const float cy = win_pos.y + std::max(8.0f, y) + r;

		const ImU32 c_on = ImGui::ColorConvertFloat4ToU32(col);
		const ImU32 c_off = ImGui::ColorConvertFloat4ToU32(ImVec4(col.x, col.y, col.z, 0.22f));
		for (int i = 0; i < 4; i++) {
			const bool lit = (4 - i) <= dots_left;
			dl->AddCircleFilled(ImVec2(cx0 + float(i) * step, cy), r, lit ? c_on : c_off);
		}
	}

	// Отрисовывает одну строку с тенью, плавной послоговой заливкой и перемоткой по клику на слог
	void draw_single_line(const lyric_line &line, double pos, bool active,
	                      float avail_w, float y,
	                      const ImVec4 &idle_col, const ImVec4 &active_col,
	                      const ImVec4 &shadow_col)
	{
		float total_w = 0.0f;
		for (const auto &syl : line.syllables)
			total_w += ImGui::CalcTextSize(syl.text.c_str()).x;

		float x = std::max(16.0f, (avail_w - total_w) * 0.5f);
		ImDrawList *dl = ImGui::GetWindowDrawList();
		const ImVec2 win_pos = ImGui::GetWindowPos();
		const float text_h = ImGui::GetTextLineHeight();
		const float shadow_off = std::max(1.5f, ImGui::GetFontSize() * 0.06f);

		const ImU32 u_shadow = ImGui::ColorConvertFloat4ToU32(shadow_col);
		const ImU32 u_idle   = ImGui::ColorConvertFloat4ToU32(idle_col);
		const ImU32 u_active = ImGui::ColorConvertFloat4ToU32(active_col);

		for (size_t i = 0; i < line.syllables.size(); i++) {
			const auto &syl = line.syllables[i];
			const float w = ImGui::CalcTextSize(syl.text.c_str()).x;
			const ImVec2 p(win_pos.x + x, win_pos.y + y);

			dl->AddText(ImVec2(p.x + shadow_off, p.y + shadow_off), u_shadow, syl.text.c_str());
			dl->AddText(p, u_idle, syl.text.c_str());

			float fill = 0.0f;
			if (active) {
				if (pos >= syl.end) {
					fill = 1.0f;
				} else if (pos > syl.start) {
					const double span = std::max(0.01, syl.end - syl.start);
					fill = float(std::clamp((pos - syl.start) / span, 0.0, 1.0));
				}
			}

			if (fill > 0.0f) {
				dl->PushClipRect(ImVec2(p.x - 1.0f, p.y - 2.0f),
				                 ImVec2(p.x + w * fill + 1.0f, p.y + text_h + 2.0f), true);
				dl->AddText(p, u_active, syl.text.c_str());
				dl->PopClipRect();
			}

			ImGui::SetCursorPos(ImVec2(x, y));
			ImGui::PushID(int(i) + int(syl.start * 1000.0));
			if (ImGui::InvisibleButton("##syl", ImVec2(std::max(4.0f, w), text_h))) {
				if (active)
					m_play.seek(syl.start);
			}
			if (ImGui::IsItemHovered() && active)
				ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
			ImGui::PopID();

			x += w;
		}
	}

	player &m_play;
	int m_cached_idx = -2;
	unsigned m_cached_rev = 0;
	std::string m_cached_name;
	smf::song_meta m_meta;
	std::vector<std::string> m_headers;
	std::vector<lyric_line> m_lines;

	float m_max_line_base_w = 260.0f;
	float m_user_zoom = 1.0f;
	int m_display_mode = 1; // По умолчанию: опережающая построчная замена без резких скачков
	int m_lines_idx = 1;    // 4 строки
	int m_theme = 0;        // MU2000 LCD Green
	float m_seek = 0.0f;
	bool m_dragging = false;
};

} // namespace ui

#endif // S_MU2000_UI_KARAOKE_VIEW_H
