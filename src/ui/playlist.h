// license:BSD-3-Clause
//
// Модуль работы с файлами плейлистов формата M3U / M3U8 (кодировка UTF-8).
// Обеспечивает корректную работу с русскими буквами в именах файлов и путях на Windows.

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

// Перевод пути std::filesystem::path в строку UTF-8 (понятную для ImGui и русских имён файлов)
inline std::string to_utf8(const std::filesystem::path &p)
{
	const auto u8 = p.u8string();
	return std::string(reinterpret_cast<const char *>(u8.data()), u8.size());
}

// Перевод строки UTF-8 обратно в путь std::filesystem::path для открытия/сохранения файлов в Windows
inline std::filesystem::path from_utf8(const std::string &s)
{
	return std::filesystem::path(std::u8string(
		reinterpret_cast<const char8_t *>(s.data()),
		reinterpret_cast<const char8_t *>(s.data() + s.size())));
}

// Возвращает папку, где лежит сама программа (.exe), в кодировке UTF-8
inline std::string exe_dir()
{
#ifdef _WIN32
	wchar_t buf[MAX_PATH] = {};
	DWORD len = GetModuleFileNameW(nullptr, buf, MAX_PATH);
	if (len > 0 && len < MAX_PATH) {
		return to_utf8(std::filesystem::path(buf).parent_path());
	}
#endif
	return smu2000::ensure_config_dir();
}

// Путь к стандартному автосохраняемому списку основного плеера
inline std::string default_path()
{
	const std::string base = smu2000::ensure_config_dir();
	return base.empty() ? std::string() : smu2000::join(base, "playlist.m3u");
}

// Папка "Playlists" рядом с программой (.exe). Если её нет — создаёт автоматически.
inline std::string folder_path()
{
	const std::string base = exe_dir();
	if (base.empty())
		return std::string();
	std::filesystem::path dir = from_utf8(base) / "Playlists";
	std::error_code ec;
	std::filesystem::create_directories(dir, ec);
	return to_utf8(dir);
}

// Очищает название плейлиста от символов, запрещённых в именах файлов Windows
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

// Формирует полный путь к файлу плейлиста (.m3u8) в кодировке UTF-8
inline std::string named_path(const std::string &name)
{
	const std::string dir = folder_path();
	const std::string clean = sanitize_name(name);
	if (dir.empty() || clean.empty())
		return std::string();
	return to_utf8(from_utf8(dir) / from_utf8(clean + ".m3u8"));
}

// Проверка расширения плейлиста (.m3u / .m3u8)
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

// Проверка расширения MIDI-файла (.mid, .midi, .kar, .smf, .rmi)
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

// Возвращает отсортированный список имён всех сохранённых плейлистов (в UTF-8)
inline std::vector<std::string> list_saved()
{
	std::vector<std::string> names;
	const std::string dir = folder_path();
	if (dir.empty())
		return names;
	std::error_code ec;
	for (const auto &entry : std::filesystem::directory_iterator(from_utf8(dir), ec)) {
		if (!entry.is_regular_file(ec))
			continue;
		const std::string fname = to_utf8(entry.path().filename());
		if (!is_playlist(fname))
			continue;
		names.push_back(to_utf8(entry.path().stem()));
	}
	std::sort(names.begin(), names.end());
	return names;
}

// Читает список путей к трекам из файла плейлиста (UTF-8)
inline std::vector<std::string> read(const std::string &path)
{
	std::vector<std::string> out;
	std::ifstream in(from_utf8(path), std::ios::binary);
	if (!in.is_open())
		return out;
	std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
	if (text.size() >= 3 && (unsigned char)text[0] == 0xef && (unsigned char)text[1] == 0xbb && (unsigned char)text[2] == 0xbf)
		text.erase(0, 3);
	const std::filesystem::path base_dir = from_utf8(path).parent_path();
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
		if (line.empty() || line[0] == '#')
			continue;
		const bool absolute = line[0] == '/' || line[0] == '\\' || (line.size() > 2 && line[1] == ':');
		out.push_back(absolute || base_dir.empty() ? line : to_utf8(base_dir / from_utf8(line)));
	}
	return out;
}

// Записывает плейлист в файл (UTF-8 с меткой BOM, чтобы Блокнот и другие плееры тоже читали русские буквы)
inline bool write(const std::string &path, const std::vector<std::string> &paths)
{
	std::string text = "\xEF\xBB\xBF#EXTM3U\n";
	for (const std::string &p : paths)
		if (!p.empty())
			text += p + "\n";
	std::ofstream out(from_utf8(path), std::ios::binary | std::ios::trunc);
	if (!out.is_open())
		return false;
	out.write(text.data(), std::streamsize(text.size()));
	return out.good();
}

} // namespace ui::playlist

#endif // S_MU2000_UI_PLAYLIST_H
