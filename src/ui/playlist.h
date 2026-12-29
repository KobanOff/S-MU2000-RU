// license:BSD-3-Clause
//
// MIDI プレイヤーの曲の並びを、ファイルに書いて読み戻す（issue #211）。形は M3U（ほかのプレイヤーも読める、
// 1 行 1 ファイルのテキスト）。UTF-8 で、頭に "#EXTM3U"。# で始まる行は飛ばす。相対の道はリストのファイルの
// 場所から読む。gui は設定のフォルダーの playlist.m3u に、一覧が変わるたびに書き、起動のときに読み戻す

#ifndef S_MU2000_UI_PLAYLIST_H
#define S_MU2000_UI_PLAYLIST_H

#pragma once

#include "../compat/paths.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace ui::playlist {

// 設定のフォルダーの playlist.m3u（作れなければ空）
inline std::string default_path()
{
	const std::string base = smu2000::ensure_config_dir();
	return base.empty() ? std::string() : smu2000::join(base, "playlist.m3u");
}

// Пользовательские плейлисты хранятся в подпапке playlists/ внутри папки конфигурации
inline std::string playlists_dir()
{
	const std::string base = smu2000::ensure_config_dir();
	if (base.empty())
		return std::string();
	const std::string dir = smu2000::join(base, "playlists");
	std::error_code ec;
	std::filesystem::create_directories(std::filesystem::u8path(dir), ec);
	return dir;
}

inline std::string sanitize_name(const std::string &raw)
{
	std::string out;
	out.reserve(raw.size());
	for (unsigned char c : raw) {
		if (c < 32 || c == '<' || c == '>' || c == ':' || c == '"' || c == '/' || c == '\\' || c == '|' || c == '?' || c == '*')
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

inline std::string named_path(const std::string &name)
{
	const std::string dir = playlists_dir();
	const std::string clean = sanitize_name(name);
	if (dir.empty() || clean.empty())
		return std::string();
	return smu2000::join(dir, clean + ".m3u8");
}

inline std::vector<std::string> list_saved()
{
	std::vector<std::string> names;
	const std::string dir = playlists_dir();
	if (dir.empty())
		return names;
	std::error_code ec;
	for (const auto &entry : std::filesystem::directory_iterator(std::filesystem::u8path(dir), ec)) {
		if (!entry.is_regular_file(ec))
			continue;
		const std::filesystem::path p = entry.path();
		std::string ext = p.extension().u8string();
		for (char &ch : ext)
			if (ch >= 'A' && ch <= 'Z')
				ch = char(ch - 'A' + 'a');
		if (ext == ".m3u" || ext == ".m3u8")
			names.push_back(p.stem().u8string());
	}
	std::sort(names.begin(), names.end());
	return names;
}

// .m3u / .m3u8 か（大文字小文字を問わない）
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

// 読む。並んでいる道（読めなければ空）
inline std::vector<std::string> read(const std::string &path)
{
	std::vector<std::string> out;
	std::FILE *f = std::fopen(path.c_str(), "rb");
	if (!f) {
		std::error_code ec;
		std::filesystem::path fp = std::filesystem::u8path(path);
		if (std::filesystem::exists(fp, ec)) {
			// Fallback for UTF-8 paths on Windows
#ifdef _WIN32
			f = _wfopen(fp.c_str(), L"rb");
#endif
		}
	}
	if (!f)
		return out;
	std::string text;
	char buf[8192];
	size_t n;
	while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0 && text.size() < (8u << 20))
		text.append(buf, n);
	std::fclose(f);
	if (text.size() >= 3 && u8(text[0]) == 0xef && u8(text[1]) == 0xbb && u8(text[2]) == 0xbf)
		text.erase(0, 3);                       // UTF-8 の BOM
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
		// 絶対の道（/…、C:\…、\\…）でなければ、リストの場所から
		const bool absolute = line[0] == '/' || line[0] == '\\' || (line.size() > 2 && line[1] == ':');
		out.push_back(absolute || dir.empty() ? line : smu2000::join(dir, line));
	}
	return out;
}

// 書く。うまくいけば true
inline bool write(const std::string &path, const std::vector<std::string> &paths)
{
	std::string text = "#EXTM3U\n";
	for (const std::string &p : paths)
		if (!p.empty())
			text += p + "\n";
	const std::string tmp = path + ".tmp";
#ifdef _WIN32
	std::FILE *f = _wfopen(std::filesystem::u8path(tmp).c_str(), L"wb");
#else
	std::FILE *f = std::fopen(tmp.c_str(), "wb");
#endif
	if (!f)
		return false;
	const bool ok = std::fwrite(text.data(), 1, text.size(), f) == text.size();
	if (std::fclose(f) != 0 || !ok) {
		std::error_code ec;
		std::filesystem::remove(std::filesystem::u8path(tmp), ec);
		return false;
	}
	std::error_code ec;
	std::filesystem::remove(std::filesystem::u8path(path), ec);
	std::filesystem::rename(std::filesystem::u8path(tmp), std::filesystem::u8path(path), ec);
	return !ec;
}

} // namespace ui::playlist

#endif // S_MU2000_UI_PLAYLIST_H
