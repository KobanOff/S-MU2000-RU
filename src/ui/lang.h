// license:BSD-3-Clause
//
// Язык пользовательского интерфейса, общий для строк панелей (ui/texts.h)
// и текстов справки ImGui (ui/xg_ui.cpp).
//
// На каждый язык приходится один код, выбираемый один раз при запуске. Приоритет:
//
//   1. Параметр командной строки --lang <код> (закрепляется: editor.ini не может его перекрыть)
//   2. Строка lang= в файле editor.ini (выпадающий список справки записывает её обратно,
//      поэтому выбор сохраняется; см. xgui::help_checkbox)
//   3. Системная локаль: японский, если LC_ALL/LC_MESSAGES/LANG/LANGUAGE указывают на ja,
//      иначе английский (и другие добавленные языки). Если переменные окружения пусты,
//      запрашивается ОС: GetUserDefaultLocaleName в Windows, CFLocale в macOS (у приложений,
//      запущенных через Finder, нет переменной LANG). В обычном Unix такого хранилища нет —
//      там родным механизмом служат переменные окружения (бэкенд локалей SDL в Unix читает
//      только LANG/LANGUAGE, поэтому SDL ничего не даст и притянет зависимость от SDL
//      в консольные плагины без интерфейса и автономные утилиты).
//
// Добавление провайдера локали ОС: бэкенд сообщает тег локали ОС по умолчанию через
// lang_detail::os_locale_provider, регистрируемый до вызова main() (pc_window.cpp в Windows,
// pc_window_mac.mm в macOS). В Linux провайдер не регистрируется: проверка переменных
// окружения ниже является для него штатным путём. Сопоставление тега с нашими таблицами
// остаётся здесь, поэтому добавление нового языка никогда не затрагивает бэкенды.
//
// Добавление языка: добавьте его код в LANG_CODES (и отображаемое имя в LANG_NAMES под тем же
// индексом), добавьте src/ui/texts_<код>.h с тем же набором полей, подключите его в ui::texts(),
// расширьте таблицы HELP в xg_ui.cpp, затем запустите python3 tools/check_texts.py.
// Достаточно перекомпиляции; во время работы ничего с диска не загружается.
//
// Файл намеренно сделан только заголовочным (header-only) и без внешних зависимостей:
// здесь нет windows.h, CoreFoundation и SDL — этот файл подключает каждая единица трансляции
// панелей, поэтому платформенные заголовки остаются в платформенных файлах. Ни одному
// сборочному файлу ни на одной платформе не требуется новый исходник.

#ifndef S_MU2000_UI_LANG_H
#define S_MU2000_UI_LANG_H

#pragma once

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>

#include "compat/paths.h"

