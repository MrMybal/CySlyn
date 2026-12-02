// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#include "../src/core/Trace.h"

int main() {
    int evaluations = 0;
    CYSLYN_TRACE_SCOPE(++evaluations);
    CYSLYN_TRACE_EVENT(++evaluations);
    CYSLYN_TRACE_VALUE(UndeclaredMetric, ++evaluations);
    return evaluations == 0 ? 0 : 1;
}
