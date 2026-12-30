// license:BSD-3-Clause
//
// Отдельное окно менеджера плейлистов.
// Создаёт, переименовывает, удаляет плейлисты и добавляет в них треки через системный Проводник.
#ifndef S_MU2000_UI_PLAYLIST_VIEW_H
#define S_MU2000_UI_PLAYLIST_VIEW_H

#pragma once

#include "lang.h"
#include "player.h"
#include "playlist.h"
#include "texts.h"
#include "xg_ui.h"

#include "imgui.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace ui {

class playlist_view : public imgui_view
{
public:
	explicit playlist_view(player &p) : m_play(p) {}

	const wchar_t *title() const override
	{
		if (get_lang() == lang::ja)
			return L"S-MU2000 プレイリスト管理";
		if (get_lang() == lang::ru)
			return L"S-MU2000 Менеджер плейлистов";
		return L"S-MU2000 Playlist Manager";
	}
	int default_width() const override  { return 620; }
	int default_height() const override { return 480; }

	void draw(xg::model &, const xg_snapshot &, bridge &br) override
	{
		if (!m_initialized) {
			m_mgr_items.clear();
			m_mgr_sel = -1;
			refresh_saved_playlists();
			m_initialized = true;
		}

		// Файлы, выбранные в системном Проводнике
		std::vector<std::string> picked;
		if (xgui::take_midi_paths(picked) && !picked.empty()) {
			for (const std::string &p : picked) {
				if (playlist::is_playlist(p)) {
					const std::vector<std::string> inside = playlist::read(p);
					m_mgr_items.insert(m_mgr_items.end(), inside.begin(), inside.end());
				} else {
					m_mgr_items.push_back(p);
				}
			}
			if (m_mgr_sel < 0 && !m_mgr_items.empty())
				m_mgr_sel = 0;
			save_manager_items();
		}

		const ImGuiViewport *vp = ImGui::GetMainViewport();
		ImGui::SetNextWindowPos(vp->WorkPos);
		ImGui::SetNextWindowSize(vp->WorkSize);
		ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0);
		ImGui::Begin("playlist_manager_win", nullptr,
		             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
		             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);
		ImGui::PopStyleVar();

		const float fs = ImGui::GetFontSize();

		// ---- Верхняя панель выбора и управления плейлистами
		const std::string active_label = m_active_playlist.empty()
			? std::string(UI_TEXT(ply_mgr_default, "(Default)"))
			: m_active_playlist;

