// license:BSD-3-Clause
//
// Преобразование строк. Исходный код написан в UTF-8, поэтому при передаче в Windows
// его нужно переводить в UTF-16. **Если передать UTF-8 напрямую в API с суффиксом A
// (например, AppendMenuA), система примет его за CP932 и появятся кракозябры**.
//
// То же самое с именами устройств: получаем их через API с суффиксом W и переводим в UTF-8.
// Тогда внутри программы всё будет единообразно в UTF-8.

#ifndef S_MU2000_UI_TEXT_H
#define S_MU2000_UI_TEXT_H

#pragma once

#include <string>

// Весь этот заголовок предназначен только для Windows: to_wide/to_utf8 вызывают
// MultiByteToWideChar и WideCharToMultiByte, а dlg_filter формирует строку в UTF-16 для
// диалога выбора файлов Win32. На macOS файлы, подключающие его (midi_in.cpp,
// midi_out.cpp, pc_window.cpp), сами являются Windows-специфичными, так что защита здесь
// ничего им не стоит; а общий с другой платформой файл сразу выдаст ошибку. Защите место
// здесь, где находится зависимость, а не в каждом вызывающем файле.
#ifdef _WIN32
#include <windows.h>

namespace ui {

inline std::wstring to_wide(const std::string &utf8)
{
	if (utf8.empty())
		return {};
	const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()),
	                                  nullptr, 0);
	if (n <= 0)
		return {};
	std::wstring out(size_t(n), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), out.data(), n);
	return out;
}

inline std::string to_utf8(const wchar_t *w)
{
	if (!w || !*w)
		return {};
	const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	if (n <= 1)
		return {};
	std::string out(size_t(n - 1), '\0');   // без завершающего нуля
	WideCharToMultiByte(CP_UTF8, 0, w, -1, out.data(), n, nullptr, nullptr);
	return out;
}

// Фильтр диалога выбора файлов из переведённых описаний: "описание (шаблон)" NUL
// "шаблон" NUL, в конце двойной NUL. Шаблоны (*.img) остаются без перевода;
// to_wide явно считает байты, поэтому встроенные символы NUL сохраняются.
inline std::wstring dlg_filter(const char *desc1, const char *pat1,
                               const char *desc2 = nullptr, const char *pat2 = nullptr)
{
	std::string n;
	const auto one = [&](const char *d, const char *p) {
		n += d;
		n += " (";
		n += p;
		n += ')';
		n += '\0';
		n += p;
		n += '\0';
	};
	one(desc1, pat1);
	if (desc2 && pat2)
		one(desc2, pat2);
	n += '\0';
	return to_wide(n);
}

} // namespace ui

#endif // _WIN32

#endif // S_MU2000_UI_TEXT_H
