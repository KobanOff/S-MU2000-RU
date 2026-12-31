// license:BSD-3-Clause
//
// Шрифты интерфейса и панели: основной и жирный (Bold) для каждой платформы
// (выбирается первое совпадение из списка семейств).
//
// Panel.cpp также использует байты шрифта напрямую, не подключая бэкенды рендера.

#ifndef S_MU2000_UI_FONT_FILE_H
#define S_MU2000_UI_FONT_FILE_H

#pragma once

#include "imgui.h"

#include "ui/lang.h"

#include <cstddef>
#include "font_check.h"

#include <cstdio>
#include <cstring>
#include <functional>
#include <string>
#include <vector>

// Данные одного начертания шрифта: путь к файлу или массив байтов из GDI на Windows.
struct face_bytes {
	std::vector<unsigned char> data;
	int                        face = 0;    // индекс внутри коллекции TTC; 0 для обычного шрифта
	float                      em = 1.0f;   // коэффициент масштабирования hhea относительно em
};

struct face_offer {
	std::string                 path;
	std::function<face_bytes()> fetch;
	bool                        japanese = true;   // false: запасной вариант только с латиницей (Linux)
};

// Семейства шрифтов в порядке приоритета.
static const char *const cjk_families[] = {
	"Hiragino Sans",
	"Hiragino Kaku Gothic ProN",
	"Hiragino Kaku Gothic Pro",
	"Hiragino Sans GB",
	"Osaka",
	"Yu Gothic",
	"MS PGothic",
	"Noto Sans CJK JP",
	"Noto Sans CJK",
	"Noto Sans JP",
	"Source Han Sans",
	"IPAGothic",
	"IPAPGothic",
	"VL Gothic",
	"Takao Gothic",
	"MS Gothic",
};

inline constexpr ImWchar cjk_fullwidth_ranges[] = { 0xFF00, 0xFFEF, 0 };
inline constexpr ImWchar cjk_english_ranges[] = { 0x20, 0xFF, 0xFF00, 0xFFEF, 0 };
inline constexpr ImWchar cjk_intl_extra_ranges[] = {
	0x00A0, 0x024F, // Расширенная латиница (Европа, Турция и др.)
	0x0600, 0x06FF, // Арабский алфавит
	0xFB50, 0xFDFF, // Арабские формы представления A
	0xFE70, 0xFEFF, // Арабские формы представления B
	0
};


#if defined(_WIN32)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// Приоритетный список шрифтов Windows (Segoe UI первым для поддержки кириллицы).
static const char *const cjk_wanted_families[] = {
	"Segoe UI", "Yu Gothic UI", "Yu Gothic", "Meiryo UI", "Meiryo",
	"MS Gothic", "MS UI Gothic", "MS PGothic",
};

static int CALLBACK cjk_collect_family(const LOGFONTA *lf, const TEXTMETRICA *,
                                       DWORD, LPARAM param)
{
	auto *names = reinterpret_cast<std::vector<std::string> *>(param);
	const std::string name = lf->lfFaceName;
	if (name.empty())
		return 1;
	for (const std::string &have : *names)
		if (have == name)
			return 1;
	names->push_back(name);
	return 1;
}
// Вспомогательные функции чтения big-endian заголовков TrueType.
static unsigned cjk_tt16(const unsigned char *p)
{
	return (unsigned(p[0]) << 8) | p[1];
}

static unsigned cjk_tt32(const unsigned char *p)
{
	return (unsigned(p[0]) << 24) | (unsigned(p[1]) << 16) |
	       (unsigned(p[2]) << 8) | p[3];
}

