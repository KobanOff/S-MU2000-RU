// license:BSD-3-Clause
//
// Порядок поиска каталога с ROM-файлами. Плагин (src/vst3/engine.cpp) и графический интерфейс (gui)
// ищут их в одинаковом порядке (issue #89).
//
// Что именно считается «каталогом с ROM-файлами» (какие файлы должны присутствовать), определено
// в roms_dir.h. Здесь реализованы только порядок поиска и чтение/запись файла roms.txt, в котором
// сохраняется выбранный пользователем путь.
//
//   1. Корневой каталог программы (на уровень выше bin/, где лежат gui.exe и DLL):
//      ../roms, .. и ../roms.txt
//   2. Переменная среды S_MU2000_ROMS
//   3. Пользовательский каталог настроек (config_dir): путь из roms.txt, подпапка roms, сам каталог.
//      ~/Documents/S-MU2000/roms
//   4. Рядом с исполняемым файлом (или DLL плагина): ../Resources, ../Resources/roms, roms,
//      сам каталог бинарника, а также файл roms.txt рядом с ними
//   5. Только для gui: подпапка roms в текущем рабочем каталоге
//   6. Общесистемный каталог (shared_config_dir): roms.txt, roms, сам каталог

#ifndef S_MU2000_ROM_SEARCH_H
#define S_MU2000_ROM_SEARCH_H

#pragma once

#include "compat/paths.h"
#include "roms_dir.h"

#include <cstdio>
#include <string>
#include <vector>

namespace smu2000 {

// Читает путь из файла roms.txt (только первую строку). Если файла нет — возвращает пустую строку
inline std::string read_roms_pointer(const std::string &path)
{
	std::FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
		return {};
	char line[1024] = {};
	if (!std::fgets(line, sizeof(line), f)) {
		std::fclose(f);
		return {};
	}
	std::fclose(f);
	std::string s(line);
	// Удаляем метку BOM, которую добавляет «Блокнот» и подобные редакторы — из-за неё путь не распознаётся
	if (s.size() >= 3 && (unsigned char)s[0] == 0xef && (unsigned char)s[1] == 0xbb &&
	    (unsigned char)s[2] == 0xbf)
		s.erase(0, 3);
	while (!s.empty() && (s.back() == '\r' || s.back() == '\n' || s.back() == ' ' || s.back() == '\t'))
		s.pop_back();
	return s;
}

// Записывает выбранный пользователем каталог с ROM-файлами в roms.txt в папке настроек
// (после этого его автоматически используют и gui, и плагины)
inline bool write_roms_pointer(const std::string &dir, std::string &err)
{
	const std::string conf = ensure_config_dir();
	if (conf.empty()) {
		err = "no settings directory";
		return false;
	}
	const std::string path = join(conf, "roms.txt");
	std::FILE *f = std::fopen(path.c_str(), "wb");
	if (!f) {
		err = "cannot write " + path;
		return false;
	}
	std::fprintf(f, "%s\n", dir.c_str());
	std::fclose(f);
	return true;
}

// Ищет каталог с ROM-файлами. Возвращает найденный путь или пустую строку (проверенные пути
// построчно записываются в tried). image_dir — каталог исполняемого файла (или DLL плагина).
// Если with_cwd == true, дополнительно проверяется подпапка roms в текущем рабочем каталоге (для gui)
inline std::string find_roms(const std::string &image_dir, bool with_cwd, std::string &tried)
{
	std::vector<std::string> cand;

	// 1. В первую очередь проверяем корневой каталог программы (на уровень выше bin/)
	if (!image_dir.empty()) {
		cand.push_back(join(image_dir, "../roms"));
		cand.push_back(join(image_dir, ".."));
		const std::string root_note = read_roms_pointer(join(image_dir, "../roms.txt"));
		if (!root_note.empty())
			cand.push_back(root_note);
	}

	// 2. Переменная среды S_MU2000_ROMS
	const std::string ev = env("S_MU2000_ROMS");
	if (!ev.empty())
		cand.push_back(ev);

	// 3. Пользовательские каталоги настроек
	const std::string local = config_dir();
	if (!local.empty()) {
		const std::string note = read_roms_pointer(join(local, "roms.txt"));
		if (!note.empty())
			cand.push_back(note);
		cand.push_back(join(local, "roms"));
		cand.push_back(local);
	}
	const std::string home = home_dir();
	if (!home.empty())
		cand.push_back(join(home, "Documents/S-MU2000/roms"));

	// 4. Каталог самого исполняемого файла (bin/) и ../Resources
	if (!image_dir.empty()) {
		cand.push_back(join(image_dir, "../Resources"));
		cand.push_back(join(image_dir, "../Resources/roms"));
		cand.push_back(join(image_dir, "roms"));
		cand.push_back(image_dir);
		const std::string notes[2] = { join(image_dir, "../Resources/roms.txt"), join(image_dir, "roms.txt") };
		for (const std::string &p : notes) {
			const std::string s = read_roms_pointer(p);
			if (!s.empty())
				cand.push_back(s);
		}
	}

	// 5. Подпапка roms в текущем рабочем каталоге (если gui запущен рядом с roms)
	if (with_cwd)
		cand.push_back("roms");

	// 6. Общесистемные каталоги (общие для всех пользователей компьютера)
	const std::string shared = shared_config_dir();
	if (!shared.empty()) {
		const std::string note = read_roms_pointer(join(shared, "roms.txt"));
		if (!note.empty())
			cand.push_back(note);
		cand.push_back(join(shared, "roms"));
		cand.push_back(shared);
	}

	for (const std::string &c : cand) {
		// Преобразование fs::path из байтов ANSI в локалях, отличных от UTF-8 (например, cp1251),
		// вызывает исключение и прерывает поиск. Поэтому строим путь через wchar_t
		const fs::path p = path_from_ansi(full_path(c));
		if (has_roms(p))
			return path_to_ansi(p);
		tried += "  " + p.string() + "\n";
	}
	return {};
}

// Проверяет, содержит ли выбранный пользователем каталог ROM-файлы (сам каталог или подпапка roms).
// Возвращает валидный путь или пустую строку
inline std::string accept_roms_choice(const std::string &picked)
{
	if (picked.empty())
		return {};
	const fs::path p = path_from_ansi(full_path(picked));
	if (has_roms(p))
		return path_to_ansi(p);
	if (has_roms(p / "roms"))
		return path_to_ansi(p / "roms");
	return {};
}

} // namespace smu2000

#endif // S_MU2000_ROM_SEARCH_H
