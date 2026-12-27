#include "smf.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace smf {
namespace {

uint16_t read_be16(const uint8_t* p) {
  return uint16_t((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}

uint32_t read_be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) |
         (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8)  |
         uint32_t(p[3]);
}

bool read_vlq(const uint8_t* data, size_t size, size_t& pos, uint32_t& out) {
  out = 0;
  for (int i = 0; i < 4; ++i) {
    if (pos >= size) return false;
    uint8_t b = data[pos++];
    out = (out << 7) | uint32_t(b & 0x7Fu);
    if ((b & 0x80u) == 0) return true;
  }
  return false;
}

bool is_valid_utf8(const std::string& s) {
  size_t i = 0;
  const size_t n = s.size();
  while (i < n) {
    uint8_t c = uint8_t(s[i]);
    if (c < 0x80) {
      ++i;
    } else if ((c & 0xE0) == 0xC0) {
      if (i + 1 >= n) return false;
      uint8_t c1 = uint8_t(s[i + 1]);
      if ((c1 & 0xC0) != 0x80 || c < 0xC2) return false;
      i += 2;
    } else if ((c & 0xF0) == 0xE0) {
      if (i + 2 >= n) return false;
      uint8_t c1 = uint8_t(s[i + 1]);
      uint8_t c2 = uint8_t(s[i + 2]);
      if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80) return false;
      if (c == 0xE0 && c1 < 0xA0) return false;
      if (c == 0xED && c1 >= 0xA0) return false;
      i += 3;
    } else if ((c & 0xF8) == 0xF0) {
      if (i + 3 >= n) return false;
      uint8_t c1 = uint8_t(s[i + 1]);
      uint8_t c2 = uint8_t(s[i + 2]);
      uint8_t c3 = uint8_t(s[i + 3]);
      if ((c1 & 0xC0) != 0x80 || (c2 & 0xC0) != 0x80 || (c3 & 0xC0) != 0x80) return false;
      if (c == 0xF0 && c1 < 0x90) return false;
      if (c > 0xF4 || (c == 0xF4 && c1 >= 0x90)) return false;
      i += 4;
    } else {
      return false;
    }
  }
  return true;
}

