// license:BSD-3-Clause
//
// Отдельное окно менеджера плейлистов (вызывается кнопкой «Плейлисты…» из окна MIDI-плеера).
// Позволяет создавать, сохранять под новым именем, переименовывать и удалять плейлисты (.m3u8),
// добавлять треки из встроенного браузера папок, менять их порядок и загружать в плеер.

#ifndef S_MU2000_UI_PLAYLIST_VIEW_H
#define S_MU2000_UI_PLAYLIST_VIEW_H

#pragma once

#include "../compat/paths.h"
#include "imgui.h"
#include "ui/lang.h"
#include "ui/player.h"
#include "ui/playlist.h"
#include "ui/texts.h"
#include "ui/xg_ui.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace ui {

class playlist_view final : public imgui_view
{
public:
	explicit playlist_view(player &p) : m_play(p)
	{
		m_mgr_items = m_play.paths();
	}

	const wchar_t *title() const override
	{
		return L"S-MU2000 Менеджер плейлистов";
	}
	int default_width() const override { return 860; }
	int default_height() const override { return 560; }

	void draw(xg::model &, const xg_snapshot &, bridge &) override
	{
		if (!m_initialized) {
			m_mgr_items.clear();
			m_mgr_sel = -1;
			m_browser_dir.clear();
			refresh_browser();
			refresh_saved_playlists();
			m_initialized = true;
		}

		const ImGuiViewport *vp = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(vp->WorkPos);
		ImGui::SetNextWindowSize(vp->WorkSize);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
		const bool open = ImGui::Begin("##playlist_mgr_window", nullptr,
		                               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		                               ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
		ImGui::PopStyleVar();
		if (!open) {
			ImGui::End();
			return;
		}

		const float fs = ImGui::GetFontSize();

		// ---- Верхняя панель выбора и управления сохранёнными плейлистами
		const std::string active_label = m_active_playlist.empty()
			? std::string(UI_TEXT(ply_mgr_default, "(Default)"))
			: m_active_playlist;

		ImGui::SetNextItemWidth(fs * 14.0f);
		if (ImGui::BeginCombo("##pl_select", active_label.c_str())) {
			if (ImGui::Selectable(UI_TEXT(ply_mgr_default, "(Default)"), m_active_playlist.empty())) {
				m_active_playlist.clear();
				m_mgr_items = m_play.paths();
				m_mgr_sel = m_mgr_items.empty() ? -1 : 0;
				m_mgr_note.clear();
			}
			for (const auto &pl_name : m_saved_playlists) {
				const bool is_sel = (m_active_playlist == pl_name);
				if (ImGui::Selectable(pl_name.c_str(), is_sel)) {
					m_active_playlist = pl_name;
					m_mgr_items = playlist::read(playlist::named_path(pl_name));
					m_mgr_sel = m_mgr_items.empty() ? -1 : 0;
					m_mgr_note.clear();
				}
			}
			ImGui::EndCombo();
		}
		ImGui::SameLine();
		if (ImGui::Button(UI_TEXT(ply_mgr_new, "New"))) {
			m_name_mode = 1;
			m_name_buf[0] = '\0';
		}
		ImGui::SameLine();
		if (ImGui::Button(UI_TEXT(ply_mgr_save_as, "Save current as..."))) {
			m_name_mode = 2;
			std::snprintf(m_name_buf, sizeof(m_name_buf), "%s", m_active_playlist.c_str());
		}
		ImGui::SameLine();
		ImGui::BeginDisabled(m_active_playlist.empty());
		if (ImGui::Button(UI_TEXT(ply_mgr_rename, "Rename"))) {
			m_name_mode = 3;
			std::snprintf(m_name_buf, sizeof(m_name_buf), "%s", m_active_playlist.c_str());
		}
		ImGui::SameLine();
		if (ImGui::Button(UI_TEXT(ply_mgr_delete, "Delete"))) {
			const std::string old_p = playlist::named_path(m_active_playlist);
			if (!old_p.empty())
				std::remove(old_p.c_str());
			m_active_playlist.clear();
			refresh_saved_playlists();
			m_mgr_note = UI_TEXT(ply_mgr_deleted, "Playlist deleted.");
		}
		ImGui::EndDisabled();

		// ---- Поле ввода имени при создании, сохранении или переименовании
		if (m_name_mode != 0) {
			ImGui::Separator();
			ImGui::TextUnformatted(UI_TEXT(ply_mgr_enter_name, "Playlist name:"));
			ImGui::SameLine();
			ImGui::SetNextItemWidth(fs * 14.0f);
			const bool enter_pressed = ImGui::InputText("##pl_name_input", m_name_buf, sizeof(m_name_buf),
			                                            ImGuiInputTextFlags_EnterReturnsTrue);
			ImGui::SameLine();
			if (ImGui::Button(UI_TEXT(ply_mgr_ok, "OK")) || enter_pressed) {
				const std::string clean = playlist::sanitize_name(m_name_buf);
				if (!clean.empty()) {
					if (m_name_mode == 1) {
						m_mgr_items.clear();
						m_mgr_sel = -1;
						const std::string dst = playlist::named_path(clean);
						if (!dst.empty() && playlist::write(dst, m_mgr_items)) {
							m_active_playlist = clean;
							refresh_saved_playlists();
							m_mgr_note = UI_TEXT(ply_mgr_saved, "Playlist saved.");
						}
					} else if (m_name_mode == 2) {
						const std::string dst = playlist::named_path(clean);
						if (!dst.empty() && playlist::write(dst, m_mgr_items)) {
							m_active_playlist = clean;
							refresh_saved_playlists();
							m_mgr_note = UI_TEXT(ply_mgr_saved, "Playlist saved.");
						}
					} else if (m_name_mode == 3 && !m_active_playlist.empty()) {
						const std::string src = playlist::named_path(m_active_playlist);
						const std::string dst = playlist::named_path(clean);
						if (!src.empty() && !dst.empty() && src != dst) {
							if (smu2000::replace_file(src, dst)) {
								m_active_playlist = clean;
								refresh_saved_playlists();
								m_mgr_note = UI_TEXT(ply_mgr_saved, "Playlist saved.");
							}
						}
					}
				}
				m_name_mode = 0;
			}
			ImGui::SameLine();
			if (ImGui::Button(UI_TEXT(ply_mgr_cancel, "Cancel")))
				m_name_mode = 0;
		}

		if (!m_mgr_note.empty()) {
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.45f, 1.0f), "%s", m_mgr_note.c_str());
		}

