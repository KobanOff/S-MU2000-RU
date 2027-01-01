// license:BSD-3-Clause

#include "player.h"
#include "bend_thinner.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <random>

// timeBeginPeriod() существует только в Windows, чтобы запросить у планировщика
// разрешение таймера 1 мс. macOS и так спит достаточно точно, поэтому там вызов не делается
#if defined(_WIN32)
#include <windows.h>
// Эти функции объявлены в заголовке winmm, а облегчённый windows.h его не подключает.
// CMake задаёт WIN32_LEAN_AND_MEAN для всего дерева, а Makefile — нет, поэтому
// их не хватало только при сборке через CMake. midi_in.cpp подключает его в любом случае.
#include <mmsystem.h>
#endif

namespace ui {

namespace {

bool is_valid_utf8(const std::string &s)
{
	size_t i = 0;
	while (i < s.size()) {
		const unsigned char c = static_cast<unsigned char>(s[i]);
		if (c < 0x80) {
			i++;
		} else if ((c & 0xe0) == 0xc0 && i + 1 < s.size()) {
			const unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
			if ((c1 & 0xc0) != 0x80 || c < 0xc2)
				return false;
			i += 2;
		} else if ((c & 0xf0) == 0xe0 && i + 2 < s.size()) {
			const unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
			const unsigned char c2 = static_cast<unsigned char>(s[i + 2]);
			if ((c1 & 0xc0) != 0x80 || (c2 & 0xc0) != 0x80)
				return false;
			if (c == 0xe0 && c1 < 0xa0)
				return false;
			i += 3;
		} else if ((c & 0xf8) == 0xf0 && i + 3 < s.size()) {
			const unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
			const unsigned char c2 = static_cast<unsigned char>(s[i + 2]);
			const unsigned char c3 = static_cast<unsigned char>(s[i + 3]);
			if ((c1 & 0xc0) != 0x80 || (c2 & 0xc0) != 0x80 || (c3 & 0xc0) != 0x80)
				return false;
			if ((c == 0xf0 && c1 < 0x90) || (c == 0xf4 && c1 > 0x8f) || c > 0xf4)
				return false;
			i += 4;
		} else {
			return false;
		}
	}
	return true;
}

#if defined(_WIN32)
std::string decode_codepage_utf8(const std::string &s, UINT cp)
{
	const int wlen = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), nullptr, 0);
	if (wlen <= 0)
		return {};
	std::wstring wide(size_t(wlen), L'\0');
	MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS, s.data(), int(s.size()), wide.data(), wlen);
	const int ulen = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wlen, nullptr, 0, nullptr, nullptr);
	if (ulen <= 0)
		return {};
	std::string out(size_t(ulen), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.data(), wlen, out.data(), ulen, nullptr, nullptr);
	return out;
}
#endif

// Декодирует название трека из Shift-JIS (CP932) или Windows-1251, если внутри SMF
// оно записано не в UTF-8, чтобы в плеере не появлялись символы замены.
std::string normalize_title(const std::string &raw)
{
	if (raw.empty() || is_valid_utf8(raw))
		return raw;
#if defined(_WIN32)
	// Японские MIDI-файлы (XG / GS) почти всегда используют CP932 (Shift-JIS)
	std::string sjis = decode_codepage_utf8(raw, 932);
	if (!sjis.empty())
		return sjis;
	// Кириллица из старых русских MIDI-файлов
	std::string cp1251 = decode_codepage_utf8(raw, 1251);
	if (!cp1251.empty())
		return cp1251;
#endif
	// Запасной вариант: отбрасываем невалидные байты, оставляя читаемые символы
	std::string clean;
	clean.reserve(raw.size());
	for (unsigned char c : raw)
		if (c >= 0x20 && c < 0x7f)
			clean.push_back(char(c));
	return clean;
}

bool has_initial_reset(const std::vector<smf::event> &events)
{
	for (const auto &e : events) {
		const auto &m = e.bytes;
		if (m.size() == 3 && (m[0] & 0xf0) == 0x90 && m[2]) break;
		if (m.size() < 6 || m.front() != 0xf0 || m.back() != 0xf7) continue;
		if (m.size() == 6 && m[1] == 0x7e && m[3] == 9 && (m[4] == 1 || m[4] == 3))
			return true; // GM / GM2
		if (m.size() == 11 && m[1] == 0x41 && m[3] == 0x42 && m[4] == 0x12 &&
		    m[5] == 0x40 && m[6] == 0 && m[7] == 0x7f && m[8] == 0 && m[9] == 0x41)
			return true; // GS
		if (m.size() == 9 && m[1] == 0x43 && (m[2] & 0xf0) == 0x10 && m[3] == 0x4c &&
		    m[4] == 0 && m[5] == 0 && (m[6] == 0x7e || m[6] == 0x7f) && m[7] == 0)
			return true; // XG System On / All Parameter Reset
	}
	return false;
}

