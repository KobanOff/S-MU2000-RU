#include "smf.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

namespace smf {
namespace {

uint16_t read_be16(const uint8_t* p) {
    return (uint16_t(p[0]) << 8) | uint16_t(p[1]);
}

uint32_t read_be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
           (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

bool read_vlq(const uint8_t* data, size_t size, size_t& pos, uint32_t& out) {
    uint32_t v = 0;
    for (int i = 0; i < 4; ++i) {
        if (pos >= size) return false;
        uint8_t b = data[pos++];
        v = (v << 7) | (b & 0x7Fu);
        if ((b & 0x80u) == 0) {
            out = v;
            return true;
        }
    }
    return false;
}

bool is_valid_utf8(std::string_view s) {
    size_t i = 0;
    while (i < s.size()) {
        uint8_t c = uint8_t(s[i]);
        if (c < 0x80) {
            ++i;
            continue;
        }
        size_t len = 0;
        uint32_t cp = 0;
        if ((c & 0xE0) == 0xC0) {
            len = 2;
            cp = c & 0x1F;
            if (cp < 2) return false;
        } else if ((c & 0xF0) == 0xE0) {
            len = 3;
            cp = c & 0x0F;
        } else if ((c & 0xF8) == 0xF0) {
            len = 4;
            cp = c & 0x07;
        } else {
            return false;
        }
        if (i + len > s.size()) return false;
        for (size_t j = 1; j < len; ++j) {
            uint8_t cc = uint8_t(s[i + j]);
            if ((cc & 0xC0) != 0x80) return false;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if (len == 3 && cp < 0x800) return false;
        if (len == 4 && (cp < 0x10000 || cp > 0x10FFFF)) return false;
        if (cp >= 0xD800 && cp <= 0xDFFF) return false;
        i += len;
    }
    return true;
}

void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(char(cp));
    } else if (cp < 0x800) {
        out.push_back(char(0xC0 | (cp >> 6)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(char(0xE0 | (cp >> 12)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(char(0xF0 | (cp >> 18)));
        out.push_back(char(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(char(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(char(0x80 | (cp & 0x3F)));
    }
}

std::string cp1251_to_utf8(std::string_view s) {
    static constexpr uint16_t kTable[128] = {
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
    out.reserve(s.size() * 2);
    for (unsigned char c : s) {
        if (c < 0x80) {
            out.push_back(char(c));
        } else {
            append_utf8(out, kTable[c - 0x80]);
        }
    }
    return out;
}

std::string sanitize_title(std::string_view raw) {
    while (!raw.empty() && (uint8_t(raw.back()) <= 0x20)) raw.remove_suffix(1);
    while (!raw.empty() && (uint8_t(raw.front()) <= 0x20)) raw.remove_prefix(1);
    if (raw.empty()) return {};

    std::string utf8 = is_valid_utf8(raw) ? std::string(raw) : cp1251_to_utf8(raw);

    std::string cleaned;
    cleaned.reserve(utf8.size());
    size_t printable = 0;
    size_t i = 0;
    while (i < utf8.size()) {
        uint8_t c = uint8_t(utf8[i]);
        if (c < 0x20) {
            if (c == 0x09) cleaned.push_back(' ');
            ++i;
            continue;
        }
        if (c == 0x7F) {
            ++i;
            continue;
        }
        if (c < 0x80) {
            cleaned.push_back(char(c));
            if (c > 0x20) ++printable;
            ++i;
            continue;
        }
        size_t len = 0;
        uint32_t cp = 0;
        if ((c & 0xE0) == 0xC0) { len = 2; cp = c & 0x1F; }
        else if ((c & 0xF0) == 0xE0) { len = 3; cp = c & 0x0F; }
        else if ((c & 0xF8) == 0xF0) { len = 4; cp = c & 0x07; }
        else { ++i; continue; }

        if (i + len > utf8.size()) break;
        for (size_t j = 1; j < len; ++j) {
            cp = (cp << 6) | (uint8_t(utf8[i + j]) & 0x3F);
        }
        if (cp == 0xFFFD) {
            i += len;
            continue;
        }
        cleaned.append(utf8, i, len);
        ++printable;
        i += len;
    }

    while (!cleaned.empty() && cleaned.back() == ' ') cleaned.pop_back();
    while (!cleaned.empty() && cleaned.front() == ' ') cleaned.erase(cleaned.begin());
    if (printable == 0) return {};
    return cleaned;
}

std::string detect_format(const std::vector<event>& evs) {
    bool has_xg = false;
    bool has_gs = false;
    bool has_gm2 = false;
    bool has_gs_banks = false;
    bool has_gm2_banks = false;

    for (const auto& e : evs) {
        if (e.bytes.empty()) continue;
        uint8_t st = e.bytes[0];
        if (st == 0xF0) {
            // XG System On / XG SysEx: F0 43 1n 4C ...
            if (e.bytes.size() >= 4 && e.bytes[1] == 0x43 && e.bytes[3] == 0x4C) {
                has_xg = true;
            }
            // GS Reset / GS SysEx: F0 41 1n 42 12 ...
            if (e.bytes.size() >= 5 && e.bytes[1] == 0x41 && e.bytes[3] == 0x42 && e.bytes[4] == 0x12) {
                has_gs = true;
            }
            // Universal Non-Real Time System On: F0 7E 7F 09 xx F7
            if (e.bytes.size() >= 5 && e.bytes[1] == 0x7E && e.bytes[3] == 0x09) {
                if (e.bytes[4] == 0x03) has_gm2 = true;
            }
        } else if ((st & 0xF0) == 0xB0 && e.bytes.size() >= 3) {
            uint8_t cc = e.bytes[1];
            uint8_t val = e.bytes[2];
            if (cc == 0x00) {
                if (val == 121 || val == 120) {
                    has_gm2_banks = true;
                } else if (val >= 1 && val <= 63) {
                    has_gs_banks = true;
                }
            }
        }
    }

    if (has_xg) return "XG";
    if (has_gs) return "GS";
    if (has_gm2) return "GM2";
    if (has_gs_banks) return "GS";
    if (has_gm2_banks) return "GM2";
    return "GM";
}

void normalize_xg_gs_banks(std::vector<event>& evs) {
    bool is_xg = false;
    for (const auto& e : evs) {
        if (e.bytes.size() >= 4 && e.bytes[0] == 0xF0 && e.bytes[1] == 0x43 && e.bytes[3] == 0x4C) {
            is_xg = true;
            break;
        }
    }

    std::array<uint8_t, 16> last_msb{};
    for (auto& e : evs) {
        if (e.bytes.size() < 3) continue;
        uint8_t st = e.bytes[0];
        if ((st & 0xF0) != 0xB0) continue;
        uint8_t ch = st & 0x0F;
        uint8_t cc = e.bytes[1];
        uint8_t val = e.bytes[2];

        if (cc == 0x00) {
            last_msb[ch] = val;
            if (ch == 9) {
                if (val != 127 && val != 126) {
                    e.bytes[2] = 127;
                }
            } else if (!is_xg && val >= 1 && val <= 63) {
                // GS variation bank MSB -> standard XG/GM bank 0 so voices don't drop out
                e.bytes[2] = 0;
            }
        } else if (cc == 0x20) {
            if (ch == 9) {
                e.bytes[2] = 0;
            } else if (!is_xg && last_msb[ch] >= 1 && last_msb[ch] <= 63) {
                e.bytes[2] = 0;
            }
        }
    }
}

struct raw_event {
    uint64_t tick = 0;
    size_t order = 0;
    std::vector<uint8_t> bytes;
    uint32_t tempo = 0;
};

} // namespace

bool load_file(const std::filesystem::path& path, song& out, std::string* err) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (err) *err = "failed to open file";
        return false;
    }
    f.seekg(0, std::ios::end);
    std::streamoff len = f.tellg();
    if (len < 14) {
        if (err) *err = "file too small";
        return false;
    }
    f.seekg(0, std::ios::beg);
    std::vector<uint8_t> data(size_t(len), 0);
    if (!f.read(reinterpret_cast<char*>(data.data()), len)) {
        if (err) *err = "read failed";
        return false;
    }

    size_t pos = 0;
    // Allow RIFF RMID wrapper
    if (data.size() >= 20 && std::memcmp(data.data(), "RIFF", 4) == 0 &&
        std::memcmp(data.data() + 8, "RMID", 4) == 0) {
        pos = 12;
        bool found_data = false;
        while (pos + 8 <= data.size()) {
            uint32_t csize = read_be32(data.data() + pos + 4);
            // RIFF chunk size is little-endian
            csize = uint32_t(data[pos + 4]) | (uint32_t(data[pos + 5]) << 8) |
                    (uint32_t(data[pos + 6]) << 16) | (uint32_t(data[pos + 7]) << 24);
            if (std::memcmp(data.data() + pos, "data", 4) == 0) {
                pos += 8;
                found_data = true;
                break;
            }
            pos += 8 + size_t(csize) + (csize & 1u);
        }
        if (!found_data) {
            if (err) *err = "RMID data chunk not found";
            return false;
        }
    }

    if (pos + 14 > data.size() || std::memcmp(data.data() + pos, "MThd", 4) != 0) {
        if (err) *err = "missing MThd header";
        return false;
    }
    uint32_t hdr_len = read_be32(data.data() + pos + 4);
    if (hdr_len < 6 || pos + 8 + hdr_len > data.size()) {
        if (err) *err = "invalid MThd length";
        return false;
    }
    uint16_t format = read_be16(data.data() + pos + 8);
    uint16_t num_tracks = read_be16(data.data() + pos + 10);
    uint16_t division = read_be16(data.data() + pos + 12);
    if ((division & 0x8000u) != 0 || division == 0) {
        if (err) *err = "unsupported SMPTE time division";
        return false;
    }
    (void)format;
    pos += 8 + hdr_len;

    std::vector<raw_event> raw;
    std::string title;
    size_t seq = 0;

    for (uint16_t trk = 0; trk < num_tracks && pos + 8 <= data.size(); ++trk) {
        if (std::memcmp(data.data() + pos, "MTrk", 4) != 0) {
            uint32_t skip = read_be32(data.data() + pos + 4);
            if (pos + 8 + size_t(skip) > data.size()) break;
            pos += 8 + size_t(skip);
            continue;
        }
        uint32_t trk_len = read_be32(data.data() + pos + 4);
        size_t trk_start = pos + 8;
        size_t trk_end = std::min(data.size(), trk_start + size_t(trk_len));
        pos = trk_end;

        size_t p = trk_start;
        uint64_t tick = 0;
        uint8_t running = 0;
        while (p < trk_end) {
            uint32_t delta = 0;
            if (!read_vlq(data.data(), trk_end, p, delta)) break;
            tick += delta;
            if (p >= trk_end) break;

            uint8_t status = data[p];
            if (status < 0x80) {
                if (running == 0) break;
                status = running;
            } else {
                ++p;
                if (status < 0xF0) running = status;
            }

            if (status == 0xFF) {
                if (p >= trk_end) break;
                uint8_t meta_type = data[p++];
                uint32_t mlen = 0;
                if (!read_vlq(data.data(), trk_end, p, mlen)) break;
                if (p + mlen > trk_end) break;
                if (meta_type == 0x51 && mlen == 3) {
                    uint32_t us = (uint32_t(data[p]) << 16) |
                                  (uint32_t(data[p + 1]) << 8) |
                                  uint32_t(data[p + 2]);
                    if (us > 0) {
                        raw.push_back(raw_event{tick, seq++, {}, us});
                    }
                } else if (meta_type == 0x03 && title.empty() && mlen > 0) {
                    std::string candidate = sanitize_title(
                        std::string_view(reinterpret_cast<const char*>(data.data() + p), mlen));
                    if (!candidate.empty()) {
                        title = std::move(candidate);
                    }
                }
                p += mlen;
                if (meta_type == 0x2F) break;
            } else if (status == 0xF0 || status == 0xF7) {
                uint32_t slen = 0;
                if (!read_vlq(data.data(), trk_end, p, slen)) break;
                if (p + slen > trk_end) break;
                std::vector<uint8_t> msg;
                if (status == 0xF0) {
                    msg.reserve(size_t(slen) + 1);
                    msg.push_back(0xF0);
                    msg.insert(msg.end(), data.data() + p, data.data() + p + slen);
                } else {
                    msg.assign(data.data() + p, data.data() + p + slen);
                }
                if (!msg.empty()) {
                    raw.push_back(raw_event{tick, seq++, std::move(msg), 0});
                }
                p += slen;
            } else {
                uint8_t hi = status & 0xF0;
                size_t dlen = (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
                if (p + dlen > trk_end) break;
                std::vector<uint8_t> msg;
                msg.reserve(1 + dlen);
                msg.push_back(status);
                for (size_t i = 0; i < dlen; ++i) msg.push_back(data[p + i]);
                raw.push_back(raw_event{tick, seq++, std::move(msg), 0});
                p += dlen;
            }
        }
    }

    std::stable_sort(raw.begin(), raw.end(), [](const raw_event& a, const raw_event& b) {
        if (a.tick != b.tick) return a.tick < b.tick;
        return a.order < b.order;
    });

    song result;
    result.meta.title = std::move(title);
    result.meta.ppqn = division;

    double cur_sec = 0.0;
    uint64_t last_tick = 0;
    uint32_t tempo_us = 500000; // 120 BPM default

    for (auto& r : raw) {
        if (r.tick > last_tick) {
            uint64_t dt = r.tick - last_tick;
            cur_sec += (double(dt) * double(tempo_us)) / (double(division) * 1000000.0);
            last_tick = r.tick;
        }
        if (r.tempo > 0) {
            tempo_us = r.tempo;
        } else if (!r.bytes.empty()) {
            event ev;
            ev.time_sec = cur_sec;
            ev.bytes = std::move(r.bytes);
            result.events.push_back(std::move(ev));
        }
    }

    result.meta.duration_sec = cur_sec;
    result.meta.format = detect_format(result.events);
    normalize_xg_gs_banks(result.events);

    out = std::move(result);
    return true;
}

bool probe_meta(const std::filesystem::path& path, song_meta& out, std::string* err) {
    song s;
    if (!load_file(path, s, err)) return false;
    out = std::move(s.meta);
    return true;
}

} // namespace smf