		ImGui::Separator();
		// ---- Две панели: слева треки плейлиста, посередине кнопки переноса, справа браузер папок
		const float avail_w = ImGui::GetContentRegionAvail().x;
		const float avail_h = ImGui::GetContentRegionAvail().y - ImGui::GetFrameHeightWithSpacing() * 1.4f;
		const float mid_w = fs * 8.5f;
		const float col_w = std::max(fs * 10.0f, (avail_w - mid_w - fs * 1.5f) * 0.5f);

		// Левая колонка: состав текущего плейлиста
		ImGui::BeginGroup();
		ImGui::Text("%s (%d)", UI_TEXT(ply_mgr_tracks, "Tracks in playlist"), int(m_mgr_items.size()));

		const bool has_sel = (m_mgr_sel >= 0 && m_mgr_sel < int(m_mgr_items.size()));
		ImGui::BeginDisabled(!has_sel || m_mgr_sel == 0);
		if (ImGui::SmallButton(UI_TEXT(ply_mgr_up, "Up"))) {
			std::swap(m_mgr_items[size_t(m_mgr_sel)], m_mgr_items[size_t(m_mgr_sel - 1)]);
			--m_mgr_sel;
			autosave_active_playlist();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(!has_sel || m_mgr_sel + 1 >= int(m_mgr_items.size()));
		if (ImGui::SmallButton(UI_TEXT(ply_mgr_down, "Down"))) {
			std::swap(m_mgr_items[size_t(m_mgr_sel)], m_mgr_items[size_t(m_mgr_sel + 1)]);
			++m_mgr_sel;
			autosave_active_playlist();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(!has_sel);
		if (ImGui::SmallButton(UI_TEXT(ply_mgr_remove, "Remove"))) {
			m_mgr_items.erase(m_mgr_items.begin() + m_mgr_sel);
			if (m_mgr_sel >= int(m_mgr_items.size()))
				m_mgr_sel = int(m_mgr_items.size()) - 1;
			autosave_active_playlist();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();
		ImGui::BeginDisabled(m_mgr_items.empty());
		if (ImGui::SmallButton(UI_TEXT(ply_clear, "Clear the list"))) {
			m_mgr_items.clear();
			m_mgr_sel = -1;
			autosave_active_playlist();
		}
		ImGui::EndDisabled();

		if (ImGui::BeginChild("##pl_left_list", ImVec2(col_w, avail_h), ImGuiChildFlags_Borders)) {
			for (int i = 0; i < int(m_mgr_items.size()); ++i) {
				const std::string fname = smu2000::path_to_ansi(smu2000::path_from_ansi(m_mgr_items[size_t(i)]).filename());
				char row_lbl[320];
				std::snprintf(row_lbl, sizeof(row_lbl), "%d. %s##pl_item_%d", i + 1, fname.c_str(), i);
				if (ImGui::Selectable(row_lbl, m_mgr_sel == i))
					m_mgr_sel = i;
				if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
					ImGui::SetTooltip("%s", m_mgr_items[size_t(i)].c_str());
			}
		}
		ImGui::EndChild();
		ImGui::EndGroup();

		// Средняя колонка: кнопки добавления в плейлист
		ImGui::SameLine();
		ImGui::BeginGroup();
		ImGui::Dummy(ImVec2(mid_w, avail_h * 0.35f));
		const bool can_add_one = (m_browser_sel >= 0 && m_browser_sel < int(m_browser_files.size()));
		ImGui::BeginDisabled(!can_add_one);
		if (ImGui::Button(UI_TEXT(ply_mgr_add_one, "<- Add"), ImVec2(mid_w, 0.0f))) {
			const std::string full = smu2000::join(m_browser_dir, m_browser_files[size_t(m_browser_sel)]);
			m_mgr_items.push_back(full);
			m_mgr_sel = int(m_mgr_items.size()) - 1;
			autosave_active_playlist();
		}
		ImGui::EndDisabled();
		ImGui::Spacing();
		ImGui::BeginDisabled(m_browser_files.empty());
		if (ImGui::Button(UI_TEXT(ply_mgr_add_all, "<- Add all"), ImVec2(mid_w, 0.0f))) {
			for (const auto &fn : m_browser_files)
				m_mgr_items.push_back(smu2000::join(m_browser_dir, fn));
			m_mgr_sel = m_mgr_items.empty() ? -1 : int(m_mgr_items.size()) - 1;
			autosave_active_playlist();
		}
		ImGui::EndDisabled();
		ImGui::EndGroup();

		// Правая колонка: встроенный браузер папок с MIDI-файлами
		ImGui::SameLine();
		ImGui::BeginGroup();
		ImGui::PushID("dir_up");
		const bool go_up = ImGui::SmallButton(UI_TEXT(ply_mgr_folder_up, "Up dir"));
		ImGui::PopID();
		if (go_up) {
			std::filesystem::path p = smu2000::path_from_ansi(m_browser_dir).parent_path();
			const std::string up = smu2000::path_to_ansi(p);
			if (!up.empty() && up != m_browser_dir) {
				m_browser_dir = up;
				refresh_browser();
			}
		}
		ImGui::SameLine();
		ImGui::TextDisabled("%s", m_browser_dir.c_str());

		if (ImGui::BeginChild("##pl_right_browser", ImVec2(col_w, avail_h), ImGuiChildFlags_Borders)) {
			for (int i = 0; i < int(m_browser_dirs.size()); ++i) {
				char dir_lbl[320];
				std::snprintf(dir_lbl, sizeof(dir_lbl), "[%s]##pl_dir_%d", m_browser_dirs[size_t(i)].c_str(), i);
				if (ImGui::Selectable(dir_lbl, false, ImGuiSelectableFlags_AllowDoubleClick) &&
				    ImGui::IsMouseDoubleClicked(0)) {
					m_browser_dir = smu2000::join(m_browser_dir, m_browser_dirs[size_t(i)]);
					refresh_browser();
					break;
				}
			}
			for (int i = 0; i < int(m_browser_files.size()); ++i) {
				char file_lbl[320];
				std::snprintf(file_lbl, sizeof(file_lbl), "%s##pl_file_%d", m_browser_files[size_t(i)].c_str(), i);
				if (ImGui::Selectable(file_lbl, m_browser_sel == i, ImGuiSelectableFlags_AllowDoubleClick)) {
					m_browser_sel = i;
					if (ImGui::IsMouseDoubleClicked(0)) {
						m_mgr_items.push_back(smu2000::join(m_browser_dir, m_browser_files[size_t(i)]));
						m_mgr_sel = int(m_mgr_items.size()) - 1;
						autosave_active_playlist();
					}
				}
			}
		}
		ImGui::EndChild();
		ImGui::EndGroup();

		ImGui::Separator();

		// ---- Нижняя кнопка загрузки собранного списка в плеер
		if (ImGui::Button(UI_TEXT(ply_mgr_load_player, "Load into player"))) {
			m_play.clear();
			std::string err;
			for (const auto &p : m_mgr_items)
				m_play.add(p, err);
			const std::string def_p = playlist::default_path();
			if (!def_p.empty())
				playlist::write(def_p, m_play.paths());
			m_mgr_note = UI_TEXT(ply_mgr_saved, "Playlist saved.");
		}

		ImGui::End();
	}

private:
	player &m_play;
	bool m_initialized = false;
	std::string m_active_playlist;
	std::vector<std::string> m_saved_playlists;
	std::vector<std::string> m_mgr_items;
	int m_mgr_sel = -1;
	int m_name_mode = 0;
	char m_name_buf[128] = {};
	std::string m_mgr_note;
	std::string m_browser_dir;
	std::vector<std::string> m_browser_dirs;
	std::vector<std::string> m_browser_files;
	int m_browser_sel = -1;

	static bool is_midi_ext(const std::filesystem::path &p)
	{
		std::string ext = smu2000::path_to_ansi(p.extension());
		for (char &c : ext)
			if (c >= 'A' && c <= 'Z')
				c = char(c - 'A' + 'a');
		return ext == ".mid" || ext == ".midi" || ext == ".kar" || ext == ".rmi";
	}

	void refresh_saved_playlists() { m_saved_playlists = playlist::list_saved(); }

	void autosave_active_playlist()
	{
		if (!m_active_playlist.empty()) {
			const std::string dst = playlist::named_path(m_active_playlist);
			if (!dst.empty())
				playlist::write(dst, m_mgr_items);
		}
	}

	void refresh_browser()
	{
		m_browser_dirs.clear();
		m_browser_files.clear();
		m_browser_sel = -1;
		std::error_code ec;

		// Если папка не выбрана — показываем список дисков (без автозагрузки файлов)
		if (m_browser_dir.empty()) {
#ifdef _WIN32
			for (char drive = 'A'; drive <= 'Z'; ++drive) {
				std::string root = std::string(1, drive) + ":\\";
				if (std::filesystem::exists(root, ec))
					m_browser_dirs.push_back(root);
			}
#else
			m_browser_dirs.push_back("/");
#endif
			return;
		}

		// Читаем путь и имена в UTF-8, чтобы русские буквы не превращались в кракозябры
		const auto u8_to_str = [](const std::u8string &u8) {
			return std::string(reinterpret_cast<const char *>(u8.data()), u8.size());
		};

		std::filesystem::path dir(reinterpret_cast<const char8_t *>(m_browser_dir.c_str()));
		if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec))
			return;

		for (const auto &ent : std::filesystem::directory_iterator(dir, ec)) {
			if (ent.is_directory(ec)) {
				m_browser_dirs.push_back(u8_to_str(ent.path().filename().u8string()));
			} else if (ent.is_regular_file(ec) && is_midi_ext(ent.path())) {
				m_browser_files.push_back(u8_to_str(ent.path().filename().u8string()));
			}
		}
		std::sort(m_browser_dirs.begin(), m_browser_dirs.end());
		std::sort(m_browser_files.begin(), m_browser_files.end());
	}
};

} // namespace ui

#endif // S_MU2000_UI_PLAYLIST_VIEW_H