// Глушит зависшие ноты на всех 16 каналах портов A и B
void all_off(bridge &br)
{
	for (int ch = 0; ch < 16; ch++) {
		const u8 msg[3] = { u8(0xb0 | ch), 0x7b, 0x00 };   // All Notes Off
		const u8 sus[3] = { u8(0xb0 | ch), 0x40, 0x00 };   // отпустить педаль сустейна
		br.send(msg, 3);
		br.send(sus, 3);
		br.send_b(msg, 3);
		br.send_b(sus, 3);
	}
}

std::string file_name(const std::string &path)
{
	const size_t slash = path.find_last_of("/\\");
	return slash == std::string::npos ? path : path.substr(slash + 1);
}

std::string lower_ascii(const std::string &s)
{
	std::string out = s;
	for (char &c : out)
		if (c >= 'A' && c <= 'Z')
			c = char(c - 'A' + 'a');
	return out;
}

// Пауза между окончанием одной композиции и запуском следующей (чтобы затух хвост звука)
constexpr double GAP = 1.0;

} // namespace


// ---- Список воспроизведения

std::vector<player::entry> player::list() const
{
	std::lock_guard<std::mutex> lock(m_lock);
	return m_list;
}

std::string player::name() const
{
	std::lock_guard<std::mutex> lock(m_lock);
	const int c = m_cur.load(std::memory_order_relaxed);
	if (c < 0 || c >= int(m_list.size()))
		return std::string();
	return m_list[size_t(c)].title.empty() ? m_list[size_t(c)].name : m_list[size_t(c)].title;
}

// Единая точка создания элемента списка: длительность и число портов определяются здесь,
// чтобы совпадать с тем, что поток воспроизведения выводит в строку состояния
static player::entry make_entry(const std::string &path, const std::string &name,
                                const std::string &title, const std::string &format,
                                const std::vector<smf::event> &evs)
{
	player::entry e;
	e.path = path;
	e.name = name;
	e.title = normalize_title(title);
	e.format = format.empty() ? std::string("GM") : format;
	e.length = evs.back().time;
	for (const smf::event &x : evs)
		e.ports = std::max(e.ports, int(x.port) + 1);
	return e;
}

bool player::add(const std::string &path, std::string &err, int *index)
{
	{
		std::lock_guard<std::mutex> lock(m_lock);
		for (size_t i = 0; i < m_list.size(); i++)
			if (m_list[i].path == path) {
				if (index)
					*index = int(i);
				return true;
			}
	}
	std::vector<smf::event> evs;
	smf::song_meta meta;
	if (!smf::load(path, evs, err, &meta))
		return false;
	if (evs.empty()) {
		err = "пустой файл";
		return false;
	}
	entry e = make_entry(path, file_name(path), meta.title, meta.format, evs);
	std::lock_guard<std::mutex> lock(m_lock);
	int max_order = -1;
	for (const entry &item : m_list)
		max_order = std::max(max_order, item.added_order);
	e.added_order = max_order + 1;
	m_list.push_back(std::move(e));
	m_order.clear();
	m_rev++;
	if (index)
		*index = int(m_list.size()) - 1;
	return true;
}

bool player::add_from_memory(const u8 *data, size_t size, const std::string &name,
                             std::string &err, int *index)
{
	std::vector<smf::event> evs;
	smf::song_meta meta;
	if (!smf::load_from_memory(data, size, evs, err, &meta))
		return false;
	if (evs.empty()) {
		err = "пустой файл";
		return false;
	}
	entry e = make_entry(std::string(), name, meta.title, meta.format, evs);
	e.evs = std::move(evs);   // у композиции в памяти нет пути, здесь хранятся все её события
	std::lock_guard<std::mutex> lock(m_lock);
	int max_order = -1;
	for (const entry &item : m_list)
		max_order = std::max(max_order, item.added_order);
	e.added_order = max_order + 1;
	m_list.push_back(std::move(e));
	m_order.clear();
	m_rev++;
	if (index)
		*index = int(m_list.size()) - 1;
	return true;
}

