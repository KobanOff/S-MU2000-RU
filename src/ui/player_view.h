// license:BSD-3-Clause
//
// Окно MIDI-плеера (issue #124). Список композиций, воспроизведение, пауза, переключение треков, повтор и перемотка.
// Внутреннюю логику хранит ui::player (player.h). Этот файл отвечает только за отрисовку и передачу команд.
// Окно только для отдельного GUI (в VST3-плагине отсутствует, так как воспроизведением управляет DAW).
// Реализовано целиком в заголовочном файле, чтобы не линковаться вместе с общими окнами ПК (PC_SRCS).
#ifndef S_MU2000_UI_PLAYER_VIEW_H
#define S_MU2000_UI_PLAYER_VIEW_H

#pragma once

#include "lang.h"
#include "player.h"
#include "playlist.h"
#include "texts.h"
#include "xg_ui.h"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace ui {

class player_view : public imgui_view
{
public:
	explicit player_view(player &p) : m_play(p) {}

	const wchar_t *title() const override
	{
		return get_lang() == lang::ja ? L"S-MU2000 MIDI プレイヤー" : L"S-MU2000 MIDI Player";
	}
	int default_width() const override  { return 640; }
	int default_height() const override { return 520; }

	void draw(xg::model &, const xg_snapshot &, bridge &br) override
	{
		// Файлы, выбранные в диалоговом окне (любое количество треков)
		std::vector<std::string> picked;
		if (xgui::take_midi_paths(picked))
			add_all(picked, br);

		const ImGuiViewport *vp = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(vp->WorkPos);
		ImGui::SetNextWindowSize(vp->WorkSize);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
		ImGui::Begin("midi_player", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		                                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
		ImGui::PopStyleVar();
		const float fs = ImGui::GetFontSize();
		const std::vector<player::entry> list = m_play.list();
		const int cur = m_play.current();
		const player::state st = m_play.status();
		const bool active = m_play.playing();

		// ---- Текущая композиция
		if (m_selected >= int(list.size()))
			m_selected = list.empty() ? -1 : int(list.size()) - 1;
		if (active && cur >= 0 && cur < int(list.size()))
			m_selected = cur;
		const int shown_idx = active ? cur : (m_selected >= 0 ? m_selected : cur);
		if (!active && shown_idx >= 0 && shown_idx != cur)
			m_play.select(shown_idx);
		
		if (shown_idx >= 0 && shown_idx < int(list.size())) {
			const player::entry &e = list[size_t(shown_idx)];
			ImGui::TextUnformatted(e.title.empty() ? e.name.c_str() : e.title.c_str());
			if (!e.title.empty()) {
				ImGui::SameLine();
				ImGui::TextDisabled("%s", e.name.c_str());
			}
			if (!active) {
				ImGui::SameLine();
				ImGui::TextDisabled("(%s)", UI_TEXT(ply_idle, "Nothing is playing"));
			}
		} else {
			ImGui::TextDisabled("%s", UI_TEXT(ply_idle, "Nothing is playing"));
		}

		// ---- Кнопки управления
		ImGui::BeginDisabled(list.empty());
		if (ImGui::Button(UI_TEXT(ply_prev, "Prev"), ImVec2(fs * 3.5f, 0))) {
			if (active) {
				m_play.prev();
			} else if (!list.empty()) {
				const int base = (m_selected >= 0) ? m_selected : (cur >= 0 ? cur : 0);
				m_selected = (base - 1 + int(list.size())) % int(list.size());
			}
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		if (st == player::state::paused) {
			if (ImGui::Button(UI_TEXT(ply_play, "Play"), ImVec2(fs * 4.5f, 0)))
				m_play.pause(false);
		} else if (active) {
			if (ImGui::Button(UI_TEXT(ply_pause, "Pause"), ImVec2(fs * 4.5f, 0)))
				m_play.pause(true);
		} else {
			ImGui::BeginDisabled(list.empty());
			if (ImGui::Button(UI_TEXT(ply_play, "Play"), ImVec2(fs * 4.5f, 0))) {
				const int start_idx = (m_selected >= 0 && m_selected < int(list.size()))
					? m_selected
					: (cur >= 0 && cur < int(list.size()) ? cur : 0);
				m_play.play(start_idx, br);
			}
			ImGui::EndDisabled();
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(!active);
		if (ImGui::Button(UI_TEXT(ply_stop, "Stop"), ImVec2(fs * 3.5f, 0)))
			m_play.stop();
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(list.empty());
		if (ImGui::Button(UI_TEXT(ply_next, "Next"), ImVec2(fs * 3.5f, 0))) {
			if (active) {
				m_play.next();
			} else if (!list.empty()) {
				const int base = (m_selected >= 0) ? m_selected : (cur >= 0 ? cur : -1);
				m_selected = (base + 1) % int(list.size());
			}
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::SetNextItemWidth(fs * 9);
		int mode = int(m_play.loop());
		const std::string modes = std::string(UI_TEXT(ply_loop_none, "No loop")) + '\0' + UI_TEXT(ply_loop_all, "Loop the list") + '\0' +
		                          UI_TEXT(ply_loop_one, "Loop one song") + '\0' + UI_TEXT(ply_loop_shuffle, "Shuffle") + '\0';
		if (ImGui::Combo("##loop", &mode, modes.c_str()))
			m_play.set_loop(player::loop_mode(mode));
		if (ImGui::IsItemHovered())
			ImGui::SetTooltip("%s", UI_TEXT(ply_loop_tip, "No loop: play the list once and stop. Loop the list: start again from the top. Loop one song: repeat the current song. Shuffle: play the list in a random order, shuffled again each time round."));

		// ---- Позиция. Перемотка срабатывает при отпускании (во время перетаскивания не перематывает, так как при каждом прыжке заново догоняются MIDI-настройки)
		const double len = m_play.length();
		const double pos = m_play.position();
		if (!m_dragging)
			m_seek = float(pos);
		char label[48];
		std::snprintf(label, sizeof(label), "%d:%02d / %d:%02d", int(m_seek) / 60, int(m_seek) % 60, int(len) / 60, int(len) % 60);
		ImGui::BeginDisabled(!active || len <= 0);
		ImGui::SetNextItemWidth(-1);
		ImGui::SliderFloat("##seek", &m_seek, 0.0f, float(len > 0 ? len : 1.0), label, ImGuiSliderFlags_AlwaysClamp);
		m_dragging = ImGui::IsItemActive();
		if (ImGui::IsItemDeactivatedAfterEdit())
			m_play.seek(double(m_seek));
		ImGui::EndDisabled();

		// ---- Такт · Доля · Темп
		int bar = 1, beat = 1;
		double bpm = 120;
		if (m_play.beat(bar, beat, bpm)) {
			ImGui::Text(UI_TEXT(ply_beat_fmt, "Bar %d  Beat %d   Tempo %.1f"), bar, beat, bpm);
			if (st == player::state::chasing) {
				ImGui::SameLine();
				ImGui::TextColored(ImVec4(1.0f, 0.8f, 0.4f, 1.0f), "%s", UI_TEXT(ply_chasing, "catching up the settings..."));
			} else if (st == player::state::paused) {
				ImGui::SameLine();
				ImGui::TextDisabled("%s", UI_TEXT(ply_paused, "paused"));
			}
		} else {
			ImGui::TextDisabled("%s", " ");
		}
		ImGui::Separator();

		// ---- Список. Двойной клик для воспроизведения. Поддерживаются изменение ширины колонок, автоподбор и сортировка. Кнопка × удаляет трек
		const float foot = ImGui::GetFrameHeightWithSpacing() * 2.0f + (m_note.empty() ? 0.0f : ImGui::GetTextLineHeightWithSpacing());
		int remove = -1, play_now = -1, move_from = -1, move_to = -1;
		const char *fmt_header = get_lang() == lang::ja ? "形式" : (get_lang() == lang::ru ? "Формат" : "Format");
		const char *fit_label = get_lang() == lang::ja ? "列幅を自動調整" : (get_lang() == lang::ru ? "Автоширина колонок" : "Auto-fit columns");

		constexpr ImGuiTableFlags table_flags =
			ImGuiTableFlags_RowBg |
			ImGuiTableFlags_ScrollY |
			ImGuiTableFlags_BordersInnerV |
			ImGuiTableFlags_Resizable |
			ImGuiTableFlags_Sortable |
			ImGuiTableFlags_SortTristate;

		if (ImGui::BeginTable("playlist", 5, table_flags, ImVec2(0, -foot))) {
			ImGui::TableSetupScrollFreeze(0, 1);
			ImGui::TableSetupColumn("#", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_DefaultSort, fs * 2.2f);
			ImGui::TableSetupColumn(UI_TEXT(ply_col_song, "Song"), ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn(fmt_header, ImGuiTableColumnFlags_WidthFixed, fs * 3.8f);
			ImGui::TableSetupColumn(UI_TEXT(ply_col_len, "Length"), ImGuiTableColumnFlags_WidthFixed, fs * 4.2f);
			ImGui::TableSetupColumn("##x", ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize | ImGuiTableColumnFlags_NoSort, fs * 1.6f);

			if (m_auto_fit_col >= 0 && m_auto_fit_col < 4) {
				const float w = calc_column_auto_width(m_auto_fit_col, list, fmt_header, fs);
				ImGui::TableSetColumnWidth(m_auto_fit_col, w);
				m_auto_fit_col = -1;
			}
			if (m_auto_fit_all) {
				for (int col = 0; col < 4; col++) {
					const float w = calc_column_auto_width(col, list, fmt_header, fs);
					ImGui::TableSetColumnWidth(col, w);
				}
				m_auto_fit_all = false;
			}

			ImGui::TableHeadersRow();

			// Двойной клик по границе колонки (разделителю в шапке таблицы)
			if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
				const ImVec2 mouse = ImGui::GetMousePos();
				const float hdr_min_y = ImGui::GetItemRectMin().y;
				const float hdr_max_y = ImGui::GetItemRectMax().y;
				if (mouse.y >= hdr_min_y && mouse.y <= hdr_max_y) {
					const float tbl_x = ImGui::GetWindowPos().x;
					float edge_x = tbl_x;
					for (int col = 0; col < 4; col++) {
						edge_x += ImGui::GetColumnWidth(col);
						if (std::abs(mouse.x - edge_x) <= 6.0f) {
							m_auto_fit_col = col;
							break;
						}
					}
				}
			}

			if (ImGui::BeginPopupContextItem("playlist_hdr_ctx")) {
				if (ImGui::MenuItem(fit_label))
					m_auto_fit_all = true;
				ImGui::EndPopup();
			}

			if (ImGuiTableSortSpecs *sort_specs = ImGui::TableGetSortSpecs()) {
				if (sort_specs->SpecsDirty) {
					if (sort_specs->SpecsCount > 0) {
						const ImGuiTableColumnSortSpecs &s = sort_specs->Specs[0];
						const bool asc = (s.SortDirection == ImGuiSortDirection_Ascending);
						m_play.sort_by(int(s.ColumnIndex), asc);
					} else {
						m_play.sort_by(0, true);
					}
					sort_specs->SpecsDirty = false;
				}
			}

			for (int i = 0; i < int(list.size()); i++) {
				const player::entry &e = list[size_t(i)];
				ImGui::PushID(i);
				ImGui::TableNextRow();

				// 0: #
				ImGui::TableNextColumn();
				char num[16];
				std::snprintf(num, sizeof(num), "%d", i + 1);
				const bool is_cur = (i == shown_idx);
				if (ImGui::Selectable(num, is_cur, ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap |
				                                   ImGuiSelectableFlags_AllowDoubleClick)) {
					m_selected = i;
					if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left))
						play_now = i;
				}
				if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceAllowNullID)) {
					ImGui::SetDragDropPayload("smu_song", &i, sizeof(i));
					ImGui::TextUnformatted(e.title.empty() ? e.name.c_str() : e.title.c_str());
					ImGui::EndDragDropSource();
				}
				if (ImGui::BeginDragDropTarget()) {
					if (const ImGuiPayload *pl = ImGui::AcceptDragDropPayload("smu_song")) {
						move_from = *static_cast<const int *>(pl->Data);
						move_to = i;
					}
					ImGui::EndDragDropTarget();
				}

				// 1: Композиция
				ImGui::TableNextColumn();
				const char *song_txt = e.title.empty() ? e.name.c_str() : e.title.c_str();
				if (is_cur && active)
					ImGui::TextColored(ImVec4(0.55f, 0.85f, 1.0f, 1.0f), "%s", song_txt);
				else
					ImGui::TextUnformatted(song_txt);
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("%s", e.path.c_str());

				// 2: Формат
				ImGui::TableNextColumn();
				ImGui::TextUnformatted(e.format.empty() ? "GM" : e.format.c_str());

				// 3: Длительность
				ImGui::TableNextColumn();
				ImGui::Text("%d:%02d", int(e.length) / 60, int(e.length) % 60);

				// 4: Удалить
				ImGui::TableNextColumn();
				if (ImGui::SmallButton("x"))
					remove = i;
				ImGui::PopID();
			}
			ImGui::EndTable();
		}
		if (play_now >= 0)
			m_play.play(play_now, br);
		if (move_from >= 0 && move_to >= 0)
			m_play.move(move_from, move_to);
		if (remove >= 0)
			m_play.remove(remove);

		// ---- Добавление, очистка и управление плейлистами
		if (xgui::file_dialogs() && xgui::midi_dialog()) {
			if (ImGui::Button(UI_TEXT(ply_add, "Add files...")))
				xgui::ask_open_midi();
			ImGui::SameLine();
		}
		ImGui::BeginDisabled(list.empty());
		if (ImGui::Button(UI_TEXT(ply_clear, "Clear the list")))
			m_play.clear();
		ImGui::EndDisabled();
		ImGui::SameLine();
			// Вызов отдельного окна менеджера плейлистов (вместо встроенного попапа)
		 	if (ImGui::Button(UI_TEXT(ply_mgr_btn, "Playlists...")))
 		xgui::request_playlist_window();
				ImGui::SameLine();
		if (ImGui::Button(UI_TEXT(ply_karaoke_btn, "Karaoke...")))
			xgui::request_karaoke_window();

		// Добавление по введённому пути (работает даже там, где нет системного окна выбора файлов)
		ImGui::SetNextItemWidth(-fs * 5);
		const bool enter = ImGui::InputTextWithHint("##path", UI_TEXT(ply_path, "Path of a MIDI file"), m_path, sizeof(m_path),
		                                            ImGuiInputTextFlags_EnterReturnsTrue);
		ImGui::SameLine();
		if ((ImGui::Button(UI_TEXT(ply_add_path, "Add")) || enter) && m_path[0]) {
			add_all({ std::string(m_path) }, br);
			if (m_note.empty())
				m_path[0] = 0;
		}
		if (!m_note.empty())
			ImGui::TextColored(ImVec4(1.0f, 0.55f, 0.45f, 1.0f), "%s", m_note.c_str());

		ImGui::End();
	}

private:
	static bool is_midi_ext(const std::filesystem::path &p)
	{
		std::string ext = smu2000::path_to_ansi(p.extension());
		for (char &c : ext)
			if (c >= 'A' && c <= 'Z')
				c = char(c - 'A' + 'a');
		return ext == ".mid" || ext == ".midi" || ext == ".kar" || ext == ".rmi";
	}