// Возвращает насыщенность (usWeightClass) начертания по смещению off (400 — обычный, 700 — жирный).
static int cjk_face_weight_at(const unsigned char *d, size_t n, size_t off)
{
	if (off + 12 > n)
		return -1;
	const unsigned tables = cjk_tt16(d + off + 4);
	for (unsigned i = 0; i < tables; i++) {
		const size_t rec = off + 12 + size_t(i) * 16;
		if (rec + 16 > n)
			return -1;
		if (cjk_tt32(d + rec) != 0x4F532F32u)   // таблица 'OS/2'
			continue;
		const size_t at = cjk_tt32(d + rec + 8);
		if (at + 6 > n)
			return -1;
		return int(cjk_tt16(d + at + 4));
	}
	return -1;
}

// Смещения всех шрифтов внутри коллекции TTC (или 0 для одиночного шрифта).
static size_t cjk_face_offsets(const unsigned char *d, size_t n,
                               size_t *offs, size_t cap)
{
	if (n < 12 || cap == 0)
		return 0;
	if (cjk_tt32(d) != 0x74746366u) {           // не 'ttcf': один шрифт
		offs[0] = 0;
		return 1;
	}
	if (n < 16)
		return 0;
	const unsigned count = cjk_tt32(d + 8);
	if (count == 0 || count > cap || 12 + size_t(count) * 4 > n)
		return 0;
	for (unsigned i = 0; i < count; i++) {
		const size_t off = cjk_tt32(d + 12 + size_t(i) * 4);
		if (off + 12 > n)
			return 0;
		offs[i] = off;
	}
	return count;
}

static int cjk_ts16(const unsigned char *p)
{
	return int(short((unsigned(p[0]) << 8) | p[1]));
}

// Коэффициент масштабирования hhea относительно em для корректного размера шрифта.
static float cjk_em_scale(const unsigned char *d, size_t n, size_t off)
{
	unsigned upm = 0;
	int ha = 0, hd = 0;
	if (off + 12 <= n) {
		const unsigned tables = cjk_tt16(d + off + 4);
		for (unsigned i = 0; i < tables; i++) {
			const size_t rec = off + 12 + size_t(i) * 16;
			if (rec + 16 > n)
				break;
			const unsigned tag = cjk_tt32(d + rec);
			const size_t at = cjk_tt32(d + rec + 8);
			if (tag == 0x68656164u && at + 20 <= n)        // таблица 'head'
				upm = cjk_tt16(d + at + 18);
			else if (tag == 0x68686561u && at + 8 <= n) {  // таблица 'hhea'
				ha = cjk_ts16(d + at + 4);
				hd = cjk_ts16(d + at + 6);
			}
		}
	}
	if (!upm || ha - hd <= 0)
		return 1.0f;
	const float k = float(ha - hd) / float(upm);
	return k >= 0.5f && k <= 2.0f ? k : 1.0f;
}
// Читает байты шрифта из контекста устройства GDI.
static bool cjk_get_font_bytes(HDC dc, DWORD tag, std::vector<unsigned char> &data)
{
	const DWORD size = GetFontData(dc, tag, 0, nullptr, 0);
	if (!size || size == DWORD(GDI_ERROR))
		return false;
	data.resize(size);
	const bool ok = GetFontData(dc, tag, 0, data.data(), DWORD(data.size())) != GDI_ERROR;
	if (!ok)
		data.clear();
	return ok;
}

// Загружает коллекцию шрифтов через GDI и выбирает начертание с ближайшим весом.
static face_bytes cjk_gdi_bytes(const char *family, int weight, bool bold)
{
	HFONT font = CreateFontA(-13, 0, 0, 0, weight, FALSE, FALSE, FALSE,
	                         DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
	                         CLEARTYPE_QUALITY, VARIABLE_PITCH, family);
	if (!font)
		return {};
	face_bytes out;
	if (HDC dc = CreateCompatibleDC(nullptr)) {
		const HGDIOBJ was = SelectObject(dc, font);
		TEXTMETRICA tm{};
		const int target = GetTextMetricsA(dc, &tm) && tm.tmWeight
		                     ? int(tm.tmWeight)
		                     : (bold ? FW_BOLD : FW_NORMAL);
		if (!cjk_get_font_bytes(dc, 0x66637474u /* 'ttcf' */, out.data))
			cjk_get_font_bytes(dc, 0, out.data);
		SelectObject(dc, was);
		DeleteDC(dc);
		if (!out.data.empty()) {
			size_t offs[32];
			const size_t count =
			    cjk_face_offsets(out.data.data(), out.data.size(), offs, 32);
			if (!count)
				out.data.clear();
			else {
				size_t best = 0, best_off = offs[0];
				unsigned gap = ~0u;
				for (size_t i = 0; i < count; i++) {
					const int w = cjk_face_weight_at(out.data.data(),
					                                 out.data.size(), offs[i]);
					if (w < 0)
						continue;
					const unsigned d = unsigned(abs(w - target));
					if (d < gap) {
						gap = d;
						best = i;
						best_off = offs[i];
					}
				}
				out.em = cjk_em_scale(out.data.data(), out.data.size(), best_off);
				out.face = int(best);
			}
		}
	}
	DeleteObject(font);
	return out;
}

