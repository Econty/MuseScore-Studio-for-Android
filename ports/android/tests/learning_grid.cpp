// SPDX-License-Identifier: GPL-3.0-only
#include "../app/learning_grid.h"
#include <cassert>
#include <cmath>
#include <iostream>

int main()
{
    using namespace muse::android;
    for (bool compact : {false,true}) {
        int previous = 0;
        for (int width=1; width<=2200; ++width) {
            const auto grid = learningGrid(width, compact);
            assert(grid.columns >= previous && grid.tile > 0);
            assert(std::abs(grid.columns * grid.tile + (grid.columns-1)*grid.gap - width)<1e-8);
            previous = grid.columns;
        }
    }
    // At the same physical width, a lower UI density gives more columns.
    assert(learningGrid(1170, false).columns>learningGrid(585, true).columns);
    std::cout << "Learning grid: all 4400 widths fill exactly; lower scale gains columns\n";
}
