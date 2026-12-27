#include "StyleStore.hpp"

#include <Geode/Geode.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace geode::prelude;
namespace fs = std::filesystem;

namespace autodeco {

namespace {
fs::path dir() {
    // Geode 6: getSaveDir() is a geode::Path; go through its string form to get a std::filesystem::path.
    fs::path d = fs::path(std::string(Mod::get()->getSaveDir().string())) / "learned";
    std::error_code ec;
    fs::create_directories(d, ec);
    return d;
}

std::string fileStem(std::string const& name) {
    std::string s;
    for (char c : name) s += (std::isalnum((unsigned char)c) ? c : '_');
    return s.empty() ? "style" : s;
}
}  // namespace

std::vector<Style> StyleStore::loadAll() {
    std::vector<Style> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(dir(), ec)) {
        if (e.path().extension() != ".json") continue;
        try {
            std::ifstream f(e.path());
            std::stringstream ss;
            ss << f.rdbuf();
            Style s = styleFromStoredJson(json::parse(ss.str()));
            s.learned = true;
            if (!s.rules.empty()) out.push_back(std::move(s));
        } catch (...) {
            // a corrupt file is skipped, never fatal
        }
    }
    std::sort(out.begin(), out.end(), [](Style const& a, Style const& b) { return a.name < b.name; });
    return out;
}

bool StyleStore::save(Style const& style) {
    try {
        std::ofstream f(dir() / (fileStem(style.name) + ".json"), std::ios::trunc);
        if (!f) return false;
        f << json::dump(styleToJson(style));
        return (bool)f;
    } catch (...) {
        return false;
    }
}

bool StyleStore::remove(std::string const& name) {
    std::error_code ec;
    return fs::remove(dir() / (fileStem(name) + ".json"), ec);
}

std::string StyleStore::uniqueName(std::string const& wanted, std::vector<Style> const& existing) {
    std::string base = wanted.empty() ? "learned" : wanted.substr(0, 28);
    auto taken = [&](std::string const& n) {
        for (auto& s : existing) if (s.name == n) return true;
        for (auto& p : Styles::presetNames()) if (p == n) return true;
        return false;
    };
    if (!taken(base)) return base;
    for (int i = 2; i < 100; ++i) {
        std::string n = base + " " + std::to_string(i);
        if (!taken(n)) return n;
    }
    return base;
}

}  // namespace autodeco
