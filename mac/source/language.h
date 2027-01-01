// Interface language. Every label reaches the screen through pc::Font, so the
// English text is looked up there and the rest of the program keeps comparing
// and storing English. Numbers are matched as '#', so "Kills: 12" finds
// "Kills: #". Names typed by the player simply are not in the table.
#pragma once
#include <algorithm>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace pc { namespace lang {
inline int& current() { static int v = 0; return v; } // 0 English, 1 Lithuanian
inline const std::unordered_map<std::string, std::string>& lithuanian();

inline std::string pattern(const std::string& s, std::vector<std::string>& numbers) {
	std::string out;
	for (size_t i = 0; i < s.size();) {
		if (s[i] < '0' || s[i] > '9') { out += s[i++]; continue; }
		size_t end = i;
		while (end < s.size() && s[end] >= '0' && s[end] <= '9') ++end;
		numbers.push_back(s.substr(i, end - i));
		out += '#';
		i = end;
	}
	return out;
}
inline bool find(const std::string& s, std::string& out) {
	const auto& table = lithuanian();
	auto it = table.find(s);
	if (it != table.end()) { out = it->second; return true; }
	std::vector<std::string> numbers;
	it = table.find(pattern(s, numbers));
	if (numbers.empty() || it == table.end()) return false;
	out.clear();
	size_t n = 0;
	for (char c : it->second) if (c == '#' && n < numbers.size()) out += numbers[n++]; else out += c;
	return true;
}
// '#' in the pattern takes digits and '@' the shortest text that lets the rest fit.
inline bool fits(const char* p, const char* s, std::vector<std::string>& numbers, std::vector<std::string>& names) {
	for (; *p; ++p) {
		if (*p == '#') {
			const char* from = s;
			while (*s >= '0' && *s <= '9') ++s;
			if (s == from) return false;
			numbers.emplace_back(from, s);
		} else if (*p == '@') {
			const auto n = numbers.size(), m = names.size();
			for (const char* end = s; *end;) {
				++end;
				names.emplace_back(s, end);
				if (fits(p + 1, end, numbers, names)) return true;
				numbers.resize(n); names.resize(m);
			}
			return false;
		} else if (*p != *s++) return false;
	}
	return !*s;
}
inline std::string tr(const std::string& s);
inline bool find_named(const std::string& s, std::string& out) {
	static const std::vector<std::pair<std::string, std::string>> named = [] {
		std::vector<std::pair<std::string, std::string>> list;
		for (auto& e : lithuanian()) if (e.first.find('@') != std::string::npos) list.push_back(e);
		// The most exact pattern first.
		std::sort(list.begin(), list.end(), [](const auto& a, const auto& b) { return a.first.size() != b.first.size() ? a.first.size() > b.first.size() : a.first < b.first; });
		return list;
	}();
	if (s.size() > 120) return false;
	for (auto& e : named) {
		std::vector<std::string> numbers, names;
		if (!fits(e.first.c_str(), s.c_str(), numbers, names)) continue;
		out.clear();
		size_t n = 0, m = 0;
		for (char c : e.second)
			if (c == '#' && n < numbers.size()) out += numbers[n++];
			else if (c == '@' && m < names.size()) out += tr(names[m++]);
			else out += c;
		return true;
	}
	return false;
}
// The whole text, or the text in front of a shortcut such as "  (S)".
inline std::string tr(const std::string& s) {
	if (!current() || s.empty()) return s;
	std::string out;
	if (find(s, out) || find_named(s, out)) return out;
	const auto key = s.rfind("  (");
	if (key != std::string::npos && (find(s.substr(0, key), out) || find_named(s.substr(0, key), out))) return out + s.substr(key);
	return s;
}
// Stories, briefings and everything the characters say. The translations stand
// beside the mission data (campaign/lithuanian.txt), each under a hash of the
// English text with its spaces evened out.
inline std::unordered_map<uint64_t, std::string>& spoken() { static std::unordered_map<uint64_t, std::string> t; return t; }
inline uint64_t text_key(const std::string& s) {
	uint64_t h = 0xcbf29ce484222325ull;
	bool space = false, any = false;
	for (unsigned char c : s) {
		if (c == '\n' || c == ' ') { space = any; continue; }
		if (c < 32) continue;
		if (space) { h = (h ^ ' ') * 0x100000001b3ull; space = false; }
		h = (h ^ c) * 0x100000001b3ull;
		any = true;
	}
	return h;
}
// The first letter as shown, drawn brighter on buttons.
inline std::string initial(const std::string& s) {
	const auto shown = tr(s);
	return shown.substr(0, shown.empty() || (unsigned char)shown[0] < 128 ? 1 : 2);
}
inline void load_spoken(const std::string& path) {
	std::ifstream f(path);
	for (std::string line; std::getline(f, line);) {
		if (line.size() < 18 || line[16] != '\t') continue;
		std::string text;
		for (size_t i = 17; i < line.size(); ++i)
			if (line[i] == '\\' && i + 1 < line.size() && line[i + 1] == 'n') { text += '\n'; ++i; } else text += line[i];
		spoken()[std::strtoull(line.substr(0, 16).c_str(), nullptr, 16)] = text;
	}
}
inline void log_text(const std::string& s);
inline std::string say(const std::string& s) {
	if (!current() || s.empty()) return s;
	const auto it = spoken().find(text_key(s));
	if (it != spoken().end()) return it->second;
	if (std::getenv("OPENBW_TEXT_LOG")) log_text("UNTRANSLATED " + s);
	return s;
}
inline void log_text(const std::string& s) {
	static FILE* f = [] { const char* path = std::getenv("OPENBW_TEXT_LOG"); return path ? std::fopen(path, "a") : nullptr; }();
	if (!f) return;
	std::vector<std::string> numbers;
	std::string line = pattern(s, numbers);
	for (char& c : line) if (c == '\n') c = '|';
	std::fputs((line + "\n").c_str(), f); std::fflush(f);
}
}}