void append_utf8_cp(std::string& out, uint32_t cp) {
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

std::string cp1251_to_utf8(const std::string& s) {
  static constexpr uint16_t kTable128[128] = {
    0x0402,0x0403,0x201A,0x0453,0x201E,0x2026,0x2020,0x2021,0x20AC,0x2030,0x0409,0x2039,0x040A,0x040C,0x040B,0x040F,
    0x0452,0x2018,0x2019,0x201C,0x201D,0x2022,0x2013,0x2014,0x0020,0x2122,0x0459,0x203A,0x045A,0x045C,0x045B,0x045F,
    0x00A0,0x040E,0x045E,0x0408,0x00A4,0x0490,0x00A6,0x00A7,0x0401,0x00A9,0x0404,0x00AB,0x00AC,0x00AD,0x00AE,0x0407,
    0x00B0,0x00B1,0x0406,0x0456,0x0491,0x00B5,0x00B6,0x00B7,0x0451,0x2116,0x0454,0x00BB,0x0458,0x0405,0x0455,0x0457,
    0x0410,0x0411,0x0412,0x0413,0x0414,0x0415,0x0416,0x0417,0x0418,0x0419,0x041A,0x041B,0x041C,0x041D,0x041E,0x041F,
    0x0420,0x0421,0x0422,0x0423,0x0424,0x0425,0x0426,0x0427,0x0428,0x0429,0x042A,0x042B,0x042C,0x042D,0x042E,0x042F,
    0x0430,0x0431,0x0432,0x0433,0x0434,0x0435,0x0436,0x0437,0x0438,0x0439,0x043A,0x043B,0x043C,0x043D,0x043E,0x043F,
    0x0440,0x0441,0x0442,0x0443,0x0444,0x0445,0x0446,0x0447,0x0448,0x0449,0x044A,0x044B,0x044C,0x044D,0x044E,0x044F
  };
  std::string out;
  out.reserve(s.size() * 2);
  for (unsigned char ch : s) {
    if (ch < 0x80) {
      out.push_back(char(ch));
    } else {
      append_utf8_cp(out, kTable128[ch - 0x80]);
    }
  }
  return out;
}

std::string sanitize_title(const std::string& raw) {
  std::string s = is_valid_utf8(raw) ? raw : cp1251_to_utf8(raw);
  std::string cleaned;
  cleaned.reserve(s.size());
  for (unsigned char c : s) {
    if (c < 0x20 || c == 0x7F) {
      if (c == 0x09) cleaned.push_back(' ');
      continue;
    }
    cleaned.push_back(char(c));
  }
  size_t b = 0;
  while (b < cleaned.size() && cleaned[b] == ' ') ++b;
  size_t e = cleaned.size();
  while (e > b && cleaned[e - 1] == ' ') --e;
  cleaned = cleaned.substr(b, e - b);
  if (cleaned.empty()) return {};

  int readable = 0;
  int total = 0;
  for (size_t i = 0; i < cleaned.size(); ) {
    unsigned char c = static_cast<unsigned char>(cleaned[i]);
    if (c < 0x80) {
      ++total;
      if (std::isalnum(c) || c == ' ' || c == '-' || c == '_' || c == '.' ||
          c == '(' || c == ')' || c == '[' || c == ']' || c == '&' || c == '\'' || c == ',') {
        ++readable;
      }
      ++i;
    } else if ((c & 0xE0) == 0xC0 && i + 1 < cleaned.size()) {
      uint32_t cp = ((uint32_t(c) & 0x1Fu) << 6) | (uint32_t(static_cast<unsigned char>(cleaned[i + 1])) & 0x3Fu);
      ++total;
      if ((cp >= 0x0400 && cp <= 0x04FF) || (cp >= 0x00C0 && cp <= 0x024F)) {
        ++readable;
      }
      i += 2;
    } else if ((c & 0xF0) == 0xE0 && i + 2 < cleaned.size()) {
      ++total;
      i += 3;
    } else if ((c & 0xF8) == 0xF0 && i + 3 < cleaned.size()) {
      ++total;
      i += 4;
    } else {
      ++total;
      ++i;
    }
  }
  if (total > 0 && readable * 2 < total) return {};
  return cleaned;
}

std::string detect_format(const std::vector<event>& evs) {
  bool has_xg = false;
  bool has_gs = false;
  bool has_gm2 = false;

  for (const auto& e : evs) {
    if (e.kind == event::kind_t::sysex && e.data.size() >= 5) {
      const auto& d = e.data;
      // XG System On: F0 43 1n 4C 00 00 7E 00 F7
      if (d.size() >= 8 && d[0] == 0xF0 && d[1] == 0x43 && (d[2] & 0xF0) == 0x10 &&
          d[3] == 0x4C && d[4] == 0x00 && d[5] == 0x00 && d[6] == 0x7E) {
        has_xg = true;
      }
      // Roland GS Reset / DT1 model 0x42: F0 41 1n 42 12 ...
      if (d.size() >= 6 && d[0] == 0xF0 && d[1] == 0x41 && d[3] == 0x42 && d[4] == 0x12) {
        has_gs = true;
      }
      // Universal Non-RealTime GM / GM2 System On: F0 7E 7F 09 01/03 F7
      if (d.size() >= 5 && d[0] == 0xF0 && d[1] == 0x7E && d[3] == 0x09) {
        if (d[4] == 0x03) has_gm2 = true;
      }
    } else if (e.kind == event::kind_t::midi && e.data.size() >= 3) {
      uint8_t st = e.data[0] & 0xF0u;
      uint8_t ch = e.data[0] & 0x0Fu;
      if (st == 0xB0u && e.data[1] == 0x00u) {
        uint8_t msb = e.data[2];
        if (ch != 9 && msb >= 1 && msb <= 63) {
          has_gs = true;
        }
        if ((ch != 9 && msb == 121) || (ch == 9 && msb == 120)) {
          has_gm2 = true;
        }
      }
    }
  }

  if (has_xg) return "XG";
  if (has_gs) return "GS";
  if (has_gm2) return "GM2";
  return "GM";
}

void normalize_xg_gs_banks(std::vector<event>& evs) {
  bool has_xg_on = false;
  for (const auto& e : evs) {
    if (e.kind == event::kind_t::sysex && e.data.size() >= 8) {
      const auto& d = e.data;
      if (d[0] == 0xF0 && d[1] == 0x43 && (d[2] & 0xF0) == 0x10 &&
          d[3] == 0x4C && d[4] == 0x00 && d[5] == 0x00 && d[6] == 0x7E) {
        has_xg_on = true;
        break;
      }
    }
  }

  for (auto& e : evs) {
    if (e.kind != event::kind_t::midi || e.data.size() < 3) continue;
    uint8_t st = e.data[0] & 0xF0u;
    uint8_t ch = e.data[0] & 0x0Fu;
    if (st == 0xB0u) {
      uint8_t cc = e.data[1];
      uint8_t val = e.data[2];
      if (ch == 9) {
        // Ensure Channel 10 stays in valid XG drum bank MSB (127)
        if (cc == 0x00u && val != 127 && val != 126 && val != 120) {
          e.data[2] = 127;
        }
      } else if (!has_xg_on) {
        // Normalize GS variation banks (CC#0 = 1..63) to standard bank 0 so voices don't drop out
        if (cc == 0x00u && val >= 1 && val <= 63) {
          e.data[2] = 0;
        }
      }
    }
  }
}

struct raw_event {
  uint64_t tick = 0;
  uint32_t order = 0;
  event ev;
};

bool parse_smf_bytes(const std::vector<uint8_t>& buf,
                     uint16_t& out_format,
                     uint16_t& out_division,
                     std::vector<raw_event>& out_events,
                     std::string& out_title,
                     std::string& err) {
  if (buf.size() < 14) {
    err = "SMF file too small";
    return false;
  }
  if (std::memcmp(buf.data(), "MThd", 4) != 0) {
    err = "Missing MThd header";
    return false;
  }
  uint32_t hdr_len = read_be32(buf.data() + 4);
  if (hdr_len < 6 || 8 + size_t(hdr_len) > buf.size()) {
    err = "Invalid MThd length";
    return false;
  }
  out_format = read_be16(buf.data() + 8);
  uint16_t ntrks = read_be16(buf.data() + 10);
  out_division = read_be16(buf.data() + 12);
  if (out_division == 0 || (out_division & 0x8000u) != 0) {
    err = "SMPTE time division is not supported";
    return false;
  }

  size_t pos = 8 + size_t(hdr_len);
  uint32_t seq_order = 0;
  std::string first_track_name;

  for (uint16_t t = 0; t < ntrks; ++t) {
    if (pos + 8 > buf.size()) break;
    if (std::memcmp(buf.data() + pos, "MTrk", 4) != 0) {
      err = "Expected MTrk chunk";
      return false;
    }
    uint32_t trk_len = read_be32(buf.data() + pos + 4);
    pos += 8;
    if (pos + size_t(trk_len) > buf.size()) {
      trk_len = uint32_t(buf.size() - pos);
    }
    const size_t trk_end = pos + size_t(trk_len);

    uint64_t tick = 0;
    uint8_t running_status = 0;

    while (pos < trk_end) {
      uint32_t delta = 0;
      if (!read_vlq(buf.data(), trk_end, pos, delta)) break;
      tick += uint64_t(delta);
      if (pos >= trk_end) break;

      uint8_t b = buf[pos];
      if (b == 0xFFu) {
        ++pos;
        if (pos >= trk_end) break;
        uint8_t meta_type = buf[pos++];
        uint32_t mlen = 0;
        if (!read_vlq(buf.data(), trk_end, pos, mlen)) break;
        if (pos + size_t(mlen) > trk_end) break;

        if (meta_type == 0x51u && mlen == 3) {
          uint32_t us = (uint32_t(buf[pos]) << 16) |
                        (uint32_t(buf[pos + 1]) << 8) |
                        uint32_t(buf[pos + 2]);
          raw_event re;
          re.tick = tick;
          re.order = seq_order++;
          re.ev.kind = event::kind_t::tempo;
          re.ev.tempo_us = us ? us : 500000u;
          out_events.push_back(std::move(re));
        } else if (meta_type == 0x03u && mlen > 0 && first_track_name.empty()) {
          std::string raw(reinterpret_cast<const char*>(buf.data() + pos), size_t(mlen));
          std::string clean = sanitize_title(raw);
          if (!clean.empty()) first_track_name = std::move(clean);
        } else if (meta_type == 0x2Fu) {
          pos += size_t(mlen);
          break;
        }
        pos += size_t(mlen);
      } else if (b == 0xF0u || b == 0xF7u) {
        uint8_t lead = buf[pos++];
        uint32_t slen = 0;
        if (!read_vlq(buf.data(), trk_end, pos, slen)) break;
        if (pos + size_t(slen) > trk_end) break;

        raw_event re;
        re.tick = tick;
        re.order = seq_order++;
        re.ev.kind = event::kind_t::sysex;
        if (lead == 0xF0u) re.ev.data.push_back(0xF0u);
        re.ev.data.insert(re.ev.data.end(), buf.begin() + ptrdiff_t(pos), buf.begin() + ptrdiff_t(pos + slen));
        out_events.push_back(std::move(re));
        pos += size_t(slen);
      } else {
        uint8_t status = 0;
        if (b & 0x80u) {
          status = buf[pos++];
          if (status < 0xF0u) running_status = status;
        } else {
          if (running_status == 0) {
            ++pos;
            continue;
          }
          status = running_status;
        }

        uint8_t hi = status & 0xF0u;
        int data_bytes = 0;
        if (hi == 0xC0u || hi == 0xD0u) data_bytes = 1;
        else if (hi >= 0x80u && hi <= 0xE0u) data_bytes = 2;
        else continue;

        if (pos + size_t(data_bytes) > trk_end) break;
        raw_event re;
        re.tick = tick;
        re.order = seq_order++;
        re.ev.kind = event::kind_t::midi;
        re.ev.data.push_back(status);
        for (int i = 0; i < data_bytes; ++i) {
          re.ev.data.push_back(buf[pos++]);
        }
        out_events.push_back(std::move(re));
      }
    }
    pos = trk_end;
  }

  std::stable_sort(out_events.begin(), out_events.end(),
                   [](const raw_event& a, const raw_event& b) {
                     if (a.tick != b.tick) return a.tick < b.tick;
                     return a.order < b.order;
                   });

  out_title = std::move(first_track_name);
  return true;
}

void assign_times(uint16_t division, std::vector<raw_event>& raws, std::vector<event>& out_evs, double& out_duration) {
  out_evs.clear();
  out_evs.reserve(raws.size());

  uint64_t prev_tick = 0;
  double cur_sec = 0.0;
  uint32_t tempo_us = 500000u;

  for (auto& r : raws) {
    uint64_t dt = r.tick - prev_tick;
    if (dt > 0) {
      cur_sec += (double(dt) * double(tempo_us)) / (double(division) * 1000000.0);
      prev_tick = r.tick;
    }
    r.ev.time_sec = cur_sec;
    if (r.ev.kind == event::kind_t::tempo) {
      tempo_us = r.ev.tempo_us ? r.ev.tempo_us : 500000u;
    }
    out_evs.push_back(std::move(r.ev));
  }
  out_duration = cur_sec;
}

bool read_file_bytes(const std::filesystem::path& path, std::vector<uint8_t>& out, std::string& err) {
  std::ifstream ifs(path, std::ios::binary);
  if (!ifs) {
    err = "Cannot open file";
    return false;
  }
  ifs.seekg(0, std::ios::end);
  std::streamoff sz = ifs.tellg();
  if (sz <= 0) {
    err = "Empty file";
    return false;
  }
  ifs.seekg(0, std::ios::beg);
  out.resize(size_t(sz));
  ifs.read(reinterpret_cast<char*>(out.data()), sz);
  if (!ifs) {
    err = "Failed to read file";
    return false;
  }
  return true;
}

}  // namespace

