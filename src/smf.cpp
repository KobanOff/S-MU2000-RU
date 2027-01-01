// license:BSD-3-Clause
//
// Загрузка SMF (Standard MIDI File). См. описание в smf.h.

#include "compat/cli_text.h"
#include "smf.h"

// Библиотека uchardet для автоматического определения кодировок текста
#include "uchardet.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace smf {

// Определяет номер порта (0..3 для A..D) по названию MIDI-трека.
// Возвращает -1, если название трека не содержит указания порта.
int port_from_track_name(const std::string &raw)
{
	std::string s;
	for (char c : raw)
		if (c != 0)
			s += char(std::tolower(u8(c)));
	while (!s.empty() && (s.back() == ' ' || s.back() == '\t'))
		s.pop_back();
	size_t i = 0;
	while (i < s.size() && s[i] == ' ')
		i++;
	auto sep = [&]() { while (i < s.size() && (s[i] == ' ' || s[i] == '-' || s[i] == '_')) i++; };
	bool part = false;
	if (s.compare(i, 4, "part") == 0) {
		part = true;
		i += 4;
		sep();
	}
	if (i >= s.size() || s[i] < 'a' || s[i] > 'd')
		return -1;
	const int port = s[i++] - 'a';
	sep();
	// Дальше должно быть либо пусто (только форма вида «PartA»), либо номер канала 1–16
	if (i == s.size())
		return part ? port : -1;
	int n = 0, digits = 0;
	while (i < s.size() && s[i] >= '0' && s[i] <= '9' && digits < 3) {
		n = n * 10 + (s[i++] - '0');
		digits++;
	}
	if (!digits || n < 1 || n > 16)
		return -1;
	if (i == s.size())
		return port;
	// Если после номера идёт название тембра («A01-FrHorn 2», «B10 Shroud»), распознаём порт
	// только при наличии 2-значного номера и разделителя (чтобы не спутать с названием вроде «B3 Organ»)
	if (digits == 2 && (s[i] == '-' || s[i] == ' ' || s[i] == '_' || s[i] == ':'))
		return port;
	return -1;
}