// Формирует список доступных шрифтов Windows по приоритету.
inline void cjk_offers(bool bold, std::vector<face_offer> &out)
{
	HDC dc = CreateCompatibleDC(nullptr);
	LOGFONTA filter = {};
	filter.lfCharSet = DEFAULT_CHARSET;
	filter.lfWeight  = FW_DONTCARE;
	std::vector<std::string> families;
	EnumFontFamiliesExA(dc, &filter, cjk_collect_family,
	                    reinterpret_cast<LPARAM>(&families), 0);
	if (dc)
		DeleteDC(dc);
	std::vector<std::string> ordered;
	for (const char *want : cjk_wanted_families)
		for (const std::string &have : families)
			if (_stricmp(have.c_str(), want) == 0)
				ordered.push_back(have);
	for (const std::string &have : families) {
		bool promoted = false;
		for (const std::string &first : ordered)
			promoted = promoted || first == have;
		if (!promoted)
			ordered.push_back(have);
	}
	const int weight = bold ? FW_BOLD : FW_DONTCARE;
	for (const std::string &family : ordered)
		out.push_back({ std::string(),
		                [family, weight, bold] {
			                return cjk_gdi_bytes(family.c_str(), weight, bold);
		                } });
}
// Возвращает путь к системной папке шрифтов Windows.
inline std::string windows_font_dir()
{
	char dir[MAX_PATH] = {};
	const UINT n = GetWindowsDirectoryA(dir, sizeof(dir));
	if (n == 0 || n >= sizeof(dir))
		return {};
	return std::string(dir) + "\\Fonts\\";
}

// Проверяет, доступен ли файл шрифта для чтения.
inline bool font_file_readable(const std::string &path)
{
	const HANDLE h = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
	                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (h == INVALID_HANDLE_VALUE)
		return false;
	char head[4];
	DWORD got = 0;
	const bool ok = ReadFile(h, head, sizeof(head), &got, nullptr) && got == sizeof(head);
	CloseHandle(h);
	return ok;
}

// Загружает шрифт для окон редактора на Windows (кириллица + японские иероглифы одновременно).
inline ImFont *add_cjk_editor_font(ImFontAtlas *atlas, float px = 16.0f)
{
	static const char *const FILES[] = { "segoeui.ttf", "YuGothM.ttc", "meiryo.ttc", "msgothic.ttc" };
	static const char *const JP_FILES[] = { "YuGothM.ttc", "YuGothR.ttc", "meiryo.ttc", "msgothic.ttc" };
	ImFontConfig cfg;
	cfg.Flags |= ImFontFlags_NoLoadError;
	cfg.GlyphRanges = (ui::get_lang() == ui::lang::ja) ? atlas->GetGlyphRangesJapanese() : atlas->GetGlyphRangesCyrillic();
	const std::string dir = windows_font_dir();
	for (const char *name : FILES) {
		const std::string path = dir + name;
		if (dir.empty() || !font_file_readable(path))
			continue;
		if (ImFont *font = atlas->AddFontFromFileTTF(path.c_str(), px, &cfg)) {
			// Если основной шрифт — Segoe UI (без японских символов), догружаем японский шрифт поверх
			if (ui::get_lang() != ui::lang::ja && std::strcmp(name, "segoeui.ttf") == 0) {
				ImFontConfig jp_cfg;
				jp_cfg.Flags |= ImFontFlags_NoLoadError;
				jp_cfg.MergeMode = true;
				jp_cfg.GlyphRanges = atlas->GetGlyphRangesJapanese();
				for (const char *jp_name : JP_FILES) {
					const std::string jp_path = dir + jp_name;
					if (font_file_readable(jp_path) && atlas->AddFontFromFileTTF(jp_path.c_str(), px, &jp_cfg))
						break;
				}
			}
			return font;
		}
	}
	return atlas->AddFontDefault();
}