bool load_file(const std::filesystem::path& path, song& out, std::string& err) {
  std::vector<uint8_t> buf;
  if (!read_file_bytes(path, buf, err)) return false;

  uint16_t fmt = 0;
  uint16_t div = 480;
  std::vector<raw_event> raws;
  std::string title;
  if (!parse_smf_bytes(buf, fmt, div, raws, title, err)) return false;

  out = song{};
  out.format = fmt;
  out.division = div;
  out.title = std::move(title);
  assign_times(div, raws, out.events, out.duration_sec);
  out.std_format = detect_format(out.events);
  normalize_xg_gs_banks(out.events);
  return true;
}

bool probe_meta(const std::filesystem::path& path, song_meta& out, std::string& err) {
  std::vector<uint8_t> buf;
  if (!read_file_bytes(path, buf, err)) return false;

  uint16_t fmt = 0;
  uint16_t div = 480;
  std::vector<raw_event> raws;
  std::string title;
  if (!parse_smf_bytes(buf, fmt, div, raws, title, err)) return false;

  std::vector<event> evs;
  double dur = 0.0;
  assign_times(div, raws, evs, dur);

  out = song_meta{};
  out.title = std::move(title);
  out.duration_sec = dur;
  out.format = detect_format(evs);
  return true;
}

}  // namespace smf
