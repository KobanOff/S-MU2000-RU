// license:BSD-3-Clause
//
// Запись и чтение списка композиций MIDI-плеера (issue #211). Формат M3U (обычный текст по одному файлу
// на строку, понятный другим плеерам). Кодировка UTF-8, заголовок "#EXTM3U". Строки, начинающиеся с #,
// пропускаются. Относительные пути читаются от папки, где лежит файл плейлиста. GUI сохраняет текущий
// список в playlist.m3u в папке настроек при каждом изменении и загружает его обратно при запуске.

#ifndef S_MU2000_UI_PLAYLIST_H
#define S_MU2000_UI_PLAYLIST_H

#pragma once

#include "../compat/paths.h"

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace ui::playlist {

// Путь к файлу playlist.m3u в папке настроек (пустая строка, если папку не удалось создать)
inline std::string default_path()
{
	const std::string base = smu2000::ensure_config_dir();
	return base.empty() ? std::string() : smu2000::join(base, "playlist.m3u");
}

// Папка для пользовательских сохранённых плейлистов (playlists/)
inline std::string folder_path()
{
	const std::string base = smu2000::ensure_config_dir();
	if (base.empty())
		return std::string();
	const std::string dir = smu2000::join(base, "playlists");
	smu2000::ensure_dir(dir);
	return dir;
}

// Замена символов, недопустимых в имени файла, на '_'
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

// Формирование полного пути к файлу плейлиста (.m3u8) по его имени
inline std::string named_path(const std::string &name)
{
	const std::string dir = folder_path();
	const std::string clean = sanitize_name(name);
	if (dir.empty() || clean.empty())
		return std::string();
	return smu2000::join(dir, clean + ".m3u8");
}

// Проверка расширения .m3u / .m3u8 (без учёта регистра) 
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

// Список имён сохранённых плейлистов (без расширения, по алфавиту) 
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

// Чтение плейлиста. Возвращает список путей к файлам (пустой список, если файл не удалось прочитать) 
inline std::vector<std::string> read(const std::string &path)
{
	std::vector<std::string> out;
	std::FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
		return out;
	std::string text;
	char buf[8192];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0 && text.size() < (8u << 20))
		text.append(buf, n);
	std::fclose(f);
	if (text.size() >= 3 && u8(text[0]) == 0xef && u8(text[1]) == 0xbb && u8(text[2]) == 0xbf)
		text.erase(0, 3);                       // Метка порядка байтов (BOM) для UTF-8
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
		if (line.empty() || line[0] == '#')
			continue;
		// Если путь не является абсолютным (/…, C:\…, \\…), считаем его относительно папки, где лежит файл плейлиста
		const bool absolute = line[0] == '/' || line[0] == '\\' || (line.size() > 2 && line[1] == ':');
		out.push_back(absolute || dir.empty() ? line : smu2000::join(dir, line));
	}
	return out;
}

// Запись плейлиста в файл. Возвращает true при успехе
inline bool write(const std::string &path, const std::vector<std::string> &paths)
{
	std::string text = "#EXTM3U\n";
	for (const std::string &p : paths)
		if (!p.empty())
			text += p + "\n";
	const std::string tmp = path + ".tmp";
	std::FILE *f = std::fopen(tmp.c_str(), "wb");
	if (!f)
		return false;
	const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
	if (std::fclose(f) != 0 || !ok) {
		std::remove(tmp.c_str());
		return false;
	}
	std::remove(path.c_str());
	return std::rename(tmp.c_str(), path.c_str()) == 0;
}

} // namespace ui::playlist

#endif // S_MU2000_UI_PLAYLIST_H