	void refresh_saved_playlists()
	{
		m_saved_names = playlist::list_saved();
		if (!m_active_playlist.empty()) {
			if (std::find(m_saved_names.begin(), m_saved_names.end(), m_active_playlist) == m_saved_names.end())
				m_active_playlist.clear();
		}
	}

	void load_manager_items()
	{
		m_mgr_items.clear();
		m_mgr_sel = -1;
		if (m_active_playlist.empty()) {
			m_mgr_items = m_play.paths();
		} else {
			const std::string p = playlist::named_path(m_active_playlist);
			if (!p.empty())
				m_mgr_items = playlist::read(p);
		}
	}

	void save_manager_items()
	{
		if (m_active_playlist.empty())
			return;
		const std::string p = playlist::named_path(m_active_playlist);
		if (!p.empty())
			playlist::write(p, m_mgr_items);
	}

	void refresh_browser()
	{
		m_browser_dirs.clear();
		m_browser_files.clear();
		m_browser_sel = -1;
		std::error_code ec;
		std::filesystem::path dir = smu2000::path_from_ansi(m_browser_dir);
		if (m_browser_dir.empty() || !std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) {
			const auto cur_paths = m_play.paths();
			if (!cur_paths.empty()) {
				std::filesystem::path first_p = smu2000::path_from_ansi(cur_paths[0]).parent_path();
				if (!first_p.empty() && std::filesystem::exists(first_p, ec))
					dir = first_p;
			}
			if (dir.empty() || !std::filesystem::exists(dir, ec))
				dir = std::filesystem::current_path(ec);
			m_browser_dir = smu2000::path_to_ansi(dir);
		}
		for (const auto &ent : std::filesystem::directory_iterator(dir, ec)) {
			if (ent.is_directory(ec)) {
				m_browser_dirs.push_back(smu2000::path_to_ansi(ent.path().filename()));
			} else if (ent.is_regular_file(ec) && is_midi_ext(ent.path())) {
				m_browser_files.push_back(smu2000::path_to_ansi(ent.path().filename()));
			}
		}
		std::sort(m_browser_dirs.begin(), m_browser_dirs.end());
		std::sort(m_browser_files.begin(), m_browser_files.end());
	}