#elif defined(__APPLE__)

#include <CoreText/CoreText.h>

// Поиск пути к файлу шрифта по имени семейства через CoreText.
static std::string cjk_family_path(const char *family)
{
	CFStringRef cf = CFStringCreateWithCString(nullptr, family, kCFStringEncodingUTF8);
	if (!cf)
		return {};
	const void *keys[]   = { kCTFontFamilyNameAttribute };
	const void *values[] = { cf };
	CFDictionaryRef attrs = CFDictionaryCreate(nullptr, keys, values, 1,
	                                           &kCFTypeDictionaryKeyCallBacks,
	                                           &kCFTypeDictionaryValueCallBacks);
	CFRelease(cf);
	if (!attrs)
		return {};
	CTFontDescriptorRef desc = CTFontDescriptorCreateWithAttributes(attrs);
	CFRelease(attrs);
	if (!desc)
		return {};
	CFURLRef url = (CFURLRef)CTFontDescriptorCopyAttribute(desc, kCTFontURLAttribute);
	CFRelease(desc);
	if (!url)
		return {};
	char buf[1024] = {};
	std::string path;
	if (CFURLGetFileSystemRepresentation(url, true, (UInt8 *)buf, sizeof(buf)))
		path = buf;
	CFRelease(url);
	return path;
}

inline void cjk_offers(bool bold, std::vector<face_offer> &out)
{
	for (const char *family : cjk_families) {
		const std::string path =
			bold ? cjk_family_path((std::string(family) + " W6").c_str())
			     : cjk_family_path(family);
		if (!path.empty())
			out.push_back({ path, {} });
	}
}

#else

#include <fontconfig/fontconfig.h>
#include <algorithm>
// ---- подбор шрифта на Linux -------------------------------------------------

static void cjk_add_file(std::vector<std::string> &out, const FcPattern *font)
{
	FcChar8 *file = nullptr;
	if (FcPatternGetString(font, FC_FILE, 0, &file) != FcResultMatch || !file)
		return;
	std::string path = reinterpret_cast<const char *>(file);
	if (std::find(out.begin(), out.end(), path) == out.end())
		out.push_back(std::move(path));
}

static std::vector<std::string> cjk_fontconfig_match(const char *family, bool bold)
{
	std::vector<std::string> paths;
	for (int pass = 0; pass < 2; pass++) {
		FcPattern *pat = FcPatternCreate();
		if (!pat)
			return paths;
		FcPatternAddString(pat, FC_FAMILY,
		                   reinterpret_cast<const FcChar8 *>(family));
		if (!pass)
			FcPatternAddInteger(pat, FC_WEIGHT,
			                    bold ? FC_WEIGHT_BOLD : FC_WEIGHT_REGULAR);
		FcFontSet *set = FcFontList(nullptr, pat, nullptr);
		if (set) {
			for (int i = 0; i < set->nfont; i++)
				cjk_add_file(paths, set->fonts[i]);
			FcFontSetDestroy(set);
		}
		FcPatternDestroy(pat);
	}
	return paths;
}