namespace ui {

// ЕДИНЫЙ список языков интерфейса: UI_LANG_LIST(X), по одному X(код, "имя") на язык.
// Он генерируется (ui/lang_list.inc) из locale/languages.json скриптом
// tools/locale_tool.py; перечисление, коды, отображаемые имена, счётчик и диспетчеризация
// texts() выводятся из него автоматически. Добавление языка — это папка в locale/ и запись
// в том файле (см. locale/README.md), а не правка этого файла.
//
// Английский язык должен оставаться в списке: он используется как запасной, если для нужного
// языка нет таблицы, а также для любых строк, пропущенных при частичном переводе.
#include "ui/lang_list.inc"
enum class lang : int {
#define X(code, name) code,
	UI_LANG_LIST(X)
#undef X
};

inline constexpr const char *LANG_CODES[] = {
#define X(code, name) #code,
	UI_LANG_LIST(X)
#undef X
};
inline constexpr const char *LANG_NAMES[] = {
#define X(code, name) name,
	UI_LANG_LIST(X)
#undef X
};
inline constexpr int NLANG =
    int(sizeof(LANG_CODES) / sizeof(LANG_CODES[0]));

// Поиск по основному подтегу ("fr" для "fr_FR.UTF-8", "en-US"; списки "LANGUAGE"
// используют здесь свой первый элемент, вызывающий код разбивает их заранее). -1, если нет в списке.
inline constexpr int find_lang_code(std::string_view code)
{
	for (int i = 0; i < NLANG; i++)
		if (std::string_view(LANG_CODES[i]) == code)
			return i;
	return -1;
}

// Английский язык используется как запасной: он обязан оставаться в списке.
static_assert(find_lang_code("en") >= 0, "English must stay in UI_LANG_LIST");

inline int lang_index(lang l) { return int(l); }

inline const char *lang_code(lang l)
{
	const int i = int(l);
	return (i >= 0 && i < NLANG) ? LANG_CODES[i] : LANG_CODES[1];
}

inline const char *lang_name(lang l)
{
	const int i = int(l);
	return (i >= 0 && i < NLANG) ? LANG_NAMES[i] : LANG_NAMES[1];
}

// Строгое сопоставление для --lang и editor.ini (опечатка должна быть видна, поэтому
// угадывание по префиксу здесь не применяется). Возвращает false, если код не найден.
inline bool lang_try_parse(const char *code, lang &out)
{
	if (!code || !*code)
		return false;
	const int i = find_lang_code(code);
	if (i < 0)
		return false;
	out = lang(i);
	return true;
}

namespace lang_detail {

inline bool is_c_locale(const char *v)
{
	return v && (!std::strcmp(v, "C") || !std::strcmp(v, "POSIX"));
}

// Локаль ОС по умолчанию в виде тега ("ja-JP", "en-US", "ru-RU" и т. д.; "" если ОС
// ничего не сообщает). По одному провайдеру на платформу, регистрируется бэкендом
// pc_window этой платформы до вызова main():
//
//   Windows  src/ui/pc_window.cpp      GetUserDefaultLocaleName
//   macOS    src/ui/pc_window_mac.mm   CFLocale (у приложений из Finder нет переменной LANG)
//   Linux    нет: штатным механизмом служат переменные окружения (бэкенд локалей SDL в Unix
//            читает только LANG/LANGUAGE, поэтому SDL ничего не даст и притянет зависимость
//            от SDL в консольные плагины без интерфейса)
//
// Исполняемые файлы без бэкенда (консольные утилиты вроде render, которые обращаются
// к texts() через bootcache.h/engine.h) просто не имеют провайдера и используют переменные
// окружения — стандартный механизм для CLI-утилит. Тот же шаблон, что и у
// pc_window::set_drop_handler: регистрация во время выполнения, без правок сборочных файлов
// и зависимостей компоновки. Строго один бэкенд на исполняемый файл.
using os_locale_provider = std::string (*)();
inline os_locale_provider &os_locale_provider_slot()
{
	static os_locale_provider p = nullptr;
	return p;
}
inline void set_os_locale_provider(os_locale_provider p)
{
	os_locale_provider_slot() = p;
}
// Бэкенды запускают это в статическом инициализаторе:
// `static const os_locale_registrar r(query);`
struct os_locale_registrar {
	explicit os_locale_registrar(os_locale_provider p) { set_os_locale_provider(p); }
};

} // конец пространства имён lang_detail

// Основной языковой подтег тега локали: "fr" для "fr_FR.UTF-8",
// "ja" для "ja-JP" или "Japanese_Japan.932", "ru" для "ru-RU" или "Russian_Russia.1251".
inline std::string primary_subtag(const char *tag)
{
	if (!tag || !*tag)
		return {};
	if (!std::strncmp(tag, "Japanese", 8) || !std::strncmp(tag, "japanese", 8))
		return "ja";
	if (!std::strncmp(tag, "Russian", 7) || !std::strncmp(tag, "russian", 7))
		return "ru";
	std::string out;
	for (const char *p = tag; *p; p++) {
		if (*p == '_' || *p == '-' || *p == '.' || *p == '@')
			break;
		char c = *p;   // Теги локали в ASCII; приводим к нижнему регистру вручную
		if (c >= 'A' && c <= 'Z')
			c += char('a' - 'A');
		out += c;
	}
	return out;
}
// Язык интерфейса определяется по локали: каждый кандидат (переменные окружения, затем
// провайдер ОС) даёт свой основной подтег, и побеждает первый подтег, найденный в списке.
// Ни один язык здесь не прописан жёстко, поэтому новая запись в UI_LANG_LIST подхватывается
// автоматически; отсутствующий или неизвестный/пустой/C тег откатывается к английскому.
inline lang locale_default_lang()
{
	const char *keys[] = { "LC_ALL", "LC_MESSAGES", "LANG", "LANGUAGE" };
	for (const char *k : keys) {
		const char *v = std::getenv(k);
		if (!v || !*v || lang_detail::is_c_locale(v))
			continue;
		// LANGUAGE может содержать список через двоеточие ("fr:ja"); проверяем по порядку.
		const char *at = v;
		for (;;) {
			const char *colon = std::strchr(at, ':');
			const std::string sub = primary_subtag(
			    colon ? std::string(at, colon).c_str() : at);
			const int i = find_lang_code(sub);
			if (i >= 0)
				return lang(i);
			if (!colon)
				break;
			at = colon + 1;
		}
	}
	// Переменные окружения пусты (в GUI-процессах Windows и приложениях из Finder нет LANG);
	// запрашиваем локаль ОС через бэкенд pc_window.
	if (lang_detail::os_locale_provider_slot()) {
		const int i = find_lang_code(
		    primary_subtag(lang_detail::os_locale_provider_slot()().c_str()));
		if (i >= 0)
			return lang(i);
	}
	return lang::en;
}

// editor.ini находится рядом с gui.ini (compat/paths.h); выпадающий список справки
// управляет строкой lang=, а эта функция только читает её при запуске.
inline std::string editor_ini_path()
{
	const std::string dir = smu2000::config_dir();
	if (dir.empty())
		return {};
	return smu2000::join(dir, "editor.ini");
}

inline bool editor_ini_lang(std::string &code_out)
{
	const std::string path = editor_ini_path();
	if (path.empty())
		return false;
	FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
		return false;
	char line[256];
	bool found = false;
	while (std::fgets(line, sizeof(line), f)) {
		line[std::strcspn(line, "\r\n")] = 0;
		if (!std::strncmp(line, "lang=", 5)) {
			code_out = line + 5;
			found = true;
		}
	}
	std::fclose(f);
	return found;
}
namespace lang_detail {

inline lang &slot()
{
	static lang s = lang::en;
	return s;
}
inline bool &ready()
{
	static bool b = false;
	return b;
}
inline bool &pinned()
{
	static bool b = false;
	return b;
}
inline std::string &flag()
{
	static std::string s;
	return s;
}

inline void resolve()
{
	if (ready())
		return;
	ready() = true;
	lang l = lang::en;
	if (!flag().empty()) {
		if (lang_try_parse(flag().c_str(), l)) {
			slot() = l;
			return;
		}
		std::string want;
		for (const char *c : LANG_CODES)
			want += (want.empty() ? "" : "|") + std::string(c);
		std::fprintf(stderr, "--lang: unknown language '%s' (want %s)\n",
		             flag().c_str(), want.c_str());
	}
	std::string code;
	if (editor_ini_lang(code) && lang_try_parse(code.c_str(), l)) {
		slot() = l;
		return;
	}
	slot() = locale_default_lang();
}

} // конец пространства имён lang_detail

inline lang get_lang()
{
	lang_detail::resolve();
	return lang_detail::slot();
}

inline int help_lang_index() { return int(get_lang()); }

// Английский язык используется, если не выбран японский: запасной вариант для двуязычных
// мест (тексты справки, подсказки), чтобы будущие языки показывали английский, а не японский.
inline bool show_english() { return get_lang() != lang::ja; }

// Выбор пользователя или параметра --lang: с этого момента имеет приоритет над editor.ini.
inline void set_lang(lang l)
{
	lang_detail::slot() = l;
	lang_detail::ready() = true;
	lang_detail::pinned() = true;
}

// Возвращает true, если язык уже задан через --lang или список справки (editor.ini не должен его перезаписать).
inline bool lang_pinned() { return lang_detail::pinned(); }

// Применяет строку lang= из editor.ini, если язык ещё не закреплён через --lang (или список в окне).
inline void apply_ini_lang(const char *code)
{
	if (lang_pinned())
		return;
	lang l = lang::en;
	if (lang_try_parse(code, l))
		lang_detail::slot() = l;
}

// Запоминает значение --lang для предстоящего определения языка (пусто, если флаг не передан)
// и закрепляет его: принудительно заданный язык имеет приоритет над editor.ini сейчас и позже
// (последующее чтение editor.ini не должно переключать язык в уже запущенной сессии, иначе
// смешаются зафиксированные заголовки окон и перерисованные строки). Неизвестные коды выводят
// предупреждение и ничего не закрепляют, откатываясь к ini, а затем к системной локали.
inline void pin_flag_lang(const char *code)
{
	lang l = lang::en;
	if (!code || !*code)
		return;
	if (!lang_try_parse(code, l)) {
		static bool warned = false;
		if (!warned) {
			warned = true;
			std::string want;
			for (int i = 0; i < NLANG; i++) {
				if (i)
					want += '|';
				want += LANG_CODES[i];
			}
			std::fprintf(stderr, "--lang: unknown language '%s' (want %s)\n",
			             code, want.c_str());
		}
		return;
	}
	lang_detail::flag() = code;
	lang_detail::pinned() = true;
}

// Определяет язык из разобранного значения --lang (пусто, если флаг не передан).
// Вызывается один раз в каждом main сразу после того, как общий парсер заполнил
// tool_args::lang, и до любого обращения к texts(). Приоритет: --lang, затем
// lang= в editor.ini, затем системная локаль.
inline void init_lang(const char *flag_code_or_null)
{
	pin_flag_lang(flag_code_or_null);
	(void)get_lang();
}

} // конец пространства имён ui

#endif // S_MU2000_UI_LANG_H
