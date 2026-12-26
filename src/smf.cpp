#include "smf.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace smf {

namespace {

uint32_t read_be32(const uint8_t* p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) |
         (uint32_t(p[2]) << 8) | uint32_t(p[3]);
}

uint16_t read_be16(const uint8_t* p) {
  return uint16_t((uint16_t(p[0]) << 8) | uint16_t(p[1]));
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

bool is_valid_utf8(const std::string& s) {
  size_t i = 0;
  const size_t n = s.size();
  while (i < n) {
    unsigned char c = static_cast<unsigned char>(s[i]);
    if (c < 0x80) {
      ++i;
      continue;
    }
    size_t len = 0;
    uint32_t cp = 0;
    if ((c & 0xE0) == 0xC0) {
      len = 2;
      cp = c & 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
      len = 3;
      cp = c & 0x0F;
    } else if ((c & 0xF8) == 0xF0) {
      len = 4;
      cp = c & 0x07;
    } else {
      return false;
    }
    if (i + len > n) return false;
    for (size_t j = 1; j < len; ++j) {
      unsigned char cc = static_cast<unsigned char>(s[i + j]);
      if ((cc & 0xC0) != 0x80) return false;
      cp = (cp << 6) | (cc & 0x3F);
    }
    if ((len == 2 && cp < 0x80) ||
        (len == 3 && cp < 0x800) ||
        (len == 4 && cp < 0x10000) ||
        (cp >= 0xD800 && cp <= 0xDFFF) ||
        cp > 0x10FFFF) {
      return false;
    }
    i += len;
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
  std::string cleaned;
  cleaned.reserve(raw.size());
  for (unsigned char c : raw) {
    if (c == 0) break;
    if (c == '' || c == '
' || c == '	') {
      cleaned.push_back(' ');
    } else if (c >= 0x20 || c >= 0x80) {
      cleaned.push_back(static_cast<char>(c));
    }
  }
  while (!cleaned.empty() && std::isspace(static_cast<unsigned char>(cleaned.front()))) {
    cleaned.erase(cleaned.begin());
  }
  while (!cleaned.empty() && std::isspace(static_cast<unsigned char>(cleaned.back()))) {
    cleaned.pop_back();
  }
  if (cleaned.empty()) return {};

  std::string utf8 = is_valid_utf8(cleaned) ? cleaned : cp1251_to_utf8(cleaned);

  size_t readable = 0;
  size_t total_chars = 0;
  for (size_t i = 0; i < utf8.size();) {
    unsigned char c = static_cast<unsigned char>(utf8[i]);
    uint32_t cp = 0;
    size_t len = 1;
    if (c < 0x80) {
      cp = c;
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
    ++total_chars;
    bool is_ascii_print = (cp >= 0x20 && cp <= 0x7E);
    bool is_cyrillic = (cp >= 0x0400 && cp <= 0x04FF);
    bool is_cjk = (cp >= 0x3000 && cp <= 0x9FFF) || (cp >= 0xFF00 && cp <= 0xFFEF);
    if (is_ascii_print || is_cyrillic || is_cjk) {
      ++readable;
    }
  }
  if (total_chars == 0 || readable * 2 < total_chars) {
    return {};
  }
  return utf8;
}

std::string detect_format(const std::vector<event>& events) {
  bool has_xg = false;
  bool has_gs = false;
  bool has_gm2 = false;
  bool has_gs_bank = false;
  bool has_gm2_bank = false;

  for (const auto& ev : events) {
    if (ev.data.empty()) continue;
    uint8_t status = ev.data[0];
    if (status == 0xF0) {
      // Check SysEx headers (with or without trailing F7 in payload)
      if (ev.data.size() >= 6 &&
          ev.data[1] == 0x7E && ev.data[2] == 0x7F && ev.data[3] == 0x09) {
        if (ev.data[4] == 0x03) {
          has_gm2 = true;
        }
      } else if (ev.data.size() >= 5 && ev.data[1] == 0x41) {
        // Roland GS SysEx: F0 41 <dev> 42 12 ...
        for (size_t i = 3; i + 1 < ev.data.size(); ++i) {
          if (ev.data[i] == 0x42 && ev.data[i + 1] == 0x12) {
            has_gs = true;
            break;
          }
        }
      } else if (ev.data.size() >= 5 && ev.data[1] == 0x43) {
        // Yamaha XG SysEx: F0 43 <dev> 4C ...
        for (size_t i = 3; i < ev.data.size(); ++i) {
          if (ev.data[i] == 0x4C) {
            has_xg = true;
            break;
          }
        }
      }
    } else if ((status & 0xF0) == 0xB0 && ev.data.size() >= 3) {
      uint8_t ch = status & 0x0F;
      uint8_t cc = ev.data[1];
      uint8_t val = ev.data[2];
      if (cc == 0) {
        if (val == 121 || (ch == 9 && val == 120)) {
          has_gm2_bank = true;
        } else if (ch != 9 && val >= 1 && val <= 63) {
          has_gs_bank = true;
        }
      }
    }
  }

  if (has_xg) return "XG";
  if (has_gs || has_gs_bank) return "GS";
  if (has_gm2 || has_gm2_bank) return "GM2";
  return "GM";
}

void normalize_xg_gs_banks(std::vector<event>& events) {
  bool is_xg = false;
  for (const auto& ev : events) {
    if (ev.data.size() >= 5 && ev.data[0] == 0xF0 && ev.data[1] == 0x43) {
      for (size_t i = 3; i < ev.data.size(); ++i) {
        if (ev.data[i] == 0x4C) {
          is_xg = true;
          break;
        }
      }
    }
    if (is_xg) break;
  }

  std::array<uint8_t, 16> bank_msb{};
  std::array<uint8_t, 16> bank_lsb{};
  bank_msb.fill(0);
  bank_lsb.fill(0);
  bank_msb[9] = 127;

  for (auto& ev : events) {
    if (ev.data.size() < 2) continue;
    uint8_t status = ev.data[0];
    uint8_t type = status & 0xF0;
    uint8_t ch = status & 0x0F;

    if (type == 0xB0 && ev.data.size() >= 3) {
      uint8_t cc = ev.data[1];
      uint8_t val = ev.data[2];
      if (cc == 0) {
        if (ch == 9) {
          if (!is_xg && val != 127 && val != 126) {
            ev.data[2] = 127;
          }
          bank_msb[ch] = ev.data[2];
        } else {
          if (!is_xg && val >= 1 && val <= 63) {
            // Map GS variation bank MSB to XG-compatible normal bank MSB 0
            ev.data[2] = 0;
          }
          bank_msb[ch] = ev.data[2];
        }
      } else if (cc == 32) {
        if (ch == 9 && !is_xg) {
          ev.data[2] = 0;
        }
        bank_lsb[ch] = ev.data[2];
      }
    } else if (type == 0xC0) {
      if (ch == 9 && !is_xg && bank_msb[9] != 127 && bank_msb[9] != 126) {
        bank_msb[9] = 127;
      }
    }
  }
}

}  // namespace

song load_file(const std::string& path) {
  song out;
  out.meta.path = path;
  out.meta.format = "GM";

  std::ifstream ifs(path, std::ios::binary);
  if (!ifs) {
    out.err = "Failed to open MIDI file";
    return out;
  }

  std::vector<uint8_t> buf((std::istreambuf_iterator<char>(ifs)),
                           std::istreambuf_iterator<char>());
  if (buf.size() < 14 || std::memcmp(buf.data(), "MThd", 4) != 0) {
    out.err = "Invalid SMF header";
    return out;
  }

  uint32_t hdr_len = read_be32(buf.data() + 4);
  if (hdr_len < 6 || 8 + hdr_len > buf.size()) {
    out.err = "Truncated SMF header";
    return out;
  }

  uint16_t format = read_be16(buf.data() + 8);
  uint16_t ntrks = read_be16(buf.data() + 10);
  uint16_t division = read_be16(buf.data() + 12);
  (void)format;

  if (division & 0x8000u) {
    out.err = "SMPTE time division not supported";
    return out;
  }
  out.tpqn = division ? division : 480;

  struct raw_event {
    uint64_t tick = 0;
    size_t order = 0;
    std::vector<uint8_t> data;
    bool is_tempo = false;
    uint32_t us_per_qn = 500000;
  };

  std::vector<raw_event> all;
  size_t pos = 8 + hdr_len;
  size_t seq_order = 0;
  std::string first_track_title;

  for (uint16_t trk = 0; trk < ntrks && pos + 8 <= buf.size(); ++trk) {
    if (std::memcmp(buf.data() + pos, "MTrk", 4) != 0) {
      break;
    }
    uint32_t trk_len = read_be32(buf.data() + pos + 4);
    pos += 8;
    if (pos + trk_len > buf.size()) {
      trk_len = uint32_t(buf.size() - pos);
    }
    const uint8_t* tdata = buf.data() + pos;
    size_t tpos = 0;
    uint64_t tick = 0;
    uint8_t running_status = 0;

    while (tpos < trk_len) {
      uint32_t delta = 0;
      if (!read_vlq(tdata, trk_len, tpos, delta)) break;
      tick += delta;
      if (tpos >= trk_len) break;

      uint8_t b = tdata[tpos];
      uint8_t status = 0;
      if (b & 0x80u) {
        status = b;
        ++tpos;
        if (status < 0xF0) {
          running_status = status;
        }
      } else {
        if (running_status == 0) break;
        status = running_status;
      }

      if (status == 0xFF) {
        if (tpos >= trk_len) break;
        uint8_t meta_type = tdata[tpos++];
        uint32_t mlen = 0;
        if (!read_vlq(tdata, trk_len, tpos, mlen)) break;
        if (tpos + mlen > trk_len) break;

        if (meta_type == 0x51 && mlen == 3) {
          uint32_t us = (uint32_t(tdata[tpos]) << 16) |
                        (uint32_t(tdata[tpos + 1]) << 8) |
                        uint32_t(tdata[tpos + 2]);
          if (us > 0) {
            raw_event rev;
            rev.tick = tick;
            rev.order = seq_order++;
            rev.is_tempo = true;
            rev.us_per_qn = us;
            all.push_back(std::move(rev));
          }
        } else if (meta_type == 0x03 && mlen > 0 && first_track_title.empty()) {
          std::string candidate(reinterpret_cast<const char*>(tdata + tpos), mlen);
          std::string clean = sanitize_title(candidate);
          if (!clean.empty()) {
            first_track_title = std::move(clean);
          }
        } else if (meta_type == 0x2F) {
          tpos += mlen;
          break;
        }
        tpos += mlen;
      } else if (status == 0xF0 || status == 0xF7) {
        uint32_t slen = 0;
        if (!read_vlq(tdata, trk_len, tpos, slen)) break;
        if (tpos + slen > trk_len) break;
        raw_event rev;
        rev.tick = tick;
        rev.order = seq_order++;
        rev.data.reserve(slen + 1);
        rev.data.push_back(status);
        rev.data.insert(rev.data.end(), tdata + tpos, tdata + tpos + slen);
        all.push_back(std::move(rev));
        tpos += slen;
      } else {
        uint8_t hi = status & 0xF0u;
        size_t need = (hi == 0xC0 || hi == 0xD0) ? 1 : 2;
        if (tpos + need > trk_len) break;
        raw_event rev;
        rev.tick = tick;
        rev.order = seq_order++;
        rev.data.push_back(status);
        for (size_t k = 0; k < need; ++k) {
          rev.data.push_back(tdata[tpos++]);
        }
        all.push_back(std::move(rev));
      }
    }
    pos += trk_len;
  }

  std::stable_sort(all.begin(), all.end(), [](const raw_event& a, const raw_event& b) {
    if (a.tick != b.tick) return a.tick < b.tick;
    return a.order < b.order;
  });

  uint64_t cur_tick = 0;
  double cur_sec = 0.0;
  uint32_t cur_us_per_qn = 500000;

  out.events.reserve(all.size());
  for (auto& rev : all) {
    if (rev.tick > cur_tick) {
      uint64_t dt = rev.tick - cur_tick;
      cur_sec += (double(dt) / double(out.tpqn)) * (double(cur_us_per_qn) / 1e6);
      cur_tick = rev.tick;
    }
    if (rev.is_tempo) {
      cur_us_per_qn = rev.us_per_qn;
      tempo_point tp;
      tp.tick = rev.tick;
      tp.sec = cur_sec;
      tp.us_per_qn = cur_us_per_qn;
      out.tempos.push_back(tp);
    } else if (!rev.data.empty()) {
      event ev;
      ev.tick = rev.tick;
      ev.sec = cur_sec;
      ev.data = std::move(rev.data);
      out.events.push_back(std::move(ev));
    }
  }

  out.meta.format = detect_format(out.events);
  normalize_xg_gs_banks(out.events);
  out.meta.title = first_track_title;
  out.meta.duration_sec = cur_sec;
  out.ok = true;
  return out;
}

}  // namespace smf
