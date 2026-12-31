// license:BSD-3-Clause
//
// Загрузка SMF (Standard MIDI File). См. описание в smf.h.

#include "compat/cli_text.h"
#include "smf.h"

#include <cmath>

#include <algorithm>
#include <cstdio>
#include <cctype>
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
u32 be32(const u8 *p) { return (u32(p[0]) << 24) | (p[1] << 16) | (p[2] << 8) | p[3]; }
u16 be16(const u8 *p) { return u16((p[0] << 8) | p[1]); }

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
		if (ch < 0x80) {
			if (ch >= 0x20)
				out.push_back(char(ch));
		} else {
			append_utf8(out, table[ch - 0x80]);
		}
	}
	return out;
}

bool is_valid_shift_jis(const std::string &raw)
{
	bool has_mb = false;
	for (size_t i = 0; i < raw.size();) {
		const u8 c = u8(raw[i]);
		if (c < 0x80) {
			if (c < 0x20 && c != '\t')
				return false;
			i++;
		} else if (c >= 0xa1 && c <= 0xdf) {
			// Half-width katakana
			has_mb = true;
			i++;
		} else if ((c >= 0x81 && c <= 0x9f) || (c >= 0xe0 && c <= 0xfc)) {
			if (i + 1 >= raw.size())
				return false;
			const u8 c2 = u8(raw[i + 1]);
			if (!((c2 >= 0x40 && c2 <= 0x7e) || (c2 >= 0x80 && c2 <= 0xfc)))
				return false;
			has_mb = true;
			i += 2;
		} else {
			return false;
		}
	}
	return has_mb;
}

bool looks_like_cp1251(const std::string &raw)
{
	int cyr = 0, bad = 0;
	for (unsigned char c : raw) {
		if (c >= 0xc0 || c == 0xa8 || c == 0xb8)
			cyr++;
		else if (c >= 0x80 && c < 0xc0)
			bad++;
	}
	return cyr >= 2 && bad == 0;
}

// Конвертация Shift_JIS (CP932) в UTF-8 (для Windows)
std::string shift_jis_to_utf8(const std::string &raw)
{
#ifdef _WIN32
	const int wn = MultiByteToWideChar(932, MB_ERR_INVALID_CHARS, raw.data(), int(raw.size()), nullptr, 0);
	if (wn <= 0)
		return std::string();
	std::wstring w(size_t(wn), L'\0');
	MultiByteToWideChar(932, 0, raw.data(), int(raw.size()), w.data(), wn);
	const int un = WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, nullptr, 0, nullptr, nullptr);
	if (un <= 0)
		return std::string();
	std::string out(size_t(un), '\0');
	WideCharToMultiByte(CP_UTF8, 0, w.data(), wn, out.data(), un, nullptr, nullptr);
	return out;
#else
	(void)raw;
	return std::string();
