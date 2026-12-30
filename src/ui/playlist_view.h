// license:BSD-3-Clause
//
// Отдельное окно менеджера плейлистов в стиле vanBasco's Karaoke Player.
// Особенности интерфейса и логики:
//   - Двухпанельная компоновка: слева текущий плейлист, справа встроенный браузер папок и MIDI-файлов.
//   - Полная поддержка кириллицы (UTF-8) в названиях песен, папок и именах файлов плейлистов.
//   - Кнопка быстрого перехода к списку дисков ([Диски]) и запоминание последней открытой папки.
//   - Понятные символы на всех кнопках управления ([+], [*], [X], [<], [<<], [>], [>>], [^], [v]).
//   - Полное автосохранение: любое изменение сразу записывается в файл плейлиста (.m3u8) в папку "Playlists"
//     рядом с программой и мгновенно синхронизируется с очередью воспроизведения основного плеера.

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
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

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
			return L"S-MU2000 Плейлисты";
		return L"S-MU2000 Playlists";
	}
	int default_width() const override  { return 840; }
	int default_height() const override { return 540; }
	bool on_drop_files(const std::vector<std::string> &paths) override
	{
		m_dropped_paths.insert(m_dropped_paths.end(), paths.begin(), paths.end());
		return true;
	}

	void draw(xg::model &, const xg_snapshot &, bridge &br) override
	{
		// Первичная инициализация при первом открытии окна
		if (!m_initialized) {
			init_browser_dir();
			refresh_saved_playlists();
			if (!m_saved_names.empty()) {
				m_active_playlist = m_saved_names[0];
				load_manager_items(br, false);
			}
			m_initialized = true;
		}
		// Обработка файлов и папок, перетащенных мышью в окно плейлистов
		if (!m_dropped_paths.empty()) {
			ensure_active_playlist();
			int added = 0;
			for (const std::string &raw : m_dropped_paths) {
				std::error_code ec;
				std::filesystem::path fp = playlist::from_utf8(raw);
				if (std::filesystem::is_directory(fp, ec)) {
					std::vector<std::string> dir_files;
					for (auto it = std::filesystem::directory_iterator(fp, std::filesystem::directory_options::skip_permission_denied, ec);
					     !ec && it != std::filesystem::directory_iterator();
					     it.increment(ec)) {
						if (ec) {
							ec.clear();
							continue;
						}
						std::error_code iec;
						if (it->is_regular_file(iec)) {
							const std::string fpath = playlist::to_utf8(it->path());
							if (playlist::is_midi_file(fpath))
								dir_files.push_back(fpath);
						}
					}
					std::sort(dir_files.begin(), dir_files.end());
					for (const auto &df : dir_files) {
						m_mgr_items.push_back(df);
						added++;
					}
				} else if (playlist::is_playlist(raw)) {
					for (const auto &item : playlist::read(raw)) {
						m_mgr_items.push_back(item);
						added++;
					}
				} else if (playlist::is_midi_file(raw)) {
					m_mgr_items.push_back(raw);
					added++;
				}
			}
			m_dropped_paths.clear();
			if (added > 0) {
				if (m_mgr_sel < 0)
					m_mgr_sel = 0;
				save_manager_items();
				sync_to_player(br, false);
				m_mgr_note = "Перетащено в плейлист: " + std::to_string(added);
			}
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

		// =========================================================================
		// ВЕРХНЯЯ ПАНЕЛЬ: Выбор плейлиста, создание, переименование, удаление
		// =========================================================================
		const std::string active_label = m_active_playlist.empty()
			? std::string("(Нет плейлистов — нажмите [+] Новый)")
			: m_active_playlist;

		ImGui::SetNextItemWidth(fs * 16.0f);
		if (ImGui::BeginCombo("##pl_select", active_label.c_str())) {
			for (const std::string &name : m_saved_names) {
				const bool sel = (m_active_playlist == name);
				if (ImGui::Selectable(name.c_str(), sel)) {
					m_active_playlist = name;
					load_manager_items(br, true);
				}
				if (sel)
					ImGui::SetItemDefaultFocus();
			}
			ImGui::EndCombo();
		}

		ImGui::SameLine();
		if (ImGui::Button("[+] Новый##pl_new")) {
			m_name_mode = 1;
			std::snprintf(m_name_buf, sizeof(m_name_buf), "Мой плейлист");
			ImGui::OpenPopup("##pl_name_popup");
		}

		ImGui::SameLine();
		ImGui::BeginDisabled(m_active_playlist.empty());
		if (ImGui::Button("[*] Переименовать##pl_ren")) {
			m_name_mode = 2;
			std::snprintf(m_name_buf, sizeof(m_name_buf), "%s", m_active_playlist.c_str());
			ImGui::OpenPopup("##pl_name_popup");
		}
		ImGui::SameLine();
		if (ImGui::Button("[X] Удалить##pl_del")) {
			const std::string old_p = playlist::named_path(m_active_playlist);
			if (!old_p.empty()) {
				std::error_code ec;
				std::filesystem::remove(playlist::from_utf8(old_p), ec);
			}
			m_active_playlist.clear();
			m_mgr_items.clear();
			m_mgr_sel = -1;
			refresh_saved_playlists();
			if (!m_saved_names.empty()) {
				m_active_playlist = m_saved_names[0];
				load_manager_items(br, true);
			} else {
				sync_to_player(br, false);
			}
			m_mgr_note = "Плейлист удалён.";
		}
		ImGui::EndDisabled();

#ifdef _WIN32
		ImGui::SameLine();
		if (ImGui::Button("[#] Папка плейлистов##pl_open_dir")) {
			const std::string pdir = playlist::folder_path();
			if (!pdir.empty()) {
				std::wstring wdir = playlist::from_utf8(pdir).wstring();
				ShellExecuteW(nullptr, L"open", wdir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
			}
		}
#endif

		// Всплывающее окно ввода имени плейлиста (Новый / Переименовать)
		if (ImGui::BeginPopupModal("##pl_name_popup", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
			ImGui::TextUnformatted(m_name_mode == 1 ? "Введите название нового плейлиста:" : "Введите новое название плейлиста:");
			ImGui::SetNextItemWidth(fs * 18.0f);
			const bool ok_enter = ImGui::InputText("##pl_name_in", m_name_buf, sizeof(m_name_buf), ImGuiInputTextFlags_EnterReturnsTrue);
			if (ImGui::Button("[OK] Сохранить##pl_popup_ok", ImVec2(fs * 8.5f, 0)) || ok_enter) {
				const std::string clean = playlist::sanitize_name(m_name_buf);
				if (!clean.empty()) {
					const std::string dst = playlist::named_path(clean);
					if (m_name_mode == 1) {
						playlist::write(dst, {});
						m_active_playlist = clean;
						refresh_saved_playlists();
						load_manager_items(br, true);
						m_mgr_note = "Создан плейлист: " + clean;
					} else if (m_name_mode == 2 && !m_active_playlist.empty()) {
						const std::string src = playlist::named_path(m_active_playlist);
						std::error_code ec;
						std::filesystem::rename(playlist::from_utf8(src), playlist::from_utf8(dst), ec);
						if (!ec) {
							m_active_playlist = clean;
							refresh_saved_playlists();
							m_mgr_note = "Переименовано в: " + clean;
						}
					}
				}
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (ImGui::Button("[X] Отмена##pl_popup_cancel", ImVec2(fs * 7.5f, 0)))
				ImGui::CloseCurrentPopup();
			ImGui::EndPopup();
		}

		ImGui::Separator();
		// =========================================================================
		// ОСНОВНАЯ РАБОЧАЯ ОБЛАСТЬ В СТИЛЕ VANBASCO (2 колонки + кнопки по центру)
		// =========================================================================
		const float status_h = ImGui::GetFrameHeightWithSpacing() * 1.4f;
		const float avail_w = ImGui::GetContentRegionAvail().x;
		const float avail_h = ImGui::GetContentRegionAvail().y - status_h;
		const float center_w = fs * 8.5f;
		const float side_w = std::max(fs * 10.0f, (avail_w - center_w - ImGui::GetStyle().ItemSpacing.x * 2.0f) * 0.5f);

		// -------------------------------------------------------------------------
		// ЛЕВАЯ КОЛОНКА: Состав текущего плейлиста
		// -------------------------------------------------------------------------
		ImGui::BeginGroup();
		ImGui::Text("Плейлист (%d):", int(m_mgr_items.size()));
		if (ImGui::BeginChild("##pl_left_list", ImVec2(side_w, avail_h - ImGui::GetFrameHeightWithSpacing()), true)) {
			for (int i = 0; i < int(m_mgr_items.size()); i++) {
				ImGui::PushID(i);
				const std::string fname = playlist::to_utf8(playlist::from_utf8(m_mgr_items[size_t(i)]).filename());
				char row[512];
				std::snprintf(row, sizeof(row), "%d. %s", i + 1, fname.c_str());
				if (ImGui::Selectable(row, m_mgr_sel == i, ImGuiSelectableFlags_AllowDoubleClick)) {
					m_mgr_sel = i;
					if (ImGui::IsMouseDoubleClicked(0)) {
						sync_to_player(br, false);
						m_play.play(size_t(i), br);
					}
				}
				if (ImGui::IsItemHovered())
					ImGui::SetTooltip("%s\n(Двойной клик — играть сразу)", m_mgr_items[size_t(i)].c_str());
				ImGui::PopID();
			}
		}
		ImGui::EndChild();
		ImGui::EndGroup();

		ImGui::SameLine();

		// -------------------------------------------------------------------------
		// ЦЕНТРАЛЬНАЯ ПАНЕЛЬ: Кнопки перекидывания и сортировки (как в vanBasco)
		// -------------------------------------------------------------------------
		ImGui::BeginGroup();
		ImGui::Dummy(ImVec2(center_w, ImGui::GetFrameHeightWithSpacing() + fs * 1.5f));

		const bool has_browser_file = (m_browser_sel >= 0 && m_browser_sel < int(m_browser_entries.size()) && !m_browser_entries[size_t(m_browser_sel)].is_dir);
		const bool has_track = (m_mgr_sel >= 0 && m_mgr_sel < int(m_mgr_items.size()));

		// [<] Добавить выделенный файл из проводника справа
		ImGui::BeginDisabled(!has_browser_file);
		if (ImGui::Button("[<] Добавить##btn_add_one", ImVec2(center_w, 0))) {
			add_track_to_playlist(m_browser_entries[size_t(m_browser_sel)].full_path, br);
		}
		ImGui::EndDisabled();

		// [<<] Добавить все MIDI-файлы из открытой справа папки
		if (ImGui::Button("[<<] Вся папка##btn_add_all", ImVec2(center_w, 0))) {
			ensure_active_playlist();
			int added = 0;
			for (const auto &entry : m_browser_entries) {
				if (!entry.is_dir) {
					m_mgr_items.push_back(entry.full_path);
					added++;
				}
			}
			if (added > 0) {
				if (m_mgr_sel < 0)
					m_mgr_sel = 0;
				save_manager_items();
				sync_to_player(br, false);
				m_mgr_note = "Добавлено файлов из папки: " + std::to_string(added);
			}
		}

		ImGui::Dummy(ImVec2(0, fs * 0.6f));

		// [>] Убрать выбранную песню из плейлиста
		ImGui::BeginDisabled(!has_track);
		if (ImGui::Button("[>] Убрать##btn_rem_one", ImVec2(center_w, 0))) {
			m_mgr_items.erase(m_mgr_items.begin() + m_mgr_sel);
			if (m_mgr_sel >= int(m_mgr_items.size()))
				m_mgr_sel = int(m_mgr_items.size()) - 1;
			save_manager_items();
			sync_to_player(br, false);
			m_mgr_note = "Композиция удалена из списка.";
		}
		ImGui::EndDisabled();

		// [>>] Очистить весь плейлист
		ImGui::BeginDisabled(m_mgr_items.empty());
		if (ImGui::Button("[>>] Очистить##btn_rem_all", ImVec2(center_w, 0))) {
			m_mgr_items.clear();
			m_mgr_sel = -1;
			save_manager_items();
			sync_to_player(br, false);
			m_mgr_note = "Плейлист очищен.";
		}
		ImGui::EndDisabled();

		ImGui::Dummy(ImVec2(0, fs * 0.8f));

		// [^] Поднять песню выше в списке
		ImGui::BeginDisabled(!has_track || m_mgr_sel == 0);
		if (ImGui::Button("[^] Вверх##btn_move_up", ImVec2(center_w, 0))) {
			std::swap(m_mgr_items[size_t(m_mgr_sel)], m_mgr_items[size_t(m_mgr_sel - 1)]);
			m_mgr_sel--;
			save_manager_items();
			sync_to_player(br, false);
		}
		ImGui::EndDisabled();

		// [v] Опустить песню ниже в списке
		ImGui::BeginDisabled(!has_track || m_mgr_sel + 1 >= int(m_mgr_items.size()));
		if (ImGui::Button("[v] Вниз##btn_move_dn", ImVec2(center_w, 0))) {
			std::swap(m_mgr_items[size_t(m_mgr_sel)], m_mgr_items[size_t(m_mgr_sel + 1)]);
			m_mgr_sel++;
			save_manager_items();
			sync_to_player(br, false);
		}
		ImGui::EndDisabled();

		ImGui::EndGroup();

		ImGui::SameLine();

		// -------------------------------------------------------------------------
		// ПРАВАЯ КОЛОНКА: Встроенный проводник по папкам и MIDI-файлам диска
		// -------------------------------------------------------------------------
		ImGui::BeginGroup();
		if (ImGui::SmallButton("[Диски]##btn_drives")) {
			show_drives();
		}
		ImGui::SameLine();
		ImGui::Text("Папка: %s", m_browser_dir.empty() ? "Диски компьютера" : m_browser_dir.c_str());

		if (ImGui::BeginChild("##pl_right_browser", ImVec2(side_w, avail_h - ImGui::GetFrameHeightWithSpacing()), true)) {
			// Пункт возврата на уровень вверх ("..")
			if (!m_browser_dir.empty()) {
				if (ImGui::Selectable("[..] Назад (на уровень выше)##dir_up", false, ImGuiSelectableFlags_AllowDoubleClick)) {
					if (ImGui::IsMouseDoubleClicked(0)) {
						navigate_up();
					}
				}
			}

			for (int i = 0; i < int(m_browser_entries.size()); i++) {
				ImGui::PushID(i);
				const auto &entry = m_browser_entries[size_t(i)];
				std::string label = entry.is_dir
					? ("[Папка] " + entry.display_name)
					: ("[MIDI]  " + entry.display_name);

				if (ImGui::Selectable(label.c_str(), m_browser_sel == i, ImGuiSelectableFlags_AllowDoubleClick)) {
					m_browser_sel = i;
					if (ImGui::IsMouseDoubleClicked(0)) {
						if (entry.is_dir) {
							open_browser_dir(entry.full_path);
							ImGui::PopID();
							break;
						} else {
							add_track_to_playlist(entry.full_path, br);
						}
					}
				}
				ImGui::PopID();
			}
		}
		ImGui::EndChild();
		ImGui::EndGroup();

		// =========================================================================
		// НИЖНЯЯ СТРОКА СОСТОЯНИЯ И КНОПКА ЗАПУСКА ВОСПРОИЗВЕДЕНИЯ
		// =========================================================================
		ImGui::BeginDisabled(m_mgr_items.empty());
		if (ImGui::Button("[>] Играть плейлист##btn_play_now")) {
			sync_to_player(br, true);
			m_mgr_note = "Воспроизведение запущено.";
		}
		ImGui::EndDisabled();

		if (!m_mgr_note.empty()) {
			ImGui::SameLine();
			ImGui::TextColored(ImVec4(0.55f, 0.90f, 0.60f, 1.0f), "%s", m_mgr_note.c_str());
		}

		ImGui::End();
	}

private:
	struct browser_item {
		std::string display_name;
		std::string full_path;
		bool is_dir = false;
	};

	// Если ни один плейлист ещё не создан — автоматически создаёт "Мой плейлист"
	void ensure_active_playlist()
	{
		if (!m_active_playlist.empty())
			return;
		m_active_playlist = "Мой плейлист";
		playlist::write(playlist::named_path(m_active_playlist), m_mgr_items);
		refresh_saved_playlists();
	}

	// Добавляет одну песню в текущий плейлист, сохраняет на диск и обновляет плеер
	void add_track_to_playlist(const std::string &path, bridge &br)
	{
		ensure_active_playlist();
		m_mgr_items.push_back(path);
		m_mgr_sel = int(m_mgr_items.size()) - 1;
		save_manager_items();
		sync_to_player(br, false);
		const std::string fname = playlist::to_utf8(playlist::from_utf8(path).filename());
		m_mgr_note = "Добавлено: " + fname;
	}

	// Передаёт актуальный список песен из менеджера в основной плеер
	// (конвертируя пути из UTF-8 в системную кодировку плеера)
	void sync_to_player(bridge &br, bool start_playing)
	{
		m_play.clear();
		for (const std::string &p : m_mgr_items) {
			std::string err;
			const std::string sys_path = smu2000::path_to_ansi(playlist::from_utf8(p));
			m_play.add(sys_path, err, nullptr);
		}
		if (start_playing && !m_play.list().empty())
			m_play.play(0, br);
	}

	// Обновляет список имён сохранённых плейлистов из папки Playlists
	void refresh_saved_playlists()
	{
		m_saved_names = playlist::list_saved();
		if (!m_active_playlist.empty()) {
			if (std::find(m_saved_names.begin(), m_saved_names.end(), m_active_playlist) == m_saved_names.end())
				m_active_playlist.clear();
		}
	}

	// Загружает песни выбранного плейлиста из файла на диске
	void load_manager_items(bridge &br, bool sync_player)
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
		if (sync_player)
			sync_to_player(br, false);
	}

	// Автоматически сохраняет текущий список песен на диск
	void save_manager_items()
	{
		if (m_active_playlist.empty())
			return;
		const std::string p = playlist::named_path(m_active_playlist);
		if (!p.empty())
			playlist::write(p, m_mgr_items);
	}

	// Путь к файлу, где запоминается последняя открытая папка с музыкой
	std::string last_dir_file() const
	{
		const std::string dir = playlist::folder_path();
		return dir.empty() ? std::string() : playlist::to_utf8(playlist::from_utf8(dir) / "last_dir.txt");
	}

	// Инициализирует встроенный браузер файлов (восстанавливает последнюю папку или открывает диски)
	void init_browser_dir()
	{
		const std::string lf = last_dir_file();
		if (!lf.empty()) {
			std::ifstream in(playlist::from_utf8(lf), std::ios::binary);
			std::string saved_dir;
			if (in.is_open() && std::getline(in, saved_dir)) {
				while (!saved_dir.empty() && (saved_dir.back() == '\r' || saved_dir.back() == '\n'))
					saved_dir.pop_back();
				std::error_code ec;
				if (!saved_dir.empty() && std::filesystem::exists(playlist::from_utf8(saved_dir), ec)) {
					open_browser_dir(saved_dir);
					return;
				}
			}
		}
		show_drives();
	}

	// Показывает список всех логических дисков компьютера (C:\, D:\, M:\...)
	void show_drives()
	{
		m_browser_dir.clear();
		m_browser_entries.clear();
		m_browser_sel = -1;
#ifdef _WIN32
		DWORD mask = GetLogicalDrives();
		for (int i = 0; i < 26; i++) {
			if (mask & (1 << i)) {
				std::string drv;
				drv.push_back(char('A' + i));
				drv += ":\\";
				m_browser_entries.push_back({ drv, drv, true });
			}
		}
#else
		open_browser_dir("/");
#endif
	}

	// Открывает указанную папку во встроенном браузере и запоминает её
	void open_browser_dir(const std::string &dir_path)
	{
		m_browser_entries.clear();
		m_browser_sel = -1;
		m_browser_dir = dir_path;

		// Сохраняем путь к последней открытой папке
		const std::string lf = last_dir_file();
		if (!lf.empty()) {
			std::ofstream out(playlist::from_utf8(lf), std::ios::binary | std::ios::trunc);
			if (out.is_open())
				out << dir_path;
		}

		std::error_code ec;
		std::filesystem::path p = playlist::from_utf8(dir_path);
		if (!std::filesystem::exists(p, ec) || !std::filesystem::is_directory(p, ec))
			return;

		std::vector<browser_item> dirs;
		std::vector<browser_item> files;

		for (auto it = std::filesystem::directory_iterator(p, std::filesystem::directory_options::skip_permission_denied, ec);
		     !ec && it != std::filesystem::directory_iterator();
		     it.increment(ec)) {
			if (ec) {
				ec.clear();
				continue;
			}
			const auto &entry = *it;
			std::string full = playlist::to_utf8(entry.path());
			std::string name = playlist::to_utf8(entry.path().filename());
			if (name.empty() || name[0] == '.')
				continue;

			std::error_code item_ec;
			if (entry.is_directory(item_ec)) {
				dirs.push_back({ name, full, true });
			} else if (!item_ec && entry.is_regular_file(item_ec) && (playlist::is_midi_file(name) || playlist::is_playlist(name))) {
				files.push_back({ name, full, false });
			}
		}

		auto by_name = [](const browser_item &a, const browser_item &b) { return a.display_name < b.display_name; };
		std::sort(dirs.begin(), dirs.end(), by_name);
		std::sort(files.begin(), files.end(), by_name);

		m_browser_entries.insert(m_browser_entries.end(), dirs.begin(), dirs.end());
		m_browser_entries.insert(m_browser_entries.end(), files.begin(), files.end());
	}

	// Переходит на уровень выше в проводнике (или показывает список дисков)
	void navigate_up()
	{
		std::filesystem::path p = playlist::from_utf8(m_browser_dir);
		std::filesystem::path parent = p.parent_path();
		if (parent.empty() || parent == p) {
			show_drives();
			return;
		}
		open_browser_dir(playlist::to_utf8(parent));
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

	// Переменные встроенного проводника папок (правая панель)
	std::string m_browser_dir;
	std::vector<browser_item> m_browser_entries;
	int m_browser_sel = -1;
	std::vector<std::string> m_dropped_paths;

};

} // namespace ui

#endif // S_MU2000_UI_PLAYLIST_VIEW_H