void player::remove(int index)
{
	bool was_current = false;
	{
		std::lock_guard<std::mutex> lock(m_lock);
		if (index < 0 || index >= int(m_list.size()))
			return;
		const int c = m_cur.load(std::memory_order_relaxed);
		was_current = c == index;
		if (!was_current) {
			m_list.erase(m_list.begin() + index);
			m_order.clear();
			m_rev++;
			if (c > index)
				m_cur.store(c - 1, std::memory_order_relaxed);
			return;
		}
	}
	// Удаление текущей композиции: сначала остановить воспроизведение вне мьютекса
	stop();
	std::lock_guard<std::mutex> lock(m_lock);
	if (index < int(m_list.size()))
		m_list.erase(m_list.begin() + index);
	m_order.clear();
	m_rev++;
	m_cur.store(m_list.empty() ? -1 : std::min(index, int(m_list.size()) - 1), std::memory_order_relaxed);
}

void player::move(int from, int to)
{
	std::lock_guard<std::mutex> lock(m_lock);
	const int n = int(m_list.size());
	if (from < 0 || from >= n || to < 0 || to >= n || from == to)
		return;
	entry e = std::move(m_list[size_t(from)]);
	m_list.erase(m_list.begin() + from);
	m_list.insert(m_list.begin() + to, std::move(e));
	m_order.clear();
	m_rev++;
	// Обновить индекс текущей композиции
	int c = m_cur.load(std::memory_order_relaxed);
	if (c == from)
		c = to;
	else if (from < c && c <= to)
		c--;
	else if (to <= c && c < from)
		c++;
	m_cur.store(c, std::memory_order_relaxed);
}

void player::sort_by(int column, bool ascending)
{
	std::lock_guard<std::mutex> lock(m_lock);
	const int n = int(m_list.size());
	if (n < 2)
		return;
	const int cur = m_cur.load(std::memory_order_relaxed);
	std::vector<int> idx(size_t(n), 0);
	for (int i = 0; i < n; i++)
		idx[size_t(i)] = i;

	auto display_name = [](const entry &e) {
		return lower_ascii(e.title.empty() ? e.name : e.title);
	};

	std::stable_sort(idx.begin(), idx.end(), [&](int a, int b) {
		const entry &ea = m_list[size_t(a)];
		const entry &eb = m_list[size_t(b)];
		int cmp = 0;
		if (column == 0) {
			cmp = (ea.added_order < eb.added_order) ? -1 : (ea.added_order > eb.added_order ? 1 : 0);
		} else if (column == 1) {
			const std::string sa = display_name(ea);
			const std::string sb = display_name(eb);
			cmp = (sa < sb) ? -1 : (sa > sb ? 1 : 0);
		} else if (column == 2) {
			cmp = (ea.format < eb.format) ? -1 : (ea.format > eb.format ? 1 : 0);
		} else if (column == 3) {
			cmp = (ea.length < eb.length) ? -1 : (ea.length > eb.length ? 1 : 0);
		}
		if (cmp == 0)
			cmp = (ea.added_order < eb.added_order) ? -1 : (ea.added_order > eb.added_order ? 1 : 0);
		return ascending ? (cmp < 0) : (cmp > 0);
	});

	std::vector<entry> sorted;
	sorted.reserve(size_t(n));
	int new_cur = cur;
	for (int i = 0; i < n; i++) {
		if (idx[size_t(i)] == cur)
			new_cur = i;
		sorted.push_back(std::move(m_list[size_t(idx[size_t(i)])]));
	}
	m_list = std::move(sorted);
	m_order.clear();
	m_rev++;
	m_cur.store(new_cur, std::memory_order_relaxed);
}

void player::clear()
{
	stop();
	std::lock_guard<std::mutex> lock(m_lock);
	m_list.clear();
	m_order.clear();
	m_rev++;
	m_cur.store(-1, std::memory_order_relaxed);
}

std::vector<std::string> player::paths() const
{
	std::lock_guard<std::mutex> lock(m_lock);
	std::vector<std::string> out;
	for (const entry &e : m_list)
		if (!e.path.empty())
			out.push_back(e.path);
	return out;
}

