#include "tt/world/session.hpp"
#include <iomanip>
#include <sstream>
#include <stdexcept>

namespace tt {
namespace {
std::string hex(unsigned n,int digits){std::ostringstream s;s<<std::uppercase<<std::hex<<std::setw(digits)<<std::setfill('0')<<n;return s.str();}
}
std::vector<uint8_t> WorldSession::readAsset(const std::string& name) const {
    const auto& data = resources.bytes(name);
    if(data.size()>16777216)throw ResourceError("World asset "+name+": exceeds size limit");
    return std::vector<uint8_t>(data.begin(),data.end());
}

Scene WorldSession::loadScene(unsigned map,unsigned visual,SceneLookup lookup) const {
    const auto name="assets/scenes/"+hex(map,4)+"_"+hex(visual,4);
    if(lookup == SceneLookup::SavedReference && !resources.contains(name + "/scene.ttsc"))
        throw std::runtime_error("Saved scene is unavailable: "+name);
    Scene s;s.load(resources,name);
    if(s.passage.size() < size_t(s.width) * size_t(s.height))
        throw ResourceError("Scene " + name + ": passage does not cover every terrain cell");
    return s;
}
}