static std::vector<std::string> cjk_fontconfig_scan(std::initializer_list<const char *> langs)
{
	std::vector<std::string> found;
	FcPattern *pat = FcPatternCreate();
	if (!pat)
		return found;
	FcLangSet *set = FcLangSetCreate();
	for (const char *tag : langs)
		FcLangSetAdd(set, reinterpret_cast<const FcChar8 *>(tag));
	FcPatternAddLangSet(pat, FC_LANG, set);
	FcLangSetDestroy(set);
	FcFontSet *faces = FcFontList(nullptr, pat, nullptr);
	FcPatternDestroy(pat);
	if (!faces)
		return found;
	for (int i = 0; i < faces->nfont; i++)
		cjk_add_file(found, faces->fonts[i]);
	FcFontSetDestroy(faces);
	return found;
}

static std::vector<std::string> cjk_fontconfig_any()
{
	return cjk_fontconfig_scan({ "ja", "en" });
}

static std::vector<std::string> cjk_fontconfig_japanese()
{
	return cjk_fontconfig_scan({ "ja" });
}

static std::vector<std::string> cjk_fontconfig_sans()
{
	std::vector<std::string> paths;
	FcPattern *pat = FcPatternCreate();
	if (!pat)
		return paths;
	FcPatternAddString(pat, FC_FAMILY,
	                   reinterpret_cast<const FcChar8 *>("sans-serif"));
	FcPatternAddDouble(pat, FC_SIZE, 16.0);
	FcConfigSubstitute(nullptr, pat, FcMatchPattern);
	FcDefaultSubstitute(pat);
	FcResult res = FcResultNoMatch;
	if (FcFontSet *sorted = FcFontSort(nullptr, pat, FcTrue, nullptr, &res)) {
		for (int i = 0; i < sorted->nfont && paths.size() < 24; i++)
			cjk_add_file(paths, sorted->fonts[i]);
		FcFontSetDestroy(sorted);
	}
	FcPatternDestroy(pat);
	return paths;
}

#if !defined(_WIN32) && !defined(__APPLE__)
inline bool cjk_primary_covers_japanese = true;
#endif
inline void cjk_offers(bool bold, std::vector<face_offer> &out)
{
#if !defined(_WIN32) && !defined(__APPLE__)
	cjk_primary_covers_japanese = true;
#endif
	for (const char *family : cjk_families)
		for (std::string &path : cjk_fontconfig_match(family, bold))
			out.push_back({ std::move(path), {}, true });
	for (std::string &path : cjk_fontconfig_any())
		out.push_back({ std::move(path), {}, true });
	for (std::string &path : cjk_fontconfig_sans())
		out.push_back({ std::move(path), {}, false });
}

#endif

// ---- загрузка первого подходящего шрифта ------------------------------------

static bool cjk_read_file(const std::string &path, std::vector<unsigned char> &data)
{
	FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
		return false;
	unsigned char buf[65536];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0)
		data.insert(data.end(), buf, buf + n);
	std::fclose(f);
	return !data.empty();
}

// Проверка, сможет ли растеризатор ImGui прочитать этот шрифт.
static bool cjk_readable(const face_bytes &got)
{
#if !defined(_WIN32) && !defined(__APPLE__)
	return ui::font_parses(got.data.data(), got.data.size(), got.face);
#else
	(void)got;
	return true;
#endif
}

static bool cjk_offer_bytes(const face_offer &offer, face_bytes &out)
{
	if (offer.fetch)
		out = offer.fetch();
	else if (!cjk_read_file(offer.path, out.data))
		return false;
	return !out.data.empty();
}

