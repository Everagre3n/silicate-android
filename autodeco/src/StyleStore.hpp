// On-device library of learned styles: one JSON file per style in the mod's save directory.
#pragma once
#include <string>
#include <vector>

#include "core/Style.hpp"

namespace autodeco {

class StyleStore {
public:
    static std::vector<Style> loadAll();            // learned styles, sorted by name; unreadable files are skipped
    static bool save(Style const& style);           // overwrites a style of the same name
    static bool remove(std::string const& name);
    static std::string uniqueName(std::string const& wanted, std::vector<Style> const& existing);
};

}  // namespace autodeco
