#include "DecoCatalog.hpp"

#include <algorithm>
#include <map>

namespace autodeco {

namespace {
const std::map<std::string, std::vector<DecoVariant>>& table() {
    static const std::map<std::string, std::vector<DecoVariant>> t{
        {"outline", {{69, 30, 30}, {71, 30, 30}, {74, 30, 30}, {1203, 30, 30}, {1205, 30, 30}}},
        {"glow_square", {{207, 30, 30}, {209, 30, 30}, {210, 30, 30}, {212, 30, 30}, {213, 30, 30}, {247, 30, 30}, {248, 30, 30}, {249, 30, 30}}},
        {"square", {{233, 30, 30}, {279, 30, 30}, {280, 30, 30}, {281, 30, 30}, {282, 30, 30}}},
        {"cap", {{234, 30, 15}}},
        {"chip", {{235, 15, 15}, {228, 15, 15}}},
        {"bar", {{229, 30, 30}, {230, 30, 30}, {242, 30, 30}, {227, 30, 22}}},
        {"slim", {{231, 15, 30}, {285, 13, 30}, {237, 13, 30}, {241, 13, 30}}},
        {"circle", {{236, 50, 50}, {497, 50, 50}}},
        {"ball", {{50, 30, 30}, {51, 30, 30}, {149, 30, 30}, {148, 28, 28}}},
        {"dot", {{1764, 8, 8}, {1765, 8, 8}, {1766, 8, 8}}},
        {"cloud", {{48, 115, 39}, {49, 80, 32}, {129, 79, 32}, {130, 115, 44}, {131, 38, 18}}},
        {"round_cloud", {{222, 95, 95}, {223, 57, 64}, {224, 36, 37}}},
        {"gear", {{85, 70, 70}, {86, 54, 55}, {87, 38, 38}, {97, 25, 26}, {180, 54, 54}, {181, 36, 36}, {182, 25, 25},
                  {137, 80, 80}, {138, 51, 51}, {139, 28, 27}}},
        {"link", {{238, 30, 30}, {239, 30, 30}, {240, 30, 30}}},
        {"brick", {{113, 125, 40}, {114, 86, 35}, {115, 56, 27}}},
        {"arrow", {{132, 47, 34}, {460, 29, 44}, {494, 22, 44}}},
        {"thorn", {{123, 28, 30}, {124, 18, 32}, {125, 21, 30}, {126, 18, 20}, {127, 13, 18}}},
        {"rod", {{15, 7, 42}, {16, 6, 27}, {17, 6, 13}}},
        {"wave", {{157, 30, 26}, {158, 30, 26}, {159, 30, 26}}},
        {"spikes_deco", {{18, 128, 42}, {19, 104, 37}, {20, 73, 29}, {21, 42, 13}}},
        {"piece", {{734, 30, 30}, {735, 30, 15}, {736, 15, 15}}},
        {"spark", {{1922, 10, 10}, {1923, 10, 10}, {1924, 10, 10}, {1925, 10, 10}}},
    };
    return t;
}

bool contains(const std::vector<int>& v, int id) { return std::find(v.begin(), v.end(), id) != v.end(); }
}  // namespace

const std::vector<DecoVariant>* decoVariants(const std::string& kind) {
    auto it = table().find(kind);
    return it == table().end() ? nullptr : &it->second;
}

bool isKnownKind(const std::string& kind) { return decoVariants(kind) != nullptr; }

const std::vector<std::string>& allKinds() {
    static const std::vector<std::string> k = [] {
        std::vector<std::string> v;
        for (auto& kv : table()) v.push_back(kv.first);
        return v;
    }();
    return k;
}

std::vector<int> allCatalogIds() {
    std::vector<int> ids;
    for (auto& kv : table()) for (auto& v : kv.second) ids.push_back(v.id);
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    return ids;
}

bool isHazardId(int id) {
    static const std::vector<int> ids{8, 9, 39, 103, 144, 145, 177, 178, 179, 205, 216, 217, 218, 392, 458, 459,
                                      3034, 3035, 3036, 3037,           // spikes
                                      88, 89, 98, 183, 184, 185, 186, 187, 188, 397, 398, 399,  // saws / blades
                                      243, 1712, 1713, 1714};           // pits
    return contains(ids, id);
}
bool isPortalId(int id) {
    static const std::vector<int> ids{10, 11, 12, 13, 45, 46, 47, 99, 101, 111, 286, 287, 660, 745, 1331, 1933, 2926};
    return contains(ids, id);
}
bool isOrbId(int id) {
    static const std::vector<int> ids{36, 84, 141, 1022, 1330, 1333, 1704, 1751, 1831, 3004, 3027};
    return contains(ids, id);
}
bool isPadId(int id) {
    static const std::vector<int> ids{35, 67, 140, 1332};
    return contains(ids, id);
}

}  // namespace autodeco