// Загружает первый подходящий шрифт в память один раз на весь процесс.
inline const void *cjk_face_data(bool bold, size_t &bytes, int &face, float &em)
{
	static bool walked[2] = { false, false };
	static face_bytes kept[2];
	const int slot = bold ? 1 : 0;
	if (!walked[slot]) {
		walked[slot] = true;
		std::vector<face_offer> offers;
		cjk_offers(bold, offers);
		for (face_offer &offer : offers) {
			face_bytes got;
			if (cjk_offer_bytes(offer, got) && cjk_readable(got)) {
#if !defined(_WIN32) && !defined(__APPLE__)
				if (!bold)
					cjk_primary_covers_japanese = offer.japanese;
#endif
				kept[slot] = std::move(got);
				break;
			}
		}
	}
	bytes = kept[slot].data.size();
	face = kept[slot].face;
	em = kept[slot].em;
	return kept[slot].data.empty() ? nullptr : kept[slot].data.data();
}

inline const void *cjk_font_data(size_t &bytes, int &face, float &em)
{
	return cjk_face_data(false, bytes, face, em);
}

// То же самое для жирного (Bold) начертания.
inline const void *cjk_bold_font_data(size_t &bytes, int &face, float &em)
{
	return cjk_face_data(true, bytes, face, em);
}
// Коэффициент масштабирования высоты глифов относительно em.
inline float cjk_face_em(bool bold)
{
	size_t bytes = 0;
	int face = 0;
	float em = 1.0f;
	cjk_face_data(bold, bytes, face, em);
	return em;
}

#if !defined(_WIN32) && !defined(__APPLE__)
inline const void *cjk_japanese_only_data(size_t &bytes, int &face, float &em)
{
	static bool walked = false;
	static face_bytes kept;
	if (!walked) {
		walked = true;
		for (const std::string &path : cjk_fontconfig_japanese()) {
			face_offer o;
			o.path = path;
			face_bytes got;
			if (cjk_offer_bytes(o, got) && cjk_readable(got)) {
				kept = std::move(got);
				break;
			}
		}
	}
	bytes = kept.data.size();
	face = kept.face;
	em = kept.em;
	return kept.data.empty() ? nullptr : kept.data.data();
}
#endif

// Добавляет шрифт в атлас ImGui с нужным диапазоном символов (японский, кириллица или латиница).
inline ImFont *add_cjk_font(ImFontAtlas *atlas, float px = 16.0f, bool bold = false)
{
	size_t bytes = 0;
	int face = 0;
	float em = 1.0f;
	const void *data = bold ? cjk_bold_font_data(bytes, face, em) : cjk_font_data(bytes, face, em);
	if (!data && bold) {
		size_t regular = 0;
		data = cjk_font_data(regular, face, em);
		bytes = regular;
	}
	if (data) {
		ImFontConfig cfg;
		cfg.FontDataOwnedByAtlas = false;
		cfg.FontNo = face;
		cfg.GlyphRanges = (ui::get_lang() == ui::lang::ja) ? atlas->GetGlyphRangesJapanese()
		                : (ui::get_lang() == ui::lang::ru) ? atlas->GetGlyphRangesCyrillic()
		                                                   : cjk_english_ranges;
		if (ImFont *font = atlas->AddFontFromMemoryTTF(
		        const_cast<void *>(data), int(bytes), px, &cfg))
			return font;
	}
	return atlas->AddFontDefault();
}

// Вспомогательная загрузка японского начертания на Windows (Yu Gothic UI / Meiryo / MS Gothic)
#if defined(_WIN32)
inline const void *cjk_win_japanese_data(bool bold, size_t &bytes, int &face, float &em)
{
	static bool walked[2] = { false, false };
	static face_bytes kept[2];
	const int slot = bold ? 1 : 0;
	if (!walked[slot]) {
		walked[slot] = true;
		static const char *const jp_families[] = {
			"Yu Gothic UI", "Yu Gothic", "Meiryo UI", "Meiryo",
			"MS UI Gothic", "MS Gothic", "MS PGothic",
		};
		const int weight = bold ? FW_BOLD : FW_DONTCARE;
		for (const char *fam : jp_families) {
			face_bytes got = cjk_gdi_bytes(fam, weight, bold);
			if (!got.data.empty()) {
				kept[slot] = std::move(got);
				break;
			}
		}
	}
	bytes = kept[slot].data.size();
	face = kept[slot].face;
	em = kept[slot].em;
	return kept[slot].data.empty() ? nullptr : kept[slot].data.data();
}
#endif