void player::reshuffle(int first)
{
	m_order.resize(m_list.size());
	for (size_t i = 0; i < m_order.size(); i++)
		m_order[i] = int(i);
	static std::mt19937 rng{ std::random_device{}() };
	std::shuffle(m_order.begin(), m_order.end(), rng);
	// Начинаем с текущей композиции, чтобы не повторять её подряд
	const auto it = std::find(m_order.begin(), m_order.end(), first);
	if (it != m_order.end())
		std::iter_swap(m_order.begin(), it);
}

int player::after(int index, int step)
{
	const int n = int(m_list.size());
	if (n == 0)
		return -1;
	const loop_mode mode = loop();
	if (mode == loop_mode::shuffle) {
		if (m_order.size() != m_list.size())
			reshuffle(index);
		const auto it = std::find(m_order.begin(), m_order.end(), index);
		int k = it == m_order.end() ? 0 : int(it - m_order.begin()) + step;
		if (k >= n) {                      // круг пройден: перемешиваем заново
			reshuffle(-1);
			k = 0;
		}
		if (k < 0)
			k = n - 1;
		return m_order[size_t(k)];
	}
	int k = index + step;
	if (k >= n)
		return mode == loop_mode::none ? -1 : 0;
	if (k < 0)
		return mode == loop_mode::none ? 0 : n - 1;
	return k;
}

// ---- Управление

bool player::start(const std::string &path, bridge &br, std::string &err)
{
	int index = -1;
	if (!add(path, err, &index))
		return false;
	play(index, br);
	return true;
}

bool player::start_from_memory(const u8 *data, size_t size, const std::string &name,
                               bridge &br, std::string &err)
{
	int index = -1;
	if (!add_from_memory(data, size, name, err, &index))
		return false;
	play(index, br);
	return true;
}

void player::launch(bridge &br)
{
	m_quit.store(false);
	m_playing.store(true, std::memory_order_release);
	m_thread = std::thread([this, &br] { run(br); });
}

void player::play(int index, bridge &br)
{
	{
		std::lock_guard<std::mutex> lock(m_lock);
		if (index < 0 || index >= int(m_list.size()))
			return;
		// Длительность и число портов запрашиваются ещё до открытия файла потоком воспроизведения
		m_len.store(m_list[size_t(index)].length, std::memory_order_relaxed);
		m_ports_used.store(m_list[size_t(index)].ports, std::memory_order_relaxed);
	}
	m_paused.store(false, std::memory_order_relaxed);
	if (m_playing.load(std::memory_order_acquire) && m_thread.joinable()) {
		m_jump.store(index, std::memory_order_release);     // переключить композицию в работающем потоке
		return;
	}
	if (m_thread.joinable())
		m_thread.join();
	m_cur.store(index, std::memory_order_relaxed);
	m_jump.store(-1);
	m_step.store(0);
	m_seek.store(-1.0);
	launch(br);
}

void player::select(int index)
{
	if (m_playing.load(std::memory_order_acquire))
		return;
	std::string path, err;
	std::vector<u8> raw_bytes;
	bool from_mem = false;
	{
		std::lock_guard<std::mutex> lock(m_lock);
		if (index < 0 || index >= int(m_list.size()))
			return;
		m_cur.store(index, std::memory_order_relaxed);
		m_pos.store(0.0, std::memory_order_relaxed);
		m_len.store(m_list[size_t(index)].length, std::memory_order_relaxed);
		m_ports_used.store(m_list[size_t(index)].ports, std::memory_order_relaxed);
		path = m_list[size_t(index)].path;
		from_mem = path.empty();
		if (from_mem)
			m_meta = smf::song_meta{};
	}
	if (!from_mem) {
		std::vector<smf::event> evs;
		smf::song_meta meta;
		smf::load(path, evs, err, &meta);
		std::lock_guard<std::mutex> lock(m_lock);
		m_meta = std::move(meta);
	}
	m_meta_rev.fetch_add(1, std::memory_order_release);
}

void player::stop()
{
	m_quit.store(true, std::memory_order_release);
	if (m_thread.joinable())
		m_thread.join();
	m_playing.store(false, std::memory_order_release);
	m_paused.store(false, std::memory_order_relaxed);
	m_state.store(int(state::stopped), std::memory_order_relaxed);
	m_pos.store(0);
}

void player::next() { if (playing()) m_step.store(1, std::memory_order_release); }

void player::prev()
{
	if (!playing())
		return;
	if (position() > 2.0)
		m_seek.store(0.0, std::memory_order_release);
	else
		m_step.store(-1, std::memory_order_release);
}

void player::pause(bool on) { if (playing()) m_paused.store(on, std::memory_order_release); }

