#pragma once
#include <string>
#include <vector>
#include <filesystem>
#include <list>

class player {
public:
	struct entry {
		std::filesystem::path path;
		std::string name;
		std::string format = "GM";
		int added_order = 0;
		double duration = 0;
	};
	enum repeat_mode {
		repeat_none = 0,
		repeat_one = 1,
		repeat_all = 2,
	};

	player();
	~player();

	void update();

	void play();
	void pause();
	void stop();
	void next();
	void prev();

	void select(const std::list<entry>::iterator& it);
	void remove(const std::list<entry>::iterator& it);
	void clear();

	void add(const std::filesystem::path& path);
	void add_all(const std::vector<std::filesystem::path>& paths);
	void sort_by(int column, bool ascending);

	bool is_playing() const { return m_playing; }
	bool is_paused() const { return m_paused; }
	const std::list<entry>& list() const { return m_list; }
	std::list<entry>::iterator current() { return m_cur; }
	std::list<entry>::const_iterator current() const { return m_cur; }
	std::list<entry>::iterator end() { return m_list.end(); }
	std::list<entry>::const_iterator end() const { return m_list.end(); }

	double elapsed() const { return m_elapsed; }
	double duration() const;
	void seek(double sec);

	repeat_mode repeat() const { return m_repeat; }
	void set_repeat(repeat_mode m) { m_repeat = m; }

private:
	std::list<entry> m_list;
	std::list<entry>::iterator m_cur;
	bool m_playing = false;
	bool m_paused = false;
	double m_elapsed = 0;
	int m_next_order = 0;
	repeat_mode m_repeat = repeat_none;
};