namespace {
// Чтение 32-битного и 16-битного целого в формате Big-Endian
u32 be32(const u8 *p) { return (u32(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
u16 be16(const u8 *p) { return u16((p[0] << 8) | p[1]); }

// Поддерживаемые кодировки текста и заголовков внутри MIDI/KAR файлов
enum class text_encoding {
	utf8,
	cp1251,
	cp866,
	koi8r,
	shift_jis,
	korean,
	gbk,
	big5,
	arabic,
	latin1
};

// Кодирует одну кодовую точку Unicode (cp) в последовательность байтов UTF-8
void append_utf8(std::string &out, u32 cp)
{
	if (cp < 0x80) {
		out.push_back(char(cp));
	} else if (cp < 0x800) {
		out.push_back(char(0xc0 | (cp >> 6)));
		out.push_back(char(0x80 | (cp & 0x3f)));
	} else if (cp < 0x10000) {
		out.push_back(char(0xe0 | (cp >> 12)));
		out.push_back(char(0x80 | ((cp >> 6) & 0x3f)));
		out.push_back(char(0x80 | (cp & 0x3f)));
	} else {
		out.push_back(char(0xf0 | (cp >> 18)));
		out.push_back(char(0x80 | ((cp >> 12) & 0x3f)));
		out.push_back(char(0x80 | ((cp >> 6) & 0x3f)));
		out.push_back(char(0x80 | (cp & 0x3f)));
	}
}

// Переводит строку из однобайтовой кодировки Windows-1251 (кириллица) в UTF-8
std::string cp1251_to_utf8(const std::string &raw)
{
	static const u16 table[128] = {
		0x0402, 0x0403, 0x201A, 0x0453, 0x201E, 0x2026, 0x2020, 0x2021,
		0x20AC, 0x2030, 0x0409, 0x2039, 0x040A, 0x040C, 0x040B, 0x040F,
		0x0452, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
		0x0020, 0x2122, 0x0459, 0x203A, 0x045A, 0x045C, 0x045B, 0x045F,
		0x00A0, 0x040E, 0x045E, 0x0408, 0x00A4, 0x0490, 0x00A6, 0x00A7,
		0x0401, 0x00A9, 0x0404, 0x00AB, 0x00AC, 0x00AD, 0x00AE, 0x0407,
		0x00B0, 0x00B1, 0x0406, 0x0456, 0x0491, 0x00B5, 0x00B6, 0x00B7,
		0x0451, 0x2116, 0x0454, 0x00BB, 0x0458, 0x0405, 0x0455, 0x0457,
		0x0410, 0x0411, 0x0412, 0x0413, 0x0414, 0x0415, 0x0416, 0x0417,
		0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E, 0x041F,
		0x0420, 0x0421, 0x0422, 0x0423, 0x0424, 0x0425, 0x0426, 0x0427,
		0x0428, 0x0429, 0x042A, 0x042B, 0x042C, 0x042D, 0x042E, 0x042F,
		0x0430, 0x0431, 0x0432, 0x0433, 0x0434, 0x0435, 0x0436, 0x0437,
		0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E, 0x043F,
		0x0440, 0x0441, 0x0442, 0x0443, 0x0444, 0x0445, 0x0446, 0x0447,
		0x0448, 0x0449, 0x044A, 0x044B, 0x044C, 0x044D, 0x044E, 0x044F
	};
	std::string out;
	out.reserve(raw.size() * 2);
	for (unsigned char ch : raw) {
		if (ch < 0x80)
			out.push_back(char(ch));
		else
			append_utf8(out, table[ch - 0x80]);
	}
	return out;
}

// Переводит западноевропейскую кодировку ISO-8859-1 (Latin-1) в UTF-8
std::string latin1_to_utf8(const std::string &raw)
{
	std::string out;
	out.reserve(raw.size() * 2);
	for (unsigned char ch : raw) {
		if (ch < 0x80)
			out.push_back(char(ch));
		else
			append_utf8(out, u32(ch));
	}
	return out;
}

#ifdef _WIN32
// Конвертация произвольной кодовой страницы Windows (932 Shift-JIS, 936 GBK, 950 Big5) в UTF-8
std::string codepage_to_utf8(const std::string &raw, UINT cp)
{
	if (raw.empty())
		return std::string();
	const int wn = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, raw.data(), int(raw.size()), nullptr, 0);
	if (wn <= 0)
		return std::string();
	std::wstring w(size_t(wn), L'\0');
	MultiByteToWideChar(cp, 0, raw.data(), int(raw.size()), w.data(), wn);
	const int un = WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, nullptr, 0, nullptr, nullptr);
	if (un <= 0)
		return std::string();
	std::string out(size_t(un), '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, out.data(), un, nullptr, nullptr);
	return out;
}
#endif

// Проверяет, является ли байтовая последовательность строго корректным UTF-8
bool is_valid_utf8_bytes(const std::string &raw)
{
	for (size_t i = 0; i < raw.size();) {
		const u8 c = u8(raw[i]);
		const int more = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
		if (more < 0 || i + size_t(more) + 1 > raw.size())
			return false;
		for (int k = 1; k <= more; k++)
			if ((u8(raw[i + size_t(k)]) & 0xc0) != 0x80)
				return false;
		i += size_t(more) + 1;
	}
	return true;
}
// Оценивает вероятность того, что байтовый поток записан в японской кодировке Shift-JIS (CP932)
int score_shift_jis(const std::string &raw)
{
	int valid_pairs = 0;
	int half_kana = 0;
	for (size_t i = 0; i < raw.size();) {
		const u8 c = u8(raw[i]);
		if (c < 0x80) {
			i++;
		} else if (c >= 0xa1 && c <= 0xdf) {
			half_kana++;
			i++;
		} else if ((c >= 0x81 && c <= 0x9f) || (c >= 0xe0 && c <= 0xef)) {
			if (i + 1 >= raw.size())
				return -100;
			const u8 c2 = u8(raw[i + 1]);
			if (!((c2 >= 0x40 && c2 <= 0x7e) || (c2 >= 0x80 && c2 <= 0xfc)))
				return -100;
			// В японском Shift-JIS вторые байты хираганы, катаканы и базовых кандзи лежат в 0x40..0x9E
			if (c2 <= 0x9e)
				valid_pairs += 3;
			else
				valid_pairs += 1;
			i += 2;
		} else {
			return -100;
		}
	}
	return valid_pairs * 2 + half_kana;
}

// Оценивает вероятность того, что байтовый поток записан в кириллице Windows-1251
int score_cp1251(const std::string &raw)
{
	int cyr_letters = 0;
	int upper_e0_ff = 0;
	int rare_ctrl = 0;
	for (size_t i = 0; i < raw.size(); i++) {
		const u8 c = u8(raw[i]);
		if (c >= 0xc0 || c == 0xa8 || c == 0xb8) {
			cyr_letters++;
			if (c >= 0xe0) upper_e0_ff++;
		} else if (c >= 0x80 && c < 0xc0) {
			// Тире, кавычки, многоточие, неразрывный пробел, знак №
			if (c == 0x84 || c == 0x85 || c == 0x93 || c == 0x94 || c == 0x96 || c == 0x97 || c == 0xa0 || c == 0xab || c == 0xbb || c == 0xb9)
				cyr_letters++;
			else
				rare_ctrl++;
		}
	}
	int bonus = (upper_e0_ff >= 2) ? 10 : 0;
	return cyr_letters * 4 + bonus - rare_ctrl * 2;
}

// Переводит старую DOS-кодировку CP866 в UTF-8
std::string cp866_to_utf8(const std::string &raw)
{
	std::string out;
	out.reserve(raw.size() * 2);
	for (unsigned char ch : raw) {
		if (ch < 0x80) out.push_back(char(ch));
		else if (ch >= 0x80 && ch <= 0xaf) append_utf8(out, 0x0410 + (ch - 0x80));
		else if (ch >= 0xe0 && ch <= 0xef) append_utf8(out, 0x0440 + (ch - 0xe0));
		else if (ch == 0xf0) append_utf8(out, 0x0401);
		else if (ch == 0xf1) append_utf8(out, 0x0451);
		else if (ch == 0xfc) append_utf8(out, 0x2116);
		else append_utf8(out, 0x0020);
	}
	return out;
}

// Переводит старую русскую кодировку KOI8-R в UTF-8
std::string koi8r_to_utf8(const std::string &raw)
{
	static const u16 koi_lo[32] = {
		0x044E, 0x0430, 0x0431, 0x0446, 0x0434, 0x0435, 0x0444, 0x0433,
		0x0445, 0x0438, 0x0439, 0x043A, 0x043B, 0x043C, 0x043D, 0x043E,
		0x043F, 0x044F, 0x0440, 0x0441, 0x0442, 0x0443, 0x0436, 0x0432,
		0x044C, 0x044B, 0x0437, 0x0448, 0x044D, 0x0449, 0x0447, 0x044A
	};
	static const u16 koi_hi[32] = {
		0x042E, 0x0410, 0x0411, 0x0426, 0x0414, 0x0415, 0x0424, 0x0413,
		0x0425, 0x0418, 0x0419, 0x041A, 0x041B, 0x041C, 0x041D, 0x041E,
		0x041F, 0x042F, 0x0420, 0x0421, 0x0422, 0x0423, 0x0416, 0x0412,
		0x042C, 0x042B, 0x0417, 0x0428, 0x042D, 0x0429, 0x0427, 0x042A
	};
	std::string out;
	out.reserve(raw.size() * 2);
	for (unsigned char ch : raw) {
		if (ch < 0x80) out.push_back(char(ch));
		else if (ch >= 0xc0 && ch <= 0xdf) append_utf8(out, koi_lo[ch - 0xc0]);
		else if (ch >= 0xe0) append_utf8(out, koi_hi[ch - 0xe0]);
		else if (ch == 0xa3) append_utf8(out, 0x0451);
		else if (ch == 0xb3) append_utf8(out, 0x0401);
		else append_utf8(out, 0x0020);
	}
	return out;
}

// Оценивает вероятность старой DOS-кодировки CP866 по характерным байтам и гласным
int score_cp866(const std::string &raw)
{
	int letters = 0;
	int lower_a0_af = 0;
	int upper_80_9f = 0;
	int vowels = 0;
	int bad = 0;
	for (unsigned char c : raw) {
		if (c < 0x80) continue;
		if ((c >= 0x80 && c <= 0xaf) || (c >= 0xe0 && c <= 0xf1)) {
			letters++;
			if (c >= 0x80 && c <= 0x9f) upper_80_9f++;
			if (c >= 0xa0 && c <= 0xaf) lower_a0_af++;
			// Гласные CP866: А(80) Е(85) И(88) О(8E) У(93) Ы(9B) Э(9D) Ю(9E) Я(9F) а(A0) е(A5) и(A8) о(AE) у(E3) ы(EB) э(ED) ю(EE) я(EF) Ё(F0) ё(F1)
			if (c == 0x80 || c == 0x85 || c == 0x88 || c == 0x8e || c == 0x93 || c == 0x9b || c == 0x9d || c == 0x9e || c == 0x9f ||
			    c == 0xa0 || c == 0xa5 || c == 0xa8 || c == 0xae || c == 0xe3 || c == 0xeb || c == 0xed || c == 0xee || c == 0xef || c == 0xf0 || c == 0xf1)
				vowels++;
		} else if (c == 0xfc || c == 0xff) {
			letters++;
		} else {
			bad++;
		}
	}
	if (letters == 0 || bad * 3 > letters) return -100;
	int bonus = 0;
	if (vowels > 0 && (lower_a0_af > 0 || upper_80_9f > 0))
		bonus += 25 + lower_a0_af * 5;
	return letters * 5 + bonus - bad * 10;
}

// Оценивает вероятность KOI8-R (в KOI8-R строчные буквы в 0xC0..0xDF, заглавные в 0xE0..0xFF)
int score_koi8r(const std::string &raw)
{
	int lower_c0_df = 0;
	int upper_e0_ff = 0;
	for (unsigned char c : raw) {
		if (c >= 0xc0 && c <= 0xdf) lower_c0_df++;
		else if (c >= 0xe0) upper_e0_ff++;
	}
	if (lower_c0_df >= 3 && lower_c0_df > upper_e0_ff * 2)
		return (lower_c0_df + upper_e0_ff) * 5;
	return -100;
}

// Оценивает вероятность корейской кодировки EUC-KR / UHC (CP949)
int score_korean_uhc(const std::string &raw)
{
	int pairs = 0;
	for (size_t i = 0; i < raw.size();) {
		const u8 c = u8(raw[i]);
		if (c < 0x80) {
			i++;
		} else if (c >= 0x81 && c <= 0xfe) {
			if (i + 1 >= raw.size()) return -100;
			const u8 c2 = u8(raw[i + 1]);
			if (!((c2 >= 0x41 && c2 <= 0x5a) || (c2 >= 0x61 && c2 <= 0x7a) || (c2 >= 0x81 && c2 <= 0xfe)))
				return -100;
			if (c >= 0xb0 && c <= 0xc8 && c2 >= 0xa1) pairs += 3;
			else pairs += 1;
			i += 2;
		} else {
			return -100;
		}
	}
	return pairs * 2;
}

// Определяет кодировку для произвольного фрагмента текста или заголовка (с помощью uchardet и запасных правил)
text_encoding detect_text_encoding(const std::string &raw, const std::string &lang_hint)
{
	if (raw.empty())
		return text_encoding::utf8;

	// 1. Проверяем чистый ASCII и корректный UTF-8
	bool has_high = false;
	for (unsigned char c : raw) {
		if (c >= 0x80) {
			has_high = true;
			break;
		}
	}
	if (!has_high || is_valid_utf8_bytes(raw))
		return text_encoding::utf8;

	// 2. Явные теги языка внутри KAR (кроме @LENG, т.к. его часто ставят по ошибке в русских файлах)
	if (lang_hint == "JAP") return text_encoding::shift_jis;
	if (lang_hint == "KOR") return text_encoding::korean;
	if (lang_hint == "CHI") return text_encoding::gbk;
	if (lang_hint == "ARA") return text_encoding::arabic;
	if (lang_hint == "RUS") return text_encoding::cp1251;

	// 3. Основное определение через библиотеку uchardet (как в Firefox и VLC)
	{
		uchardet_t ud = uchardet_new();
		if (ud) {
			uchardet_handle_data(ud, raw.data(), raw.size());
			uchardet_data_end(ud);
			const char *cs_raw = uchardet_get_charset(ud);
			std::string cs = cs_raw ? cs_raw : "";
			uchardet_delete(ud);

			for (char &c : cs)
				c = char(std::toupper(u8(c)));

			if (!cs.empty()) {
				if (cs == "UTF-8")
					return text_encoding::utf8;
				if (cs == "WINDOWS-1251" || cs == "X-MAC-CYRILLIC" || cs == "ISO-8859-5")
					return text_encoding::cp1251;
				if (cs == "KOI8-R" || cs == "KOI8-U")
					return text_encoding::koi8r;
				if (cs == "IBM866" || cs == "CP866")
					return text_encoding::cp866;
				if (cs == "SHIFT_JIS" || cs == "EUC-JP" || cs == "ISO-2022-JP")
					return text_encoding::shift_jis;
				if (cs == "EUC-KR" || cs == "CP949" || cs == "UHC")
					return text_encoding::korean;
				if (cs == "GB18030" || cs == "GBK" || cs == "GB2312" || cs == "HZ-GB-2312")
					return text_encoding::gbk;
				if (cs == "BIG5" || cs == "EUC-TW")
					return text_encoding::big5;
				if (cs == "WINDOWS-1256" || cs == "ISO-8859-6")
					return text_encoding::arabic;
				if (cs == "WINDOWS-1252" || cs == "ISO-8859-1" || cs == "ISO-8859-15" || cs == "ASCII")
					return text_encoding::latin1;
			}
		}
	}

	// 4. Запасной вариант, если текст слишком короткий и uchardet не смог определить кодировку
	const int s_1251 = score_cp1251(raw);
	const int s_866  = score_cp866(raw);
	const int s_koi  = score_koi8r(raw);

	if (s_koi > s_1251 && s_koi > s_866 && s_koi >= 15)
		return text_encoding::koi8r;
	if (s_866 > s_1251 && s_866 >= 25)
		return text_encoding::cp866;
	if (s_1251 >= 12)
		return text_encoding::cp1251;

	if (lang_hint == "ENG" || lang_hint == "FRE" || lang_hint == "GER" || lang_hint == "SPA" || lang_hint == "ITA")
		return text_encoding::latin1;

	return text_encoding::cp1251;
}

// Очищает строку заголовка от управляющих символов и проверяет читаемость
std::string sanitize_title_utf8(const std::string &s)
{
	if (s.find("\xef\xbf\xbd") != std::string::npos)
		return std::string();

	std::string out;
	out.reserve(s.size());
	bool has_alnum = false;
	for (size_t i = 0; i < s.size();) {
		const u8 c = u8(s[i]);
		if (c < 0x80) {
			if (c >= 0x20 && c != 0x7f) {
				out.push_back(char(c));
				if (std::isalnum(c))
					has_alnum = true;
			}
			i++;
		} else {
			const int more = (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
			if (more < 0 || i + size_t(more) + 1 > s.size())
				return std::string();
			out.append(s, i, size_t(more) + 1);
			has_alnum = true;
			i += size_t(more) + 1;
		}
	}
	while (!out.empty() && (out.back() == ' ' || out.back() == '\t'))
		out.pop_back();
	size_t start = 0;
	while (start < out.size() && (out[start] == ' ' || out[start] == '\t'))
		start++;
	if (start > 0)
		out.erase(0, start);
	return has_alnum ? out : std::string();
}

// Переводит строку в UTF-8 с использованием выбранной кодировки
std::string convert_with_encoding(const std::string &raw, text_encoding enc)
{
	if (raw.empty())
		return std::string();
	if (raw.size() >= 3 && u8(raw[0]) == 0xef && u8(raw[1]) == 0xbb && u8(raw[2]) == 0xbf)
		return raw.substr(3);

	switch (enc) {
	case text_encoding::utf8:
		return is_valid_utf8_bytes(raw) ? raw : cp1251_to_utf8(raw);
	case text_encoding::cp1251:
		return cp1251_to_utf8(raw);
	case text_encoding::cp866:
		return cp866_to_utf8(raw);
	case text_encoding::koi8r:
		return koi8r_to_utf8(raw);
	case text_encoding::shift_jis: {
#ifdef _WIN32
		std::string s = codepage_to_utf8(raw, 932);
		if (!s.empty()) return s;
#endif
		return cp1251_to_utf8(raw);
	}
	case text_encoding::korean: {
#ifdef _WIN32
		std::string s = codepage_to_utf8(raw, 949);
		if (!s.empty()) return s;
#endif
		return cp1251_to_utf8(raw);
	}
	case text_encoding::gbk: {
#ifdef _WIN32
		std::string s = codepage_to_utf8(raw, 936);
		if (!s.empty()) return s;
#endif
		return cp1251_to_utf8(raw);
	}
	case text_encoding::big5: {
#ifdef _WIN32
		std::string s = codepage_to_utf8(raw, 950);
		if (!s.empty()) return s;
#endif
		return cp1251_to_utf8(raw);
	}
	case text_encoding::arabic: {
#ifdef _WIN32
		std::string s = codepage_to_utf8(raw, 1256);
		if (!s.empty()) return s;
#endif
		return cp1251_to_utf8(raw);
	}
	case text_encoding::latin1:
		return latin1_to_utf8(raw);
	}
	return cp1251_to_utf8(raw);
}

// Проверяет, является ли строка техническим названием MIDI-дорожки на нулевом тике (Brass, Guitar, Drums, TEXT и т.п.)
bool is_track_instrument_label(const std::string &s)
{
	std::string low;
	for (char c : s) {
		if (!std::isspace(u8(c)) && !std::isdigit(u8(c)) && c != '.' && c != '-' && c != '_')
			low.push_back(char(std::tolower(u8(c))));
	}
	static const char *const names[] = {
		"text", "lyric", "lyrics", "karaoke", "brass", "guitar", "acc", "accompaniment",
		"xylophone", "pad", "solo", "drums", "drum", "synth", "bass", "piano", "strings",
		"lead", "voice", "melody", "track", "channel", "organ", "flute", "sax", "chords"
	};
	for (const char *w : names)
		if (low == w)
			return true;
	return false;
}

// Проверяет, является ли строка служебным разделителем вступления (например, «%-%-%-%-», «---», «***»)
bool is_garbage_divider(const std::string &s)
{
	bool has_meaningful = false;
	int sym_count = 0;
	for (size_t i = 0; i < s.size();) {
		const u8 c = u8(s[i]);
		if (c < 0x80) {
			if (std::isalnum(c))
				has_meaningful = true;
			else if (c != ' ' && c != '\t')
				sym_count++;
			i++;
		} else {
			// Символ «٪» (U+066A), возникающий в разделителях вида «%-%-%» при перекодировке
			if (i + 1 < s.size() && c == 0xd9 && u8(s[i + 1]) == 0xaa) {
				sym_count++;
				i += 2;
				continue;
			}
			has_meaningful = true;
			const int more = (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : 3;
			i += size_t(more) + 1;
		}
	}
	return !has_meaningful && sym_count > 0;
}

// Подсчитывает количество видимых символов (кодовых точек UTF-8) в строке
size_t utf8_char_count(const std::string &s)
{
	size_t n = 0;
	for (size_t i = 0; i < s.size();) {
		const u8 c = u8(s[i]);
		if (c < 0x80) i += 1;
		else if ((c & 0xe0) == 0xc0) i += 2;
		else if ((c & 0xf0) == 0xe0) i += 3;
		else i += 4;
		n++;
	}
	return n;
}

// Проверяет, начинается ли строка с заглавной буквы (латиница или кириллица UTF-8)
bool starts_with_uppercase(const std::string &s)
{
	size_t i = 0;
	while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '"' || s[i] == '\'' || s[i] == '(' || s[i] == '-'))
		i++;
	if (i >= s.size())
		return false;
	const u8 c = u8(s[i]);
	if (c < 0x80)
		return c >= 'A' && c <= 'Z';
	if (i + 1 < s.size()) {
		const u8 c2 = u8(s[i + 1]);
		// Кириллица А..Я (0xD0 0x90..0xAF) и Ё (0xD0 0x81)
		if (c == 0xd0 && ((c2 >= 0x90 && c2 <= 0xaf) || c2 == 0x81))
			return true;
	}
	return false;
}

// Проверяет, заканчивается ли строка знаком завершения фразы (. ! ? : ;)
bool ends_with_sentence_punct(const std::string &s)
{
	size_t end = s.size();
	while (end > 0 && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '"' || s[end - 1] == '\''))
		end--;
	if (end == 0)
		return false;
	const char last = s[end - 1];
	return last == '.' || last == '!' || last == '?' || last == ':' || last == ';';
}

// Определяет стандарт MIDI-файла (XG, GS, GM2 или GM) по SysEx и сообщениям выбора банка
std::string detect_format(const std::vector<event> &events)
{
	bool has_xg = false;
	bool has_gs = false;
	bool has_gm2 = false;
	bool has_gs_banks = false;
	bool has_gm2_banks = false;
	for (const event &e : events) {
		const auto &b = e.bytes;
		if (b.size() >= 6 && b[0] == 0xf0) {
			// Universal Non-Real-Time SysEx: GM / GM2 System On (F0 7E 7F 09 01/03 F7)
			if (b[1] == 0x7e && b[3] == 0x09) {
				if (b[4] == 0x03)
					has_gm2 = true;
			}
			// Roland GS SysEx (F0 41 dev 42 12 ...)
			if (b[1] == 0x41 && b[3] == 0x42 && b[4] == 0x12) {
				has_gs = true;
			}
			// Yamaha XG SysEx (F0 43 1n 4C ...)
			if (b[1] == 0x43 && (b[2] & 0xf0) == 0x10 && b[3] == 0x4c) {
				has_xg = true;
			}
		}
		if ((b[0] & 0xf0) == 0xb0 && b.size() >= 3) {
			const int ch = b[0] & 0x0f;
			if (b[1] == 0x00) {
				if ((ch != 9 && b[2] == 121) || (ch == 9 && b[2] == 120))
					has_gm2_banks = true;
				else if (ch != 9 && b[2] >= 1 && b[2] <= 63)
					has_gs_banks = true;
			}
		}
	}
	if (has_xg)
		return "XG";
	if (has_gs || has_gs_banks)
		return "GS";
	if (has_gm2 || has_gm2_banks)
		return "GM2";
	return "GM";
}

// Нормализует банки GS/XG при отсутствии GS Reset: удерживает 10-й канал (индекс 9)
// на стандартных ударных XG (MSB 127, LSB 0), а вариационные банки GS MSB (1..63) на
// мелодических каналах приводит к банку 0, чтобы инструменты не пропадали в тихих банках.
void normalize_xg_gs_banks(std::vector<event> &events)
{
	bool explicit_normal_ch10[256] = {};
	bool has_xg_sysex[256] = {};
	bool has_gs_reset[256] = {};
	for (const event &e : events) {
		const auto &b = e.bytes;
		// Проверка на Roland GS Reset: F0 41 <dev> 42 12 40 00 7F 00 <csum> F7
		if (b.size() >= 10 && b[0] == 0xf0 && b[1] == 0x41 && b[3] == 0x42 &&
		    b[4] == 0x12 && b[5] == 0x40 && b[6] == 0x00 && b[7] == 0x7f && b[8] == 0x00) {
			has_gs_reset[e.port] = true;
		}
		if (b.size() >= 6 && b[0] == 0xf0 && b[1] == 0x43 && (b[2] & 0xf0) == 0x10 && b[3] == 0x4c) {
			// Игнорируем XG System On (00 00 7E) и All Parameter Reset (00 00 7F) при определении XG SysEx
			const bool is_reset = (b.size() >= 8 && b[4] == 0x00 && b[5] == 0x00 && (b[6] == 0x7e || b[6] == 0x7f));
			if (!is_reset)
				has_xg_sysex[e.port] = true;
			// Параметр XG: F0 43 1n 4C 08 09 07 mm F7 (режим партии 10)
			if (b.size() >= 8 && b[4] == 0x08 && b[5] == 0x09 && b[6] == 0x07) {
				if (b[7] == 0x00 && e.time == 0.0)
					explicit_normal_ch10[e.port] = true;
			}
		}
	}
	for (event &e : events) {
		if (has_gs_reset[e.port])
			continue;
		auto &b = e.bytes;
		if (b.empty())
			continue;
		// Удерживаем партию 10 в режиме Drum1, если SysEx посреди трека пытается переключить её в Normal
		if (!explicit_normal_ch10[e.port] && b.size() >= 8 &&
		    b[0] == 0xf0 && b[1] == 0x43 && (b[2] & 0xf0) == 0x10 &&
		    b[3] == 0x4c && b[4] == 0x08 && b[5] == 0x09 && b[6] == 0x07 && b[7] == 0x00) {
			b[7] = 0x01;
			continue;
		}
		if ((b[0] & 0xf0) == 0xb0 && b.size() >= 3) {
			const int ch = b[0] & 0x0f;
			const u8 cc = b[1];
			if (ch == 9 && !explicit_normal_ch10[e.port]) {
				if (cc == 0x00 && b[2] != 0x7f && b[2] != 0x7e) {
					b[2] = 0x7f; // Стандартный MSB ударных XG
				} else if (cc == 0x20 && b[2] != 0x00) {
					b[2] = 0x00; // Стандартный LSB ударных
				}
			} else if (ch != 9 && !has_xg_sysex[e.port]) {
				// Нормализуем вариационный Bank Select MSB (1..63) GS в стандартный банк 0
				if (cc == 0x00 && b[2] >= 1 && b[2] <= 63) {
					b[2] = 0x00;
				}
			}
		}
	}
}
} // namespace

// Вычисляет номер такта (bar), долю (beat) и текущий темп (BPM) в заданный момент времени (sec)
void song_meta::bar_beat(double sec, int &bar, int &beat, double &bpm) const
{
	bar = beat = 1;
	bpm = 120.0;
	if (tempo.empty() || ppq <= 0)
		return;
	size_t k = 0;
	while (k + 1 < tempo.size() && tempo[k + 1].time <= sec)
		k++;
	bpm = tempo[k].bpm;
	const double tick = double(tempo[k].tick) + std::max(0.0, sec - tempo[k].time) * bpm / 60.0 * ppq;
	double at = 0;
	int num = 4, den = 4, bars = 0;
	for (size_t i = 0; i <= sig.size(); i++) {
		const double until = i < sig.size() ? std::min(double(sig[i].tick), tick) : tick;
		const double per_beat = double(ppq) * 4.0 / den, per_bar = per_beat * num;
		if (until > at) {
			const double span = until - at;
			if (i == sig.size() || double(sig[i].tick) > tick) {
				const int whole = int(span / per_bar);
				bar = bars + whole + 1;
				beat = int((span - whole * per_bar) / per_beat) + 1;
				return;
			}
			bars += int(std::ceil(span / per_bar - 1e-9));
			at = until;
		}
		if (i < sig.size()) {
			if (double(sig[i].tick) > tick)
				break;
			num = sig[i].num;
			den = sig[i].den;
			at = double(sig[i].tick);
		}
	}
	bar = bars + 1;
}

// Собирает состояние всех контроллеров, тембров и SysEx на момент перемотки (at)
std::vector<event> chase(const std::vector<event> &events, double at)
{
	std::vector<event> out;
	struct last { bool set = false; u8 a = 0, b = 0; };
	std::vector<last> state(size_t(256) * 16 * 130);
	auto slot = [&](u8 port, int ch, int what) -> last & { return state[(size_t(port) * 16 + size_t(ch)) * 130 + size_t(what)]; };
	std::vector<u8> ports;
	for (const event &e : events) {
		if (e.time >= at)
			break;
		if (e.bytes.empty())
			continue;
		const u8 st = e.bytes[0];
		const int kind = st & 0xf0, ch = st & 0x0f;
		if (std::find(ports.begin(), ports.end(), e.port) == ports.end())
			ports.push_back(e.port);
		if (st >= 0xf0 || kind == 0xc0) {
			out.push_back({ 0.0, e.bytes, e.port });
		} else if (kind == 0xb0 && e.bytes.size() >= 3) {
			const u8 cc = e.bytes[1];
			if (cc == 0 || cc == 32 || cc == 6 || cc == 38 || (cc >= 96 && cc <= 101))
				out.push_back({ 0.0, e.bytes, e.port });
			else if (cc < 120)
				slot(e.port, ch, cc) = { true, e.bytes[2], 0 };
		} else if (kind == 0xd0 && e.bytes.size() >= 2) {
			slot(e.port, ch, 128) = { true, e.bytes[1], 0 };
		} else if (kind == 0xe0 && e.bytes.size() >= 3) {
			slot(e.port, ch, 129) = { true, e.bytes[1], e.bytes[2] };
		}
	}
	for (u8 port : ports)
		for (int ch = 0; ch < 16; ch++)
			for (int what = 0; what < 130; what++) {
				const last &l = slot(port, ch, what);
				if (!l.set)
					continue;
				if (what < 128)
					out.push_back({ 0.0, { u8(0xb0 | ch), u8(what), l.a }, port });
				else if (what == 128)
					out.push_back({ 0.0, { u8(0xd0 | ch), l.a }, port });
				else
					out.push_back({ 0.0, { u8(0xe0 | ch), l.a, l.b }, port });
			}
	return out;
}


// Разбирает Standard MIDI File (форматы 0 и 1) из памяти в отсортированный список событий
bool load_from_memory(const u8 *data, size_t size, std::vector<event> &out, std::string &err, song_meta *meta)
{
	const u8 *d = data;
	const size_t n = size;

	if (n < 14 || std::memcmp(d, "MThd", 4)) {
		err = CLI_T("No MThd. This does not look like a standard MIDI file", "MThd がない。標準 MIDI ファイルではないらしい"); return false;
	}
	const u16 ntrk = be16(&d[10]);
	const u16 div  = be16(&d[12]);
	if (div & 0x8000) { err = CLI_T("MIDI files in SMPTE time are not supported", "SMPTE 単位の MIDI には未対応"); return false; }

	if (meta) {
		*meta = song_meta{};
		meta->ppq = div ? div : 480;
	}
	struct raw {
		u64 tick;
		std::vector<u8> bytes;
		bool tempo;
		u32 usec;
		u8 port;
		u8 meta_text_type = 0;
		std::string text_raw;
	};

	std::vector<raw> all;
	std::string raw_track_title;

	size_t pos = 8 + be32(&d[4]);
	for (u16 t = 0; t < ntrk && pos + 8 <= n; t++) {
		if (std::memcmp(&d[pos], "MTrk", 4)) break;
		const size_t len = be32(&d[pos + 4]);
		size_t p = pos + 8;
		const size_t end = std::min(p + len, n);
		pos = p + len;

		u64 tick = 0;
		u8  running = 0;
		u8  port = 0;
		bool explicit_port = false;
		while (p < end) {
			u64 delta = 0; // Чтение дельты времени в формате переменной длины (VLQ)
			while (p < end) {
				delta = (delta << 7) | (d[p] & 0x7f);
				if (!(d[p++] & 0x80)) break;
			}
			tick += delta;
			if (p >= end) break;

			u8 status = d[p];
			if (status < 0x80) status = running; // Running Status (повторяющийся статус)
			else p++;

			if (status == 0xff) { // Мета-событие SMF
				const u8 type = d[p++];
				u64 l = 0;
				while (p < end) { l = (l << 7) | (d[p] & 0x7f); if (!(d[p++] & 0x80)) break; }
				// Событие смены темпа (FF 51 03 tt tt tt — микросекунд на четверть)
				if (type == 0x51 && l == 3)
					all.push_back({ tick, {}, true,
					                (u32(d[p]) << 16) | (d[p+1] << 8) | d[p+2], 0 });
				// Музыкальный размер (FF 58 04 nn dd ..)
				if (meta && type == 0x58 && l >= 2 && p + 2 <= end && d[p] && d[p + 1] < 8)
					meta->sig.push_back({ tick, int(d[p]), 1 << d[p + 1] });
				// Название композиции из первого имени первого трека (FF 03)
				if (meta && type == 0x03 && t == 0 && raw_track_title.empty() && l >= 1 && l <= 128) {
					std::string name(d + p, d + std::min(p + size_t(l), end));
					while (!name.empty() && (name.back() == ' ' || name.back() == 0))
						name.pop_back();
					if (!name.empty() && port_from_track_name(name) < 0)
						raw_track_title = std::move(name);
				}
				// Явный номер порта MIDI (FF 21 01 pp)
				if (type == 0x21 && l == 1) {
					port = d[p];
					explicit_port = true;
				}
				// Фирменное указание порта для секвенсоров Yamaha (FF 7F 04 43 00 01 pp)
				if (type == 0x7f && l == 4 && p + 4 <= end && d[p] == 0x43 && d[p + 1] == 0x00 && d[p + 2] == 0x01) {
					port = d[p + 3];
					explicit_port = true;
				}
				// Определение порта по названию трека, если порт не задан явно
				if (type == 0x03 && !explicit_port && l >= 1 && l <= 64) {
					const int tp = port_from_track_name(std::string(d + p, d + std::min(p + size_t(l), end)));
					if (tp >= 0)
						port = u8(tp);
				}
				// Указание порта через имя устройства (FF 09: «A»–«D» или «Port 1»–«Port 4»)
				if (type == 0x09 && l >= 1 && l <= 32) {
					std::string name(d + p, d + std::min(p + size_t(l), end));
					while (!name.empty() && (name.back() == ' ' || name.back() == 0)) name.pop_back();
					for (char &c : name) c = char(std::tolower(u8(c)));
					if (name.size() == 1 && name[0] >= 'a' && name[0] <= 'd') {
						port = u8(name[0] - 'a');
						explicit_port = true;
					} else if (name.size() == 6 && name.compare(0, 5, "port ") == 0 && name[5] >= '1' && name[5] <= '4') {
						port = u8(name[5] - '1');
						explicit_port = true;
					}
				}
				// Текстовые мета-события для караоке (FF 01 Text и FF 05 Lyric)
				if (meta && (type == 0x01 || type == 0x05) && l >= 1 && p + size_t(l) <= end) {
					std::string txt(reinterpret_cast<const char *>(d + p), size_t(l));
					all.push_back({ tick, {}, false, 0, port, type, std::move(txt) });
				}

				p += size_t(l);
				continue;
			}
			if (status == 0xf0 || status == 0xf7) { // Системное эксклюзивное сообщение (SysEx)
				u64 l = 0;
				while (p < end) { l = (l << 7) | (d[p] & 0x7f); if (!(d[p++] & 0x80)) break; }
				std::vector<u8> b;
				if (status == 0xf0) b.push_back(0xf0);
				b.insert(b.end(), d + p, d + std::min(p + size_t(l), end));
				p += size_t(l);
				all.push_back({ tick, std::move(b), false, 0, port });
				continue;
			}

			running = status;
			const int nb = ((status & 0xf0) == 0xc0 || (status & 0xf0) == 0xd0) ? 1 : 2;
			std::vector<u8> b{ status };
			for (int i = 0; i < nb && p < end; i++) b.push_back(d[p++]);
			all.push_back({ tick, std::move(b), false, 0, port });
		}
	}

	std::stable_sort(all.begin(), all.end(),
	                 [](const raw &a, const raw &b) { return a.tick < b.tick; });

	// Пересчитываем тики в реальное время (в секундах) с учётом всех смен темпа
	double sec = 0.0, us_per_beat = 500000.0; // По умолчанию 120 BPM
	u64 last = 0;
	if (meta)
		meta->tempo.push_back({ 0.0, 0, 120.0 });
	for (const raw &e : all) {
		sec += double(e.tick - last) * us_per_beat / (div * 1e6);
		last = e.tick;
		if (e.tempo) {
			us_per_beat = e.usec;
			if (meta && e.usec) {
				if (meta->tempo.back().tick == e.tick)
					meta->tempo.back() = { sec, e.tick, 6e7 / double(e.usec) };
				else
					meta->tempo.push_back({ sec, e.tick, 6e7 / double(e.usec) });
			}
			continue;
		}
		if (e.meta_text_type != 0) {
			if (meta) {
				std::string s = e.text_raw;
				while (!s.empty() && s.back() == '\0')
					s.pop_back();
				if (!s.empty())
					meta->lyrics.push_back({ sec, e.tick, std::move(s), e.meta_text_type == 0x05, false });
			}
			continue;
		}

		out.push_back({ sec, e.bytes, e.port });
	}
	if (meta) {
		// 1. Собираем весь сырой текст песни и заголовок для единого определения кодировки файла
		std::string lang_hint;
		bool has_05 = false;
		std::string combined_raw = raw_track_title;
		if (!combined_raw.empty())
			combined_raw.push_back('\n');

		for (const auto &item : meta->lyrics) {
			if (item.new_line)
				has_05 = true;
			if (item.text.size() >= 3 && item.text[0] == '@' && (item.text[1] == 'L' || item.text[1] == 'l')) {
				std::string code = item.text.substr(2);
				while (!code.empty() && std::isspace(u8(code.back()))) code.pop_back();
				for (char &c : code) c = char(std::toupper(u8(c)));
				if (code.rfind("JAP", 0) == 0 || code == "JA") lang_hint = "JAP";
				else if (code.rfind("KOR", 0) == 0 || code == "KO") lang_hint = "KOR";
				else if (code.rfind("CHI", 0) == 0 || code == "ZH") lang_hint = "CHI";
				else if (code.rfind("RUS", 0) == 0 || code == "RU") lang_hint = "RUS";
				else if (code.rfind("ARA", 0) == 0 || code == "AR") lang_hint = "ARA";
				else if (code.rfind("ENG", 0) == 0 || code == "EN") lang_hint = "ENG";
			}
			if (!item.text.empty() && item.text[0] != '@')
				combined_raw += item.text;
			else if (item.text.size() > 2 && (item.text[1] == 'T' || item.text[1] == 't'))
				combined_raw += item.text.substr(2);
		}

		const text_encoding song_enc = detect_text_encoding(combined_raw, lang_hint);

		if (!raw_track_title.empty()) {
			const text_encoding title_enc = !meta->lyrics.empty() ? song_enc : detect_text_encoding(raw_track_title, std::string());
			meta->title = sanitize_title_utf8(convert_with_encoding(raw_track_title, title_enc));
		}

		// 2. Перекодируем слоги в единой кодировке композиции, выделяем заголовки @T и переносы строк
		if (!meta->lyrics.empty()) {
			std::vector<lyric_syllable> raw_items = std::move(meta->lyrics);
			meta->lyrics.clear();
			bool pending_new_line = false;
			bool pending_clear = false;
			const bool japanese = song_enc == text_encoding::shift_jis;
			bool in_reading = false, in_tag = false;
			
			for (size_t idx = 0; idx < raw_items.size(); idx++) {
				const auto &item = raw_items[idx];
				const bool is_05 = item.new_line;
				if (has_05 && !is_05 && item.text[0] != '@')
					continue;

				if (!item.text.empty() && item.text[0] == '@') {
					if (item.text.size() > 2 && (item.text[1] == 'T' || item.text[1] == 't')) {
						std::string hdr = convert_with_encoding(item.text.substr(2), song_enc);
						while (!hdr.empty() && (hdr.back() == '\r' || hdr.back() == '\n' || hdr.back() == ' '))
							hdr.pop_back();
						if (!hdr.empty()) {
							meta->kar_headers.push_back(hdr);
							if (meta->title.empty())
								meta->title = hdr;
						}
					}
					continue;
				}

				std::string decoded = convert_with_encoding(item.text, song_enc);
				std::string clean;
				clean.reserve(decoded.size());
				for (size_t i = 0; i < decoded.size(); i++) {
					const char c = decoded[i];
					if (japanese) {
						if (c == '\r' || c == '\n') {
							in_reading = in_tag = false;
						} else if (in_reading || in_tag) {
							if (c == (in_tag ? '}' : ']'))
								in_reading = in_tag = false;
							continue;
						} else if (c == '[') {
							in_reading = true;
							continue;
						} else if (c == '{' && i + 1 < decoded.size() &&
						           (decoded[i + 1] == '#' || decoded[i + 1] == '@')) {
							in_tag = true;
							continue;
						}
					}
					
					if (c == '\\') {
						pending_clear = true;
						pending_new_line = true;
					} else if (c == '/' || c == '\n') {
						pending_new_line = true;
					} else if (c == '\r') {
						if (i + 1 >= decoded.size() || decoded[i + 1] != '\n')
							pending_new_line = true;
					} else {
						clean.push_back(c);
					}
				}
				if (!clean.empty()) {
					// Отделяем стартовый заголовок на нулевом тике перед паузой до начала пения
					if (meta->lyrics.empty() && item.tick == 0 && idx + 1 < raw_items.size() &&
					    raw_items[idx + 1].tick > item.tick + u64(meta->ppq)) {
						meta->lyrics.push_back({ item.time, item.tick, std::move(clean), true, true });
						pending_new_line = true;
						pending_clear = false;
					} else {
						meta->lyrics.push_back({ item.time, item.tick, std::move(clean), pending_new_line, pending_clear });
						pending_new_line = false;
						pending_clear = false;
					}
				}
			}

			// 3. Группируем слоги в строки, отфильтровываем служебный мусор и склеиваем короткие обрывки со строчной буквы
			if (!meta->lyrics.empty()) {
				struct raw_line {
					std::vector<lyric_syllable> syls;
					std::string full_text;
					bool clear_before = false;
				};
				std::vector<raw_line> lines;
				for (size_t i = 0; i < meta->lyrics.size(); i++) {
					auto &s = meta->lyrics[i];
					if (i == 0 || s.new_line || s.clear_screen) {
						lines.push_back(raw_line{});
						lines.back().clear_before = s.clear_screen;
					}
					lines.back().full_text += s.text;
					lines.back().syls.push_back(std::move(s));
				}

				std::vector<raw_line> filtered;
				filtered.reserve(lines.size());
				for (auto &ln : lines) {
					if (is_garbage_divider(ln.full_text))
						continue;
					// Отбрасываем технические названия дорожек (Brass, Guitar, Drums, TEXT) на нулевом тике
					if (!ln.syls.empty() && ln.syls.front().tick == 0 && is_track_instrument_label(ln.full_text))
						continue;
					// Если первый слог на нулевом тике склеился с маркером "TEXT" (например "TEXTЧао"), отрезаем "TEXT"
					if (!ln.syls.empty() && ln.syls.front().tick == 0 &&
					    ln.syls.front().text.size() > 4 &&
					    (ln.syls.front().text.rfind("TEXT", 0) == 0 || ln.syls.front().text.rfind("Text", 0) == 0)) {
						ln.syls.front().text.erase(0, 4);
						ln.full_text.erase(0, 4);
					}
					if (!ln.full_text.empty())
						filtered.push_back(std::move(ln));
				}

				// Склеиваем соседние короткие строки только если следующая начинается со строчной буквы
				std::vector<raw_line> merged;
				merged.reserve(filtered.size());
				for (size_t i = 0; i < filtered.size(); i++) {
					if (merged.empty()) {
						merged.push_back(std::move(filtered[i]));
						continue;
					}
					raw_line &prev = merged.back();
					raw_line &cur = filtered[i];
					const size_t prev_len = utf8_char_count(prev.full_text);
					const size_t cur_len = utf8_char_count(cur.full_text);
					const double gap_sec = cur.syls.front().time - prev.syls.back().time;

					const bool can_merge =
						!cur.clear_before &&
						!starts_with_uppercase(cur.full_text) &&
						prev_len > 0 && prev_len <= 24 &&
						cur_len > 0 && (prev_len + 1 + cur_len) <= 44 &&
						!ends_with_sentence_punct(prev.full_text) &&
						gap_sec < 2.2;

					if (can_merge) {
						if (!prev.full_text.empty() && prev.full_text.back() != ' ' &&
						    !cur.full_text.empty() && cur.full_text.front() != ' ') {
							cur.syls.front().text.insert(0, " ");
							prev.full_text.push_back(' ');
						}
						prev.full_text += cur.full_text;
						for (auto &syl : cur.syls) {
							syl.new_line = false;
							syl.clear_screen = false;
							prev.syls.push_back(std::move(syl));
						}
					} else {
						merged.push_back(std::move(cur));
					}
				}

				// Восстанавливаем плоский массив слогов с обновлёнными флагами переносов строк
				meta->lyrics.clear();
				for (size_t i = 0; i < merged.size(); i++) {
					for (size_t j = 0; j < merged[i].syls.size(); j++) {
						lyric_syllable syl = std::move(merged[i].syls[j]);
						syl.new_line = (j == 0);
						syl.clear_screen = (j == 0 && merged[i].clear_before);
						meta->lyrics.push_back(std::move(syl));
					}
				}
			}
		}
	}

	if (meta)
		meta->format = detect_format(out);
	normalize_xg_gs_banks(out);
	return true;
}

// Считывает SMF-файл с диска в память (с поддержкой путей в UTF-8 на Windows) и вызывает load_from_memory
bool load(const std::string &path, std::vector<event> &out, std::string &err, song_meta *meta)
{
#ifdef _WIN32
	std::FILE *f = nullptr;
	const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
	if (n > 0) {
		std::wstring w(size_t(n), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, w.data(), n);
		f = _wfopen(w.c_str(), L"rb");
	}
	if (!f)
#else
	std::FILE *f = std::fopen(path.c_str(), "rb");
	if (!f)
#endif
	{
		err = CLI_T("Cannot open the MIDI file: ", "MIDI ファイルを開けない: ") + path;
		return false;
	}
	std::fseek(f, 0, SEEK_END);
	std::vector<u8> d(size_t(std::ftell(f)));
	std::fseek(f, 0, SEEK_SET);
	if (std::fread(d.data(), 1, d.size(), f) != d.size()) {
		std::fclose(f); err = CLI_T("Cannot read the MIDI file", "MIDI ファイルを読めない"); return false;
	}
	std::fclose(f);
	return load_from_memory(d.data(), d.size(), out, err, meta);
}

} // namespace smf