void player::seek(double sec)
{
	if (playing())
		m_seek.store(std::max(0.0, sec), std::memory_order_release);
}

bool player::beat(int &bar, int &beat_, double &bpm) const
{
	if (!playing())
		return false;
	std::lock_guard<std::mutex> lock(m_lock);
	m_meta.bar_beat(position(), bar, beat_, bpm);
	return true;
}
void player::set_transpose(int semitones)
{
	semitones = std::clamp(semitones, -12, 12);
	if (m_transpose.exchange(semitones, std::memory_order_relaxed) != semitones)
		m_transpose_dirty.store(true, std::memory_order_release);
}

void player::set_tempo_scale(float scale)
{
	scale = std::clamp(scale, 0.5f, 2.0f);
	m_tempo_scale.store(scale, std::memory_order_relaxed);
}


// ---- Поток воспроизведения: открывает и проигрывает композиции по очереди

void player::run(bridge &br)
{
	// Устанавливаем разрешение таймера 1 мс вместо стандартных 15.6 мс, чтобы не плавал ритм
#if defined(_WIN32)
	timeBeginPeriod(1);
#endif
	using clock = std::chrono::steady_clock;
	auto send = [&br](int to, const u8 *d, size_t n) {
		if (to == 0)      br.send(d, n);
		else if (to > 0)  br.send_port(to, d, n);
	};
	auto quit = [this] { return m_quit.load(std::memory_order_acquire); };
	// Ожидание с проверкой флагов остановки и переключения трека
	auto wait = [&](double sec) {
		const auto until = clock::now() + std::chrono::duration<double>(sec);
		while (clock::now() < until && !quit() && m_jump.load() < 0 && m_step.load() == 0)
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
	};

	while (!quit()) {
		// ---- Открытие композиции
		std::string path;
		std::vector<smf::event> events;
		smf::song_meta meta;
		{
			std::lock_guard<std::mutex> lock(m_lock);
			const int c = m_cur.load(std::memory_order_relaxed);
			if (c < 0 || c >= int(m_list.size()))
				break;
			const entry &e = m_list[size_t(c)];
			path = e.path;
			events = e.evs;   // треки из памяти (iOS, wasm) уже загружены заранее
		}
		std::string err;
		const bool ok = (events.empty() ? smf::load(path, events, err, &meta)
		                                : true) && !events.empty();
		int ports = 1;
		for (const smf::event &e : events)
			ports = std::max(ports, int(e.port) + 1);
		{
			std::lock_guard<std::mutex> lock(m_lock);
			m_meta = meta;
		}
		m_meta_rev.fetch_add(1, std::memory_order_release);		
		m_ports_used.store(ports, std::memory_order_relaxed);
		m_len.store(ok ? events.back().time : 0.0, std::memory_order_relaxed);
		m_pos.store(0.0, std::memory_order_relaxed);
		m_seek.store(-1.0);
		const bool needs_reset = ok && !has_initial_reset(events);
		auto begin_song = [&] {
			if (needs_reset && player_reset()) {
				static constexpr u8 xg_on[] = { 0xf0, 0x43, 0x10, 0x4c, 0x00, 0x00, 0x7e, 0x00, 0xf7 };
				m_state.store(int(state::chasing), std::memory_order_relaxed);
				br.send(xg_on, sizeof(xg_on));
				wait(0.300);   // Даём движку время перестроить эффекты.
			}
			while (ok && !quit() && m_jump.load() < 0 && !m_step.load() && !br.begin_song())
				wait(0.005);
		};
		begin_song();
		m_state.store(int(state::playing), std::memory_order_relaxed);

		// ---- Воспроизведение
		bend_thinner thinner;   // используется при включённом set_thin_bends
		size_t at = 0;
		double pos = 0.0;
		auto last = clock::now();
		bool was_paused = false;
		int step = 0, jump = -1;
		while (ok && !quit()) {
			jump = m_jump.exchange(-1);
			step = m_step.exchange(0);
			if (jump >= 0 || step)
				break;

			// Перемотка: глушим звучащие ноты, догоняем контроллеры до целевой точки и продолжаем
			const double to_sec = m_seek.exchange(-1.0);
			if (to_sec >= 0.0) {
				m_state.store(int(state::chasing), std::memory_order_relaxed);
				all_off(br);
				begin_song();
				if (quit() || m_jump.load() >= 0 || m_step.load() != 0)
					continue;
				const double target = std::min(to_sec, events.back().time);
				const bool fold = m_fold.load(std::memory_order_relaxed), usb = m_usb.load(std::memory_order_relaxed);
				size_t bytes = 0;
				for (const smf::event &e : smf::chase(events, target)) {
					send(smf::mu_port(e.port, fold, usb, br.board_port()), e.bytes.data(), e.bytes.size());
					bytes += e.bytes.size();
				}
				at = size_t(std::lower_bound(events.begin(), events.end(), target,
				                             [](const smf::event &e, double t) { return e.time < t; }) - events.begin());
				pos = target;
				m_pos.store(pos, std::memory_order_relaxed);
				// Ждём, пока синтезатор прочитает все сообщения настройки
				wait(double(bytes) / (usb ? 10000.0 : 3125.0) + 0.05);
				m_state.store(int(m_paused.load() ? state::paused : state::playing), std::memory_order_relaxed);
				thinner = bend_thinner();
				last = clock::now();
				continue;
			}

			// Пауза: останавливаем отсчёт времени и глушим активные ноты
			if (m_paused.load(std::memory_order_acquire)) {
				if (!was_paused) {
					all_off(br);
					was_paused = true;
					m_state.store(int(state::paused), std::memory_order_relaxed);
				}
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
				last = clock::now();
				continue;
			}
			if (was_paused) {
				was_paused = false;
				m_state.store(int(state::playing), std::memory_order_relaxed);
			}

			const auto now = clock::now();
			const float speed = m_tempo_scale.load(std::memory_order_relaxed);
			pos += std::chrono::duration<double>(now - last).count() * double(speed);
			last = now;
			m_pos.store(std::min(pos, events.back().time), std::memory_order_relaxed);

			if (m_transpose_dirty.exchange(false, std::memory_order_acquire))
				all_off(br);

			// Отправляем накопившиеся события на соответствующие MIDI-порты A–D
			const bool fold = m_fold.load(std::memory_order_relaxed);
			const bool usb  = m_usb.load(std::memory_order_relaxed);
			const bool thin = m_thin.load(std::memory_order_relaxed);
			const int tr = m_transpose.load(std::memory_order_relaxed);
			while (at < events.size() && events[at].time <= pos) {
				const smf::event &e = events[at];
				const int to = smf::mu_port(e.port, fold, usb, br.board_port());
				at++;
				u8 buf[4];
				const u8 *data = e.bytes.data();
				const size_t sz = e.bytes.size();
				if (tr != 0 && sz == 3 && ((data[0] & 0xf0) == 0x90 || (data[0] & 0xf0) == 0x80) && (data[0] & 0x0f) != 9) {
					buf[0] = data[0];
					buf[1] = u8(std::clamp(int(data[1]) + tr, 0, 127));
					buf[2] = data[2];
					data = buf;
				}
				if (thin)
					thinner.event(to, data, sz, e.time, send);
				else
					send(to, data, sz);
			}
			// Отправляем отложенные сообщения pitch bend по истечении интервала GAP
			const bool done = at >= events.size();
			thinner.tick(pos, !thin || done, send);
			if (done)
				break;

			// Спим короткими интервалами до следующего события
			const double until = events[at].time - pos;
			std::this_thread::sleep_for(std::chrono::milliseconds(until > 0.010 ? 5 : 1));
		}
		all_off(br);
		if (quit())
			break;

		// ---- Выбор следующей композиции
		int next_index = -1;
		{
			std::lock_guard<std::mutex> lock(m_lock);
			const int c = m_cur.load(std::memory_order_relaxed);
			if (jump >= 0)
				next_index = jump < int(m_list.size()) ? jump : -1;
			else if (step)
				next_index = after(c, step);
			else if (loop() == loop_mode::one)
				next_index = c;
			else
				next_index = after(c, 1);
		}
		if (next_index < 0)
			break;
		// Если трек доиграл сам, выдерживаем короткую паузу перед следующим
		if (jump < 0 && !step) {
			wait(GAP);
			if (quit())
				break;
			const int j = m_jump.exchange(-1);
			if (j >= 0)
				next_index = j;
		}
		m_cur.store(next_index, std::memory_order_relaxed);
	}

#if defined(_WIN32)
	timeEndPeriod(1);
#endif
	m_state.store(int(state::stopped), std::memory_order_relaxed);
	m_pos.store(0);
	m_playing.store(false, std::memory_order_release);
}

} // namespace ui