		ImGui::SetNextItemWidth(fs * 14.0f);
		if (ImGui::BeginCombo("##pl_select", active_label.c_str())) {
			if (ImGui::Selectable(UI_TEXT(ply_mgr_default, "(Default)"), m_active_playlist.empty())) {
				m_active_playlist.clear();
				m_mgr_items.clear();
				m_mgr_sel = -1;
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
			m_mgr_items.clear();
			m_mgr_sel = -1;
			refresh_saved_playlists();
			m_mgr_note = UI_TEXT(ply_mgr_deleted, "Playlist deleted.");
		}
		ImGui::EndDisabled();

		// Всплывающее окошко ввода имени (Новый / Сохранить как / Переименовать)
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
						m_mgr_note = UI_TEXT(ply_mgr_saved, "Playlist saved.");
					} else if (m_name_mode == 2) {
						playlist::write(dst, m_mgr_items);
						m_active_playlist = clean;
						refresh_saved_playlists();
						load_manager_items();
						m_mgr_note = UI_TEXT(ply_mgr_saved, "Playlist saved.");
					} else if (m_name_mode == 3 && !m_active_playlist.empty()) {
						const std::string src = playlist::named_path(m_active_playlist);
						if (smu2000::replace_file(src, dst)) {
							m_active_playlist = clean;
							refresh_saved_playlists();
							load_manager_items();
							m_mgr_note = UI_TEXT(ply_mgr_saved, "Playlist saved.");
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

		// ---- Панель управления списком треков
		ImGui::Text("%s (%d)", UI_TEXT(ply_mgr_tracks, "Tracks in playlist"), int(m_mgr_items.size()));

		if (xgui::file_dialogs() && xgui::midi_dialog()) {
			if (ImGui::Button(UI_TEXT(ply_add, "Add files...")))
				xgui::ask_open_midi();
			ImGui::SameLine();
		}

		ImGui::BeginDisabled(m_mgr_sel <= 0 || m_mgr_sel >= int(m_mgr_items.size()));
		if (ImGui::Button(UI_TEXT(ply_mgr_up, "Up"))) {
			std::swap(m_mgr_items[size_t(m_mgr_sel)], m_mgr_items[size_t(m_mgr_sel - 1)]);
			m_mgr_sel--;
			save_manager_items();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();

		ImGui::BeginDisabled(m_mgr_sel < 0 || m_mgr_sel + 1 >= int(m_mgr_items.size()));
		if (ImGui::Button(UI_TEXT(ply_mgr_down, "Down"))) {
			std::swap(m_mgr_items[size_t(m_mgr_sel)], m_mgr_items[size_t(m_mgr_sel + 1)]);
			m_mgr_sel++;
			save_manager_items();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();

		ImGui::BeginDisabled(m_mgr_sel < 0 || m_mgr_sel >= int(m_mgr_items.size()));
		if (ImGui::Button(UI_TEXT(ply_mgr_remove, "Remove"))) {
			m_mgr_items.erase(m_mgr_items.begin() + m_mgr_sel);
			if (m_mgr_sel >= int(m_mgr_items.size()))
				m_mgr_sel = int(m_mgr_items.size()) - 1;
			save_manager_items();
		}
		ImGui::EndDisabled();
		ImGui::SameLine();

		ImGui::BeginDisabled(m_mgr_items.empty());
		if (ImGui::Button(UI_TEXT(ply_clear, "Clear the list"))) {
			m_mgr_items.clear();
			m_mgr_sel = -1;
			save_manager_items();
		}
		ImGui::EndDisabled();

		const float bottom_h = ImGui::GetFrameHeightWithSpacing() * 1.8f;

		// ---- Список композиций в плейлисте
		ImGui::BeginChild("##pl_list", ImVec2(0, -bottom_h), true);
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

		// ---- Нижняя панель: загрузка в плеер и сохранение
		ImGui::BeginDisabled(m_mgr_items.empty());
		if (ImGui::Button(UI_TEXT(ply_mgr_load_player, "Load into player"))) {
			m_play.clear();
			for (const std::string &p : m_mgr_items) {
				std::string err;
				m_play.add(p, err, nullptr);
			}
			if (!m_play.playing() && !m_play.list().empty())
				m_play.play(0, br);
			m_mgr_note = UI_TEXT(ply_mgr_saved, "Playlist saved.");
		}
		ImGui::EndDisabled();

		if (!m_mgr_note.empty()) {
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(0.55f, 0.90f, 0.60f, 1.0f), "%s", m_mgr_note.c_str());
		}

		ImGui::End();
	}

private:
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
		if (!m_active_playlist.empty()) {
			const std::string p = playlist::named_path(m_active_playlist);
			if (!p.empty())
				m_mgr_items = playlist::read(p);
		}
		if (!m_mgr_items.empty())
			m_mgr_sel = 0;
	}

	void save_manager_items()
	{
		if (m_active_playlist.empty())
			return;
		const std::string p = playlist::named_path(m_active_playlist);
		if (!p.empty())
			playlist::write(p, m_mgr_items);
	}

	player &m_play;
	bool m_initialized = false;
	std::string m_active_playlist;
	std::vector<std::string> m_saved_names;
	std::vector<std::string> m_mgr_items;
	int m_mgr_sel = -1;
	int m_name_mode = 0;
	char m_name_buf[256] = {};
	std::string m_mgr_note;
};

} // namespace ui

#endif // S_MU2000_UI_PLAYLIST_VIEW_H
