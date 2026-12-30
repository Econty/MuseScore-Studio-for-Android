// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <cstddef>
namespace muse::android {
enum class HistoryStepStyle { Applied, Current, Undone };
constexpr HistoryStepStyle historyStepStyle(std::size_t step, std::size_t current)
{
    return step < current ? HistoryStepStyle::Applied : step == current ? HistoryStepStyle::Current : HistoryStepStyle::Undone;
}
}
