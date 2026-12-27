#include "smf.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <unordered_map>

namespace smf {
namespace {

bool is_valid_utf8(const std::string& s) {
    size_t i = 0;
    const size_t n = s.size();
    while (i < n) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            i++;
        } else if ((c & 0xE0) == 0xC0) {
            if (i + 1 >= n) return false;
            unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
            if ((c1 & 0xC0) != 0x80 || c < 0xC2) return false;
            i += 2;
        } else if ((c & 0xF0) == 0xE0) {
            if (i + 2 >= n) return false;
            unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
            unsigned char c2 = static_cast<unsigned char>(s[i + 2]);
            if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80) return false;
            if (c == 0xE0 && c1 < 0xA0) return false;
            if (c == 0xED && c1 >= 0xA0) return false;
            i += 3;
        } else if ((c & 0xF8) == 0xF0) {
            if (i + 3 >= n) return false;
            unsigned char c1 = static_cast<unsigned char>(s[i + 1]);
            unsigned char c2 = static_cast<unsigned char>(s[i + 2]);
            unsigned char c3 = static_cast<unsigned char>(s[i + 3]);
            if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80 || (c3 & 0xC0) != 0x80) return false;
            if (c == 0xF0 && c1 < 0x90) return false;
            if (c == 0xF4 && c1 > 0x8F) return false;
            i += 4;
        } else {
            return false;
        }
    }
    return true;
}

