#include "einstein/simulation.h"
#include "einstein/rules.h"

#include <algorithm>

namespace einstein {

Layout sampleLayout(std::mt19937& layoutEngine) {
    Layout layout = orderedLayout;
    std::shuffle(layout.begin(), layout.end(), layoutEngine);
    return layout;
}

}  // namespace einstein
