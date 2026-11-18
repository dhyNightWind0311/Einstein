#pragma once

#include "einstein/types.h"

#include <random>

namespace einstein {

Layout sampleLayout(std::mt19937& layoutEngine);

}  // namespace einstein