#endif
}
#ifdef _WIN32
std::string codepage_to_utf8(const std::string &raw, UINT cp)
{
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

std::string decode_lyric_text(const std::string &raw, const std::string &lang_hint)
{
	if (raw.empty() || is_valid_utf8_bytes(raw))
		return raw;
#ifdef _WIN32
	if (lang_hint == "JAP") {
		std::string s = codepage_to_utf8(raw, 932);
		if (!s.empty()) return s;
	} else if (lang_hint == "CHI") {
		std::string s = codepage_to_utf8(raw, 936);
		if (!s.empty()) return s;
		s = codepage_to_utf8(raw, 950);
		if (!s.empty()) return s;
	} else if (lang_hint == "RUS") {
		return cp1251_to_utf8(raw);
	}
	if (looks_like_cp1251(raw))
		return cp1251_to_utf8(raw);
	if (is_valid_shift_jis(raw)) {
		std::string s = codepage_to_utf8(raw, 932);
		if (!s.empty()) return s;
	}
	{
		std::string s = codepage_to_utf8(raw, 936);
		if (!s.empty()) return s;
		s = codepage_to_utf8(raw, 950);
		if (!s.empty()) return s;
	}
#else
	(void)lang_hint;
#endif
	return cp1251_to_utf8(raw);
}


// Приводит название трека к UTF-8. Если строка уже в UTF-8 — оставляет как есть.
// Иначе пробует Shift_JIS (японский) и Windows-1251 (кириллица); если не вышло — возвращает пустую строку (отобразится имя файла).
std::string title_text(const std::string &raw)
{
	bool utf8 = true;
	for (size_t i = 0; i < raw.size() && utf8;) {
		const u8 c = u8(raw[i]);
		const int more = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
		if (more < 0 || (more == 0 && c < 0x20) || i + size_t(more) + 1 > raw.size()) {
			utf8 = false;
			break;
		}
		for (int k = 1; k <= more; k++)
			if ((u8(raw[i + size_t(k)]) & 0xc0) != 0x80)
				utf8 = false;
		i += size_t(more) + 1;
	}
	// Если строка уже в валидном UTF-8 (включая японские иероглифы), возвращаем как есть
	if (utf8)
		return raw;
	// Если строка в Shift_JIS (японский), конвертируем в UTF-8
	if (is_valid_shift_jis(raw)) {
		std::string sjis = shift_jis_to_utf8(raw);
		if (!sjis.empty())
			return sjis;
	}
	// Если строка в Windows-1251 (кириллица), конвертируем в UTF-8
	if (looks_like_cp1251(raw))
		return cp1251_to_utf8(raw);
	return std::string();
}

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

// Если в файле отсутствует GS Reset: удерживает 10-й канал (индекс 9) на стандартных ударных XG (MSB 127, LSB 0),
// если файл отправляет не-ударный Bank Select или Part Mode = Normal без явного запроса мелодического тембра XG,
// а также нормализует неподдерживаемые банки GS MSB (1..63) на мелодических каналах в банк 0,
// чтобы инструменты не пропадали в тихие банки XG посреди композиции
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
		// Если в файле есть GS Reset, оставляем банки GS без изменений
		if (has_gs_reset[e.port])
			continue;
		auto &b = e.bytes;
		if (b.empty())
			continue;
		// Удерживаем партию 10 в режиме Drum1, если SysEx посреди трека пытается переключить её в Normal
		if (!explicit_normal_ch10[e.port] && b.size() >= 8 &&
		    b[0] == 0xf0 && b[1] == 0x43 && (b[2] & 0xf0) == 0x10 &&
		    b[3] == 0x4c && b[4] == 0x08 && b[5] == 0x09 && b[6] == 0x07 && b[7] == 0x00) {
			b[7] = 0x01; // Drum1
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
	// Подсчитываем такты для каждого участка музыкального размера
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

std::vector<event> chase(const std::vector<event> &events, double at)
{
	std::vector<event> out;
	// Параметры, для которых отправляется только последнее значение: порт × канал × (CC 0–127, 128 = канальный афтертач, 129 = питч-бенд)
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
		if (st >= 0xf0 || kind == 0xc0) {                 // SysEx и Program Change: отправляются строго по порядку
			out.push_back({ 0.0, e.bytes, e.port });
		} else if (kind == 0xb0 && e.bytes.size() >= 3) {
			const u8 cc = e.bytes[1];
			// Bank Select, Data Entry и RPN/NRPN: важен порядок следования
			if (cc == 0 || cc == 32 || cc == 6 || cc == 38 || (cc >= 96 && cc <= 101))
				out.push_back({ 0.0, e.bytes, e.port });
			else if (cc < 120)                               // Сообщения Channel Mode (120–127) не отправляем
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

// Открывает SMF как последовательность пар (время в секундах, массив байтов). Поддерживает форматы 0 и 1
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
	// Сначала собираем все треки в виде пар (tick, массив байтов)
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

	size_t pos = 8 + be32(&d[4]);
	for (u16 t = 0; t < ntrk && pos + 8 <= n; t++) {
		if (std::memcmp(&d[pos], "MTrk", 4)) break;
		const size_t len = be32(&d[pos + 4]);
		size_t p = pos + 8;
		const size_t end = std::min(p + len, n);
		pos = p + len;

		u64 tick = 0;
		u8  running = 0;
		// Порт назначения для каждого трека. Определяется по `FF 21 01 pp`, если нет — используется 0.
		// В старых файлах порт иногда задавался через `FF 04` (название инструмента), но этот вариант не используется.
		// Если явного указания порта и имени устройства нет, порт определяется по названию трека (`FF 03`) (issue #63)
		u8  port = 0;
		bool explicit_port = false;
		while (p < end) {
			u64 delta = 0;                       // Переменная длина (VLQ)
			while (p < end) {
				delta = (delta << 7) | (d[p] & 0x7f);
				if (!(d[p++] & 0x80)) break;
			}
			tick += delta;
			if (p >= end) break;

			u8 status = d[p];
			if (status < 0x80) status = running;  // Running Status (текущий статус)
			else p++;

			if (status == 0xff) {                 // Мета-событие
				const u8 type = d[p++];
				u64 l = 0;
				while (p < end) { l = (l << 7) | (d[p] & 0x7f); if (!(d[p++] & 0x80)) break; }
				if (type == 0x51 && l == 3)
					all.push_back({ tick, {}, true,
					                (u32(d[p]) << 16) | (d[p+1] << 8) | d[p+2], 0 });
				// Музыкальный размер (`FF 58 04 nn dd ..`, где dd — степень двойки) и название трека (первое имя первого трека)
				if (meta && type == 0x58 && l >= 2 && p + 2 <= end && d[p] && d[p + 1] < 8)
					meta->sig.push_back({ tick, int(d[p]), 1 << d[p + 1] });
				if (meta && type == 0x03 && t == 0 && meta->title.empty() && l >= 1 && l <= 128) {
					std::string name(d + p, d + std::min(p + size_t(l), end));
					while (!name.empty() && (name.back() == ' ' || name.back() == 0))
						name.pop_back();
					if (!name.empty() && port_from_track_name(name) < 0)
						meta->title = title_text(name);
				}
				if (type == 0x21 && l == 1) {
					port = d[p];
					explicit_port = true;
				}
				// Фирменное указание порта для секвенсоров Yamaha (`FF 7F 04 43 00 01 pp`, где pp начинается с 0).
				// Композиции на 3–4 порта для Yamaha MU128 и подобных модулей задают порт таким способом (05FINALE из issue #63)
				if (type == 0x7f && l == 4 && p + 4 <= end && d[p] == 0x43 && d[p + 1] == 0x00 && d[p + 2] == 0x01) {
					port = d[p + 3];
					explicit_port = true;
				}
				if (type == 0x03 && !explicit_port && l >= 1 && l <= 64) {
					const int tp = port_from_track_name(std::string(d + p, d + std::min(p + size_t(l), end)));
					if (tp >= 0)
						port = u8(tp);
				}
				if (type == 0x09 && l >= 1 && l <= 32) {
					// Вариант задания порта через имя устройства: проверяем только «A»–«D» или «Port 1»–«Port 4» (без учёта регистра)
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
				if (meta && (type == 0x01 || type == 0x05) && l >= 1 && p + size_t(l) <= end) {
					std::string txt(reinterpret_cast<const char *>(d + p), size_t(l));
					all.push_back({ tick, {}, false, 0, port, type, std::move(txt) });
				}
				
				p += size_t(l);
				continue;
			}
			if (status == 0xf0 || status == 0xf7) {   // Системное эксклюзивное сообщение (SysEx)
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

	// Пересчитываем тики в секунды с учётом изменений темпа
	double sec = 0.0, us_per_beat = 500000.0;   // По умолчанию 120 BPM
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
	if (meta && !meta->lyrics.empty()) {
		std::string lang_hint;
		bool has_05 = false;
		for (const auto &item : meta->lyrics) {
			if (item.new_line)
				has_05 = true;
			if (item.text.size() >= 3 && item.text[0] == '@' && (item.text[1] == 'L' || item.text[1] == 'l')) {
				std::string code = item.text.substr(2);
				while (!code.empty() && std::isspace(u8(code.back()))) code.pop_back();
				for (char &c : code) c = char(std::toupper(u8(c)));
				if (code.rfind("JAP", 0) == 0 || code == "JA") lang_hint = "JAP";
				else if (code.rfind("CHI", 0) == 0 || code == "ZH") lang_hint = "CHI";
				else if (code.rfind("RUS", 0) == 0 || code == "RU") lang_hint = "RUS";
				else if (code.rfind("ENG", 0) == 0 || code == "EN") lang_hint = "ENG";
			}
		}

		std::vector<lyric_syllable> raw_items = std::move(meta->lyrics);
		meta->lyrics.clear();
		bool pending_new_line = false;
		bool pending_clear = false;

		for (const auto &item : raw_items) {
			const bool is_05 = item.new_line;
			if (has_05 && !is_05 && item.text[0] != '@')
				continue;

			if (!item.text.empty() && item.text[0] == '@') {
				if (item.text.size() > 2 && (item.text[1] == 'T' || item.text[1] == 't')) {
					std::string hdr = decode_lyric_text(item.text.substr(2), lang_hint);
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

			std::string decoded = decode_lyric_text(item.text, lang_hint);
			std::string clean;
			clean.reserve(decoded.size());
			for (size_t i = 0; i < decoded.size(); i++) {
				const char c = decoded[i];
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
				meta->lyrics.push_back({ item.time, item.tick, std::move(clean), pending_new_line, pending_clear });
				pending_new_line = false;
				pending_clear = false;
			}
		}
	}
	
	if (meta)
		meta->format = detect_format(out);
	normalize_xg_gs_banks(out);
	return true;
}

// Читает данные из файла и передаёт их в load_from_memory (для совместимости с существующим кодом)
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