	void open_playlist_manager()
	{
		m_mgr_open = true;
		m_mgr_status.clear();
		refresh_saved_playlists();
		load_manager_items();
		refresh_browser();
		ImGui::OpenPopup(UI_TEXT(ply_mgr_title, "Playlist Manager"));
	}

	void draw_playlist_manager(bridge &br, float fs)
	{
		const char *popup_title = UI_TEXT(ply_mgr_title, "Playlist Manager");
		if (m_mgr_open && !ImGui::IsPopupOpen(popup_title))
			ImGui::OpenPopup(popup_title);

		ImGui::SetNextWindowSize(ImVec2(fs * 46.0f, fs * 31.0f), ImGuiCond_FirstUseEver);
		if (!ImGui::BeginPopupModal(popup_title, &m_mgr_open))
			return;

		// ---- Верхняя панель выбора и управления плейлистами
		const char *def_label = UI_TEXT(ply_mgr_default, "(Default)");
		const char *preview = m_active_playlist.empty() ? def_label : m_active_playlist.c_str();
		ImGui::SetNextItemWidth(fs * 15.0f);
		if (ImGui::BeginCombo("##pl_select", preview)) {
			if (ImGui::Selectable(def_label, m_active_playlist.empty())) {
				m_active_playlist.clear();
				load_manager_items();
			}
			for (const std::string &name : m_saved_names) {
				const bool sel = (m_active_playlist == name);
				if (ImGui::Selectable(name.c_str(), sel)) {
					m_active_playlist = name;
					load_manager_items();
				}
			}
			ImGui::EndCombo();
		}

		ImGui::SameLine();
		if (ImGui::Button(UI_TEXT(ply_mgr_new, "New"))) {
			m_name_mode = 1;
			m_name_buf[0] = 0;
			ImGui::OpenPopup("##pl_name_popup");
		}
		ImGui::SameLine();
		if (ImGui::Button(UI_TEXT(ply_mgr_save_as, "Save current as..."))) {
			m_name_mode = 2;
			m_name_buf[0] = 0;
			ImGui::OpenPopup("##pl_name_popup");
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(m_active_playlist.empty());
		if (ImGui::Button(UI_TEXT(ply_mgr_rename, "Rename"))) {
			m_name_mode = 3;
			std::snprintf(m_name_buf, sizeof(m_name_buf), "%s", m_active_playlist.c_str());
			ImGui::OpenPopup("##pl_name_popup");
		}
		ImGui::SameLine();
		if (ImGui::Button(UI_TEXT(ply_mgr_delete, "Delete"))) {
			const std::string old_p = playlist::named_path(m_active_playlist);
			if (!old_p.empty())
				std::remove(old_p.c_str());
			m_active_playlist.clear();
			refresh_saved_playlists();
			load_manager_items();
			m_mgr_status = UI_TEXT(ply_mgr_deleted, "Playlist deleted.");
		}
		ImGui::EndDisabled();

		// Всплывающее окошко ввода имени (Новый / Сохранить текущий как / Переименовать)
		if (ImGui::BeginPopup("##pl_name_popup")) {
			ImGui::TextUnformatted(UI_TEXT(ply_mgr_enter_name, "Playlist name:"));
			ImGui::SetNextItemWidth(fs * 16.0f);
			const bool ok_enter = ImGui::InputText("##pl_name_in", m_name_buf, sizeof(m_name_buf), ImGuiInputTextFlags_EnterReturnsTrue);
			if (ImGui::Button(UI_TEXT(ply_mgr_ok, "OK")) || ok_enter) {
				const std::string clean = playlist::sanitize_name(m_name_buf);
				if (!clean.empty()) {
					const std::string dst = playlist::named_path(clean);
					if (m_name_mode == 1) {
						playlist::write(dst, {});
						m_active_playlist = clean;
						refresh_saved_playlists();
						load_manager_items();
						m_mgr_status = UI_TEXT(ply_mgr_saved, "Playlist saved.");
					} else if (m_name_mode == 2) {
						std::vector<std::string> cur_paths = m_active_playlist.empty() ? m_play.paths() : m_mgr_items;
						playlist::write(dst, cur_paths);
						m_active_playlist = clean;
						refresh_saved_playlists();
						load_manager_items();
						m_mgr_status = UI_TEXT(ply_mgr_saved, "Playlist saved.");
					} else if (m_name_mode == 3 && !m_active_playlist.empty()) {
						const std::string src = playlist::named_path(m_active_playlist);
						if (smu2000::replace_file(src, dst)) {
							m_active_playlist = clean;
							refresh_saved_playlists();
							load_manager_items();
							m_mgr_status = UI_TEXT(ply_mgr_saved, "Playlist saved.");
						}
					}
				}
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button(UI_TEXT(ply_mgr_cancel, "Cancel")))
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}

		ImGui::Separator();

		const float bottom_h = ImGui::GetFrameHeightWithSpacing() * 2.2f;
		const float avail_w = ImGui::GetContentRegionAvail().x;
		const float mid_btn_w = fs * 7.2f;
		const float side_w = (avail_w - mid_btn_w - ImGui::GetStyle().ItemSpacing.x * 2.0f) * 0.5f;

		// ---- ЛЕВАЯ КОЛОНКА: состав плейлиста
		ImGui::BeginChild("##pl_left", ImVec2(side_w, -bottom_h), true);
		ImGui::Text("%s (%d)", UI_TEXT(ply_mgr_tracks, "Tracks in playlist"), int(m_mgr_items.size()));
		ImGui::Separator();

		// Кнопки порядка внутри плейлиста
		ImGui::BeginDisabled(m_mgr_sel <= 0 || m_mgr_sel >= int(m_mgr_items.size()));
		if (ImGui::SmallButton(UI_TEXT(ply_mgr_up, "Up"))) {
			std::swap(m_mgr_items[size_t(m_mgr_sel)], m_mgr_items[size_t(m_mgr_sel - 1)]);
			m_mgr_sel--;
			save_manager_items();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(m_mgr_sel < 0 || m_mgr_sel + 1 >= int(m_mgr_items.size()));
		if (ImGui::SmallButton(UI_TEXT(ply_mgr_down, "Down"))) {
			std::swap(m_mgr_items[size_t(m_mgr_sel)], m_mgr_items[size_t(m_mgr_sel + 1)]);
			m_mgr_sel++;
			save_manager_items();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(m_mgr_sel < 0 || m_mgr_sel >= int(m_mgr_items.size()));
		if (ImGui::SmallButton(UI_TEXT(ply_mgr_remove, "Remove"))) {
			m_mgr_items.erase(m_mgr_items.begin() + m_mgr_sel);
			if (m_mgr_sel >= int(m_mgr_items.size()))
				m_mgr_sel = int(m_mgr_items.size()) - 1;
			save_manager_items();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(m_mgr_items.empty());
		if (ImGui::SmallButton(UI_TEXT(ply_clear, "Clear the list"))) {
			m_mgr_items.clear();
			m_mgr_sel = -1;
			save_manager_items();
		}
		ImGui::EndDisabled();

		ImGui::BeginChild("##pl_left_list", ImVec2(0, 0), false);
		for (int i = 0; i < int(m_mgr_items.size()); i++) {
			ImGui::PushID(i);
			const std::string fname = smu2000::path_to_ansi(smu2000::path_from_ansi(m_mgr_items[size_t(i)]).filename());
			char row[512];
			std::snprintf(row, sizeof(row), "%d. %s", i + 1, fname.c_str());
			if (ImGui::Selectable(row, m_mgr_sel == i))
				m_mgr_sel = i;
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", m_mgr_items[size_t(i)].c_str());
			ImGui::PopID();
		}
		ImGui::EndChild();
		ImGui::EndChild();

		// ---- СРЕДНЯЯ КОЛОНКА: кнопки добавления из браузера в плейлист (как в VanBasco)
		ImGui::SameLine();
		ImGui::BeginChild("##pl_mid", ImVec2(mid_btn_w, -bottom_h), false);
		ImGui::Dummy(ImVec2(0, fs * 6.0f));
		ImGui::BeginDisabled(m_browser_sel < 0 || m_browser_sel >= int(m_browser_files.size()));
		if (ImGui::Button(UI_TEXT(ply_mgr_add_one, "<- Add"), ImVec2(-1, 0))) {
			const std::string full = smu2000::join(m_browser_dir, m_browser_files[size_t(m_browser_sel)]);
			m_mgr_items.push_back(full);
			save_manager_items();
		}
		ImGui::EndDisabled();
		ImGui::Spacing();
		ImGui::BeginDisabled(m_browser_files.empty());
		if (ImGui::Button(UI_TEXT(ply_mgr_add_all, "<- Add all"), ImVec2(-1, 0))) {
			for (const std::string &f : m_browser_files)
				m_mgr_items.push_back(smu2000::join(m_browser_dir, f));
			save_manager_items();
		}
		ImGui::EndDisabled();
		ImGui::EndChild();

		// ---- ПРАВАЯ КОЛОНКА: браузер папок и MIDI-файлов
		ImGui::SameLine();
		ImGui::BeginChild("##pl_right", ImVec2(0, -bottom_h), true);
		if (ImGui::SmallButton(UI_TEXT(ply_mgr_folder_up, "Up dir"))) {
			std::filesystem::path p = smu2000::path_from_ansi(m_browser_dir).parent_path();
			const std::string up = smu2000::path_to_ansi(p);
			if (!up.empty() && up != m_browser_dir) {
				m_browser_dir = up;
				refresh_browser();
			}
		}
		ImGui::SameLine();
		char dir_buf[1024];
		std::snprintf(dir_buf, sizeof(dir_buf), "%s", m_browser_dir.c_str());
		ImGui::SetNextItemWidth(-1);
		if (ImGui::InputText("##dir_path", dir_buf, sizeof(dir_buf), ImGuiInputTextFlags_EnterReturnsTrue)) {
			m_browser_dir = dir_buf;
			refresh_browser();
		}
		ImGui::Separator();

		ImGui::BeginChild("##pl_right_list", ImVec2(0, 0), false);
		for (int i = 0; i < int(m_browser_dirs.size()); i++) {
			ImGui::PushID(100000 + i);
			std::string label_d = "[" + m_browser_dirs[size_t(i)] + "]";
			if (ImGui::Selectable(label_d.c_str(), false, ImGuiSelectableFlags_AllowDoubleClick) &&
			    ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
				m_browser_dir = smu2000::join(m_browser_dir, m_browser_dirs[size_t(i)]);
				refresh_browser();
				ImGui::PopID();
				break;
			}
			ImGui::PopID();
		}
		for (int i = 0; i < int(m_browser_files.size()); i++) {
			ImGui::PushID(200000 + i);
			if (ImGui::Selectable(m_browser_files[size_t(i)].c_str(), m_browser_sel == i, ImGuiSelectableFlags_AllowDoubleClick)) {
				m_browser_sel = i;
				if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
					m_mgr_items.push_back(smu2000::join(m_browser_dir, m_browser_files[size_t(i)]));
					save_manager_items();
				}
			}
			ImGui::PopID();
		}
		ImGui::EndChild();
		ImGui::EndChild();

		// ---- Нижняя панель действий окна
		ImGui::Separator();
		if (ImGui::Button(UI_TEXT(ply_mgr_load_player, "Load into player"))) {
			m_play.clear();
			add_all(m_mgr_items, br);
			m_mgr_open = false;
			ImGui::CloseCurrentPopup();
		}
		ImGui::SameLine();
		if (ImGui::Button(UI_TEXT(ply_mgr_close, "Close"))) {
			m_mgr_open = false;
			ImGui::CloseCurrentPopup();
		}
		if (!m_mgr_status.empty()) {
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(0.55f, 0.90f, 0.60f, 1.0f), "%s", m_mgr_status.c_str());
		}

		ImGui::EndPopup();
	}

	static float calc_column_auto_width(int col, const std::vector<player::entry> &list, const char *fmt_header, float fs)
	{
		const float pad = ImGui::GetStyle().CellPadding.x * 2.0f + fs * 1.4f;
		float max_w = fs * 2.0f;
		if (col == 0) {
			max_w = ImGui::CalcTextSize("#").x;
			for (int i = 0; i < int(list.size()); i++) {
				char num[16];
				std::snprintf(num, sizeof(num), "%d", i + 1);
				max_w = std::max(max_w, ImGui::CalcTextSize(num).x);
			}
		} else if (col == 1) {
			max_w = ImGui::CalcTextSize(UI_TEXT(ply_col_song, "Song")).x;
			for (const auto &e : list) {
				const char *s = e.title.empty() ? e.name.c_str() : e.title.c_str();
				max_w = std::max(max_w, ImGui::CalcTextSize(s).x);
			}
		} else if (col == 2) {
			max_w = ImGui::CalcTextSize(fmt_header).x;
			for (const auto &e : list) {
				const char *s = e.format.empty() ? "GM" : e.format.c_str();
				max_w = std::max(max_w, ImGui::CalcTextSize(s).x);
			}
		} else if (col == 3) {
			max_w = ImGui::CalcTextSize(UI_TEXT(ply_col_len, "Length")).x;
			for (const auto &e : list) {
				char len_buf[24];
				std::snprintf(len_buf, sizeof(len_buf), "%d:%02d", int(e.length) / 60, int(e.length) % 60);
				max_w = std::max(max_w, ImGui::CalcTextSize(len_buf).x);
			}
		}
		return max_w + pad;
	}

	// Добавление треков в список. Если сейчас ничего не играет, сразу запускается первая из добавленных композиций
	void add_all(const std::vector<std::string> &given, bridge &br)
	{
		m_note.clear();
		// Плейлисты M3U (.m3u и .m3u8) раскрываются в список содержащихся в них треков
		std::vector<std::string> paths;
		for (const std::string &p : given) {
			if (!playlist::is_playlist(p)) {
				paths.push_back(p);
				continue;
			}
			const std::vector<std::string> inside = playlist::read(p);
			if (inside.empty())
				m_note = std::string(UI_TEXT(ply_list_empty, "No songs in that playlist: ")) + p;
			paths.insert(paths.end(), inside.begin(), inside.end());
		}
		int first = -1;
		for (const std::string &p : paths) {
			std::string err;
			int index = -1;
			if (m_play.add(p, err, &index)) {
				if (first < 0)
					first = index;
			} else {
				m_note = err;
			}
		}
		if (first >= 0 && !m_play.playing())
			m_play.play(first, br);
	}

	player &m_play;
	int m_selected = -1;
	float m_seek = 0;
	bool m_dragging = false;
	char m_path[1024] = {};
	std::string m_note;       // Причина, по которой не удалось добавить файл
	int m_auto_fit_col = -1;
	bool m_auto_fit_all = false;

	// Менеджер плейлистов
	bool m_mgr_open = false;
	std::string m_active_playlist;
	std::vector<std::string> m_saved_names;
	std::vector<std::string> m_mgr_items;
	int m_mgr_sel = -1;
	int m_name_mode = 0;
	char m_name_buf[256] = {};
	std::string m_mgr_status;
	std::string m_browser_dir;
	std::vector<std::string> m_browser_dirs;
	std::vector<std::string> m_browser_files;
	int m_browser_sel = -1;
};

} // namespace ui

#endif // S_MU2000_UI_PLAYER_VIEW_H
