#pragma once
#include "tt/core/content.hpp"

namespace tt {
// Runtime event shapes shared by the mainline and authored campaign.
// Campaign owns resource references and graph validation.
std::string validateEventNodeShape(const Json& instruction);
void validateEventTargetShape(const Json& target,const std::string& operation);
}
