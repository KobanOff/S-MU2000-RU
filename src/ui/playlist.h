// license:BSD-3-Clause
//
// Модуль работы с файлами плейлистов формата M3U / M3U8 (кодировка UTF-8).
// Отвечает за:
//   - определение папки хранения плейлистов (папка "Playlists" рядом с .exe программы);
//   - поиск всех сохранённых плейлистов;
//   - чтение и запись списков треков с полной поддержкой русских букв в именах и путях.

#ifndef S_MU2000_UI_PLAYLIST_H
#define S_MU2000_UI_PLAYLIST_H

#pragma once

#include "../compat/paths.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace ui::playlist {

// Возвращает путь к папке, в которой запущен исполняемый файл (.exe) программы.
// Используется, чтобы плейлисты всегда лежали рядом с программой, независимо от того,
// откуда был запущен ярлык.
inline std::string exe_dir()
{
#ifdef _WIN32
	wchar_t buf[MAX_PATH] = {};
	DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
	if (len > 0 && len < MAX_PATH) {
		std::filesystem::path p(buf);
		return smu2000::path_to_ansi(p.parent_path());
	}
#endif
	return smu2000::ensure_config_dir();
}

// Путь к стандартному плейлисту (используется основным окном плеера для автосохранения текущей очереди).
inline std::string default_path()
{
	const std::string base = smu2000::ensure_config_dir();
	return base.empty() ? std::string() : smu2000::join(base, "playlist.m3u");
}

// Возвращает путь к папке "Playlists" рядом с программой.
// Если папки ещё нет — автоматически создаёт её.
inline std::string folder_path()
{
	std::string base = exe_dir();
	if (base.empty())
		base = smu2000::ensure_config_dir();
	if (base.empty())
		return std::string();
	const std::string dir = smu2000::join(base, "Playlists");
	smu2000::ensure_dir(dir);
	return dir;
}

// Очищает название плейлиста от символов, запрещённых в именах файлов Windows (\ / : * ? " < > |).
inline std::string sanitize_name(const std::string &raw)
{
	std::string out;
	for (unsigned char c : raw) {
		if (c < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|')
			out.push_back('_');
		else
			out.push_back(char(c));
	}
	while (!out.empty() && (out.back() == ' ' || out.back() == '.'))
		out.pop_back();
	size_t lead = 0;
	while (lead < out.size() && out[lead] == ' ')
		lead++;
	out.erase(0, lead);
	return out;
}

// Формирует полный путь к файлу плейлиста (.m3u8) по его названию.
inline std::string named_path(const std::string &name)
{
	const std::string dir = folder_path();
	const std::string clean = sanitize_name(name);
	if (dir.empty() || clean.empty())
		return std::string();
	return smu2000::join(dir, clean + ".m3u8");
}

// Проверяет, является ли файл плейлистом (.m3u или .m3u8, без учёта регистра букв).
inline bool is_playlist(const std::string &path)
{
	const auto ends = [&](const char *ext) {
		const size_t n = std::char_traits<char>::length(ext);
		if (path.size() < n)
			return false;
		for (size_t i = 0; i < n; i++) {
			char c = path[path.size() - n + i];
			if (c >= 'A' && c <= 'Z')
				c = char(c - 'A' + 'a');
			if (c != ext[i])
				return false;
		}
		return true;
	};
	return ends(".m3u") || ends(".m3u8");
}

// Проверяет, является ли файл поддерживаемой MIDI-композицией (.mid, .midi, .kar, .smf, .rmi).
inline bool is_midi_file(const std::string &path)
{
	const auto ends = [&](const char *ext) {
		const size_t n = std::char_traits<char>::length(ext);
		if (path.size() < n)
			return false;
		for (size_t i = 0; i < n; i++) {
			char c = path[path.size() - n + i];
			if (c >= 'A' && c <= 'Z')
				c = char(c - 'A' + 'a');
			if (c != ext[i])
				return false;
		}
		return true;
	};
	return ends(".mid") || ends(".midi") || ends(".kar") || ends(".smf") || ends(".rmi");
}

// Сканирует папку "Playlists" и возвращает отсортированный по алфавиту список имён плейлистов (без расширения).
inline std::vector<std::string> list_saved()
{
	std::vector<std::string> names;
	const std::string dir = folder_path();
	if (dir.empty())
		return names;
	for (const smu2000::dir_entry &e : smu2000::list_dir(dir)) {
		if (!is_playlist(e.name))
			continue;
		const size_t dot = e.name.find_last_of('.');
		names.push_back(dot == std::string::npos ? e.name : e.name.substr(0, dot));
	}
	std::sort(names.begin(), names.end());
	return names;
}

// Читает список путей к композициям из файла плейлиста.
// Использует std::filesystem::path для корректной работы с кириллицей в Windows.
inline std::vector<std::string> read(const std::string &path)
{
	std::vector<std::string> out;
	std::ifstream in(smu2000::path_from_ansi(path), std::ios::binary);
	if (!in.is_open())
		return out;
	std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	// Удаляем маркер UTF-8 BOM, если он есть в начале файла
	if (text.size() >= 3 && (unsigned char)text[0] == 0xef && (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf)
		text.erase(0, 3);
	const size_t slash = path.find_last_of("/\\");
	const std::string dir = slash == std::string::npos ? std::string() : path.substr(0, slash);
	size_t at = 0;
	while (at < text.size()) {
		size_t end = text.find('\n', at);
		if (end == std::string::npos)
			end = text.size();
		std::string line = text.substr(at, end - at);
		at = end + 1;
		while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
			line.pop_back();
		size_t lead = 0;
		while (lead < line.size() && (line[lead] == ' ' || line[lead] == '\t'))
			lead++;
		line.erase(0, lead);
		// Пропускаем пустые строки и строки комментариев (#EXTM3U и т.п.)
		if (line.empty() || line[0] == '#')
			continue;
		// Если путь относительный — дополняем его папкой самого плейлиста
		const bool absolute = line[0] == '/' || line[0] == '\\' || (line.size() > 2 && line[1] == ':');
		out.push_back(absolute || dir.empty() ? line : smu2000::join(dir, line));
	}
	return out;
}

// Сохраняет список треков в файл плейлиста в формате UTF-8 (#EXTM3U).
// Возвращает true при успешной записи.
inline bool write(const std::string &path, const std::vector<std::string> &paths)
{
	std::string text = "#EXTM3U\n";
	for (const std::string &p : paths)
		if (!p.empty())
			text += p + "\n";
	const std::filesystem::path fp = smu2000::path_from_ansi(path);
	std::ofstream out(fp, std::ios::binary | std::ios::trunc);
	if (!out.is_open())
		return false;
	out.write(text.data(), std::streamsize(text.size()));
	return out.good();
}

} // namespace ui::playlist

#endif // S_MU2000_UI_PLAYLIST_H