void append_utf8(std::string& out, uint32_t cp) {
    if (cp < 0x80) {
        out.push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

std::string cp1251_to_utf8(const std::string& s) {
    static const uint16_t table[128] = {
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
            out.push_back(static_cast<char>(c));
        } else {
            append_utf8(out, table[c - 0x80]);
        }
    }
    return out;
}

std::string sanitize_title(const std::string& raw) {
    std::string trimmed;
    for (unsigned char c : raw) {
        if (c == 0) break;
        if (c < 0x20 && c != '\t') continue;
        trimmed.push_back(static_cast<char>(c));
    }
    while (!trimmed.empty() && (trimmed.front() == ' ' || trimmed.front() == '\t')) trimmed.erase(trimmed.begin());
    while (!trimmed.empty() && (trimmed.back() == ' ' || trimmed.back() == '\t')) trimmed.pop_back();
    if (trimmed.empty()) return "";

    bool has_high = false;
    for (unsigned char c : trimmed) {
        if (c >= 0x80) {
            has_high = true;
            break;
        }
    }

    std::string utf8 = (!has_high || is_valid_utf8(trimmed)) ? trimmed : cp1251_to_utf8(trimmed);
    if (!is_valid_utf8(utf8)) return "";

    size_t good_chars = 0;
    size_t total_chars = 0;
    for (size_t i = 0; i < utf8.size();) {
        unsigned char c = static_cast<unsigned char>(utf8[i]);
        uint32_t cp = 0;
        size_t len = 1;
        if (c < 0x80) {
            cp = c;
            len = 1;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < utf8.size()) {
            cp = ((c & 0x1F) << 6) | (static_cast<unsigned char>(utf8[i + 1]) & 0x3F);
            len = 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < utf8.size()) {
            cp = ((c & 0x0F) << 12) |
                 ((static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(utf8[i + 2]) & 0x3F);
            len = 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < utf8.size()) {
            cp = ((c & 0x07) << 18) |
                 ((static_cast<unsigned char>(utf8[i + 1]) & 0x3F) << 12) |
                 ((static_cast<unsigned char>(utf8[i + 2]) & 0x3F) << 6) |
                 (static_cast<unsigned char>(utf8[i + 3]) & 0x3F);
            len = 4;
        }
        i += len;
        total_chars++;
        if (cp == 0xFFFD) return "";
        if ((cp >= 0x20 && cp <= 0x7E) ||
            (cp >= 0x0400 && cp <= 0x04FF) ||
            (cp >= 0x3040 && cp <= 0x30FF) ||
            (cp >= 0x4E00 && cp <= 0x9FFF) ||
            (cp >= 0x00A0 && cp <= 0x024F)) {
            good_chars++;
        }
    }
    if (total_chars == 0 || good_chars * 2 < total_chars) return "";
    return utf8;
}

uint32_t read_be32(const uint8_t* p) {
    return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

uint16_t read_be16(const uint8_t* p) {
    return (uint16_t(p[0]) << 8) | uint16_t(p[1]);
}

uint32_t read_vlq(const uint8_t* p, size_t end, size_t& pos) {
    uint32_t v = 0;
    for (int i = 0; i < 4 && pos < end; i++) {
        uint8_t b = p[pos++];
        v = (v << 7) | (b & 0x7F);
        if ((b & 0x80) == 0) break;
    }
    return v;
}

std::string detect_format(const std::vector<midi_event>& evs) {
    bool has_xg = false;
    bool has_gs = false;
    bool has_gm2 = false;
    for (const auto& e : evs) {
        if (e.bytes.empty()) continue;
        if (e.bytes[0] == 0xF0) {
            // XG System On: F0 43 1n 4C 00 00 7E 00 F7
            if (e.bytes.size() >= 8 && e.bytes[1] == 0x43 && (e.bytes[2] & 0xF0) == 0x10 &&
                e.bytes[3] == 0x4C && e.bytes[4] == 0x00 && e.bytes[5] == 0x00 && e.bytes[6] == 0x7E) {
                has_xg = true;
            }
            // Roland GS Reset: F0 41 1n 42 12 40 00 7F 00 41 F7
            if (e.bytes.size() >= 9 && e.bytes[1] == 0x41 && (e.bytes[2] & 0xF0) == 0x10 &&
                e.bytes[3] == 0x42 && e.bytes[4] == 0x12 && e.bytes[5] == 0x40 && e.bytes[6] == 0x00 && e.bytes[7] == 0x7F) {
                has_gs = true;
            }
            // GM2 System On: F0 7E 7F 09 03 F7
            if (e.bytes.size() >= 6 && e.bytes[1] == 0x7E && e.bytes[2] == 0x7F &&
                e.bytes[3] == 0x09 && e.bytes[4] == 0x03) {
                has_gm2 = true;
            }
        } else if ((e.bytes[0] & 0xF0) == 0xB0 && e.bytes.size() >= 3 && e.bytes[1] == 0x00) {
            uint8_t ch = e.bytes[0] & 0x0F;
            uint8_t msb = e.bytes[2];
            if (msb == 121 || (ch == 9 && msb == 120)) {
                has_gm2 = true;
            } else if (msb >= 1 && msb <= 63) {
                has_gs = true;
            }
        }
    }
    if (has_xg) return "XG";
    if (has_gs) return "GS";
    if (has_gm2) return "GM2";
    return "GM";
}

void normalize_xg_gs_banks(std::vector<midi_event>& evs) {
    bool is_xg = false;
    bool is_gm2 = false;
    for (const auto& e : evs) {
        if (e.bytes.size() >= 8 && e.bytes[0] == 0xF0 && e.bytes[1] == 0x43 &&
            (e.bytes[2] & 0xF0) == 0x10 && e.bytes[3] == 0x4C &&
            e.bytes[4] == 0x00 && e.bytes[5] == 0x00 && e.bytes[6] == 0x7E) {
            is_xg = true;
            break;
        }
        if (e.bytes.size() >= 6 && e.bytes[0] == 0xF0 && e.bytes[1] == 0x7E &&
            e.bytes[2] == 0x7F && e.bytes[3] == 0x09 && e.bytes[4] == 0x03) {
            is_gm2 = true;
        }
    }
    if (is_xg || is_gm2) return;

    std::array<uint8_t, 16> last_msb{};
    for (auto& e : evs) {
        if (e.bytes.size() < 3) continue;
        uint8_t status = e.bytes[0];
        if ((status & 0xF0) != 0xB0) continue;
        uint8_t ch = status & 0x0F;
        uint8_t cc = e.bytes[1];
        uint8_t val = e.bytes[2];
        if (cc == 0) {
            last_msb[ch] = val;
            if (ch == 9) {
                if (val != 127 && val != 126 && val != 120) {
                    e.bytes[2] = 127;
                }
            } else if (val >= 1 && val <= 63) {
                // GS variation bank MSB -> MU2000 XG bank 0 + LSB = variation
                e.bytes[2] = 0;
            }
        } else if (cc == 32) {
            if (ch == 9) {
                e.bytes[2] = 0;
            } else if (last_msb[ch] >= 1 && last_msb[ch] <= 63 && val == 0) {
                e.bytes[2] = last_msb[ch];
            }
        }
    }
}

}  // namespace

song_data load(const std::string& path) {
    song_data out;
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) {
        out.error = "Cannot open file";
        return out;
    }
    std::vector<uint8_t> buf((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
    if (buf.size() < 14 || std::memcmp(buf.data(), "MThd", 4) != 0) {
        out.error = "Invalid MIDI header";
        return out;
    }

    uint32_t hdr_len = read_be32(buf.data() + 4);
    if (hdr_len < 6 || 8 + hdr_len > buf.size()) {
        out.error = "Truncated MIDI header";
        return out;
    }

    uint16_t format = read_be16(buf.data() + 8);
    uint16_t num_tracks = read_be16(buf.data() + 10);
    uint16_t division = read_be16(buf.data() + 12);
    if (division & 0x8000) {
        out.error = "SMPTE timecode division not supported";
        return out;
    }
    out.tpqn = division > 0 ? division : 480;
    (void)format;
    (void)num_tracks;

    size_t pos = 8 + hdr_len;
    uint32_t seq = 0;

    while (pos + 8 <= buf.size()) {
        if (std::memcmp(buf.data() + pos, "MTrk", 4) != 0) {
            uint32_t skip = read_be32(buf.data() + pos + 4);
            pos += 8 + size_t(skip);
            continue;
        }
        uint32_t trk_len = read_be32(buf.data() + pos + 4);
        pos += 8;
        size_t trk_end = std::min(buf.size(), pos + size_t(trk_len));

        uint64_t tick = 0;
        uint8_t running_status = 0;

        while (pos < trk_end) {
            uint32_t delta = read_vlq(buf.data(), trk_end, pos);
            tick += delta;
            if (pos >= trk_end) break;

            uint8_t b = buf[pos];
            if (b == 0xFF) {
                pos++;
                if (pos >= trk_end) break;
                uint8_t meta_type = buf[pos++];
                uint32_t len = read_vlq(buf.data(), trk_end, pos);
                if (pos + len > trk_end) break;

                if (meta_type == 0x51 && len == 3) {
                    uint32_t us = (uint32_t(buf[pos]) << 16) | (uint32_t(buf[pos + 1]) << 8) | uint32_t(buf[pos + 2]);
                    if (us > 0) {
                        out.tempos.push_back({tick, us});
                    }
                } else if (meta_type == 0x58 && len >= 2) {
                    uint8_t num = buf[pos];
                    uint8_t den = uint8_t(1u << buf[pos + 1]);
                    if (num > 0 && den > 0) {
                        out.time_sigs.push_back({tick, num, den});
                    }
                } else if (meta_type == 0x03 && len > 0) {
                    std::string raw(reinterpret_cast<const char*>(buf.data() + pos), len);
                    std::string clean = sanitize_title(raw);
                    if (!clean.empty()) {
                        out.track_names.push_back(clean);
                        if (out.title.empty()) {
                            out.title = clean;
                        }
                    }
                }
                pos += len;
                if (meta_type == 0x2F) break;
            } else if (b == 0xF0 || b == 0xF7) {
                pos++;
                uint32_t len = read_vlq(buf.data(), trk_end, pos);
                if (pos + len > trk_end) break;
                midi_event ev;
                ev.tick = tick;
                ev.seq = seq++;
                ev.bytes.reserve(len + 1);
                ev.bytes.push_back(0xF0);
                ev.bytes.insert(ev.bytes.end(), buf.begin() + pos, buf.begin() + pos + len);
                if (ev.bytes.back() != 0xF7) {
                    ev.bytes.push_back(0xF7);
                }
                out.events.push_back(std::move(ev));
                pos += len;
            } else {
                uint8_t status = 0;
                if (b & 0x80) {
                    status = b;
                    running_status = status;
                    pos++;
                } else {
                    status = running_status;
                }
                if ((status & 0x80) == 0) break;

                uint8_t hi = status & 0xF0;
                int data_bytes = (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
                if (pos + size_t(data_bytes) > trk_end) break;

                midi_event ev;
                ev.tick = tick;
                ev.seq = seq++;
                ev.bytes.push_back(status);
                for (int i = 0; i < data_bytes; i++) {
                    ev.bytes.push_back(buf[pos++]);
                }
                out.events.push_back(std::move(ev));
            }
        }
        pos = trk_end;
    }

    std::stable_sort(out.events.begin(), out.events.end(), [](const midi_event& a, const midi_event& b) {
        if (a.tick != b.tick) return a.tick < b.tick;
        return a.seq < b.seq;
    });

    out.format = detect_format(out.events);
    normalize_xg_gs_banks(out.events);

    if (out.tempos.empty()) {
        out.tempos.push_back({0, 500000});
    } else {
        std::stable_sort(out.tempos.begin(), out.tempos.end(), [](const tempo_point& a, const tempo_point& b) {
            return a.tick < b.tick;
        });
        if (out.tempos.front().tick > 0) {
            out.tempos.insert(out.tempos.begin(), {0, 500000});
        }
    }

    if (out.time_sigs.empty()) {
        out.time_sigs.push_back({0, 4, 4});
    } else {
        std::stable_sort(out.time_sigs.begin(), out.time_sigs.end(), [](const time_sig_point& a, const time_sig_point& b) {
            return a.tick < b.tick;
        });
        if (out.time_sigs.front().tick > 0) {
            out.time_sigs.insert(out.time_sigs.begin(), {0, 4, 4});
        }
    }

    uint64_t max_tick = 0;
    for (const auto& e : out.events) {
        if (e.tick > max_tick) max_tick = e.tick;
    }
    out.total_ticks = max_tick;

    double sec = 0.0;
    for (size_t i = 0; i < out.tempos.size(); i++) {
        uint64_t t0 = out.tempos[i].tick;
        uint64_t t1 = (i + 1 < out.tempos.size()) ? std::min(max_tick, out.tempos[i + 1].tick) : max_tick;
        if (t1 > t0) {
            double dt = double(t1 - t0) / double(out.tpqn);
            sec += dt * (double(out.tempos[i].us_per_quarter) / 1000000.0);
        }
    }
    out.total_seconds = sec;
    out.ok = true;
    return out;
}

song_meta probe(const std::string& path) {
    song_meta meta;
    song_data d = load(path);
    meta.ok = d.ok;
    meta.title = d.title;
    meta.format = d.format.empty() ? "GM" : d.format;
    meta.total_seconds = d.total_seconds;
    meta.error = d.error;
    return meta;
}

}  // namespace smf