// Основной шрифт пользовательского интерфейса (кнопки и окна редактора).
// Загружает основной шрифт (с кириллицей) и догружает поверх него японские иероглифы (MergeMode),
// чтобы на любом языке интерфейса одновременно читались и русские, и японские надписи без ромбиков.
inline ImFont *add_cjk_ui_font(ImFontAtlas *atlas, float px = 16.0f, bool bold = false)
{
	ImFont *primary = add_cjk_font(atlas, px, bold);
	if (!primary)
		return primary;

	// Если уже выбран японский язык, японские глифы уже загружены в primary
	if (ui::get_lang() == ui::lang::ja)
		return primary;

	size_t bytes = 0;
	int face = 0;
	float em = 1.0f;
	const void *extra = nullptr;

#if defined(_WIN32)
	extra = cjk_win_japanese_data(bold, bytes, face, em);
#elif !defined(__APPLE__)
	if (!cjk_primary_covers_japanese)
		extra = cjk_japanese_only_data(bytes, face, em);
#endif

	if (extra && bytes > 0) {
		ImFontConfig cfg;
		cfg.FontDataOwnedByAtlas = false;
		cfg.FontNo = face;
		cfg.MergeMode = true;
		cfg.GlyphRanges = atlas->GetGlyphRangesJapanese();
		atlas->AddFontFromMemoryTTF(const_cast<void *>(extra), int(bytes), px, &cfg);
	}
#if defined(_WIN32)
	{
		const std::string dir = windows_font_dir();
		if (!dir.empty()) {
			auto try_merge = [&](const char *const *files, size_t count, const ImWchar *ranges) {
				ImFontConfig mcfg;
				mcfg.Flags |= ImFontFlags_NoLoadError;
				mcfg.MergeMode = true;
				mcfg.GlyphRanges = ranges;
				for (size_t i = 0; i < count; i++) {
					const std::string p = dir + files[i];
					if (font_file_readable(p) && atlas->AddFontFromFileTTF(p.c_str(), px, &mcfg))
						break;
				}
			};
			static const char *const cn_files[] = { "msyh.ttc", "msyh.ttf", "simhei.ttf" };
			try_merge(cn_files, 3, atlas->GetGlyphRangesChineseSimplifiedCommon());

			static const char *const kr_files[] = { "malgun.ttf", "gulim.ttc" };
			try_merge(kr_files, 2, atlas->GetGlyphRangesKorean());

			static const char *const intl_files[] = { "segoeui.ttf", "tahoma.ttf", "arial.ttf" };
			try_merge(intl_files, 3, cjk_intl_extra_ranges);
		}
	}
#endif
	
	return primary;
}

// Вызывается перед NewFrame для дозагрузки японских глифов при переключении языка.
inline void ensure_cjk_ui_fonts(ImFontAtlas *atlas)
{
	if (ui::get_lang() != ui::lang::ja) return;
	std::vector<ImFontConfig> pending;
	for (const auto &source : atlas->Sources) {
		if (source.GlyphRanges != cjk_fullwidth_ranges && source.GlyphRanges != cjk_english_ranges) continue;
		bool merged = false;
		for (const auto &other : atlas->Sources)
			merged |= other.DstFont == source.DstFont && other.GlyphRanges == atlas->GetGlyphRangesJapanese();
		if (!merged) pending.push_back(source);
	}
	for (const auto &source : pending) {
		ImFontConfig cfg;
		cfg.FontDataOwnedByAtlas = false;
		cfg.FontNo = source.FontNo;
		cfg.MergeMode = true;
		cfg.DstFont = source.DstFont;
		cfg.GlyphRanges = atlas->GetGlyphRangesJapanese();
		atlas->AddFontFromMemoryTTF(source.FontData, source.FontDataSize, source.SizePixels, &cfg);
	}
}

#endif // S_MU2000_UI_FONT_FILE_H
