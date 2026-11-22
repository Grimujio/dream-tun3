#include "tt/story/event_schema.hpp"
#include <map>
#include <stdexcept>
#include <string>

namespace tt {
EventExecutor eventExecutor(std::string_view name){
    static const std::map<std::string,EventExecutor,std::less<>> definitions={
#include "event_contract.inc"
    };
    const auto found=definitions.find(name);
    if(found==definitions.end())throw std::runtime_error("Unknown event operation: "+std::string(name));
    return found->second;
}
}
