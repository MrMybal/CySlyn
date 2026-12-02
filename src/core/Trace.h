// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MrMybal CyberAlien
#pragma once

// Private implementation detail: public headers and disabled builds need no SDK.
#if CYSLYN_TRACE_ENABLED
#include <CyInsightLib/Macros.hpp>

#if !CYINSIGHTLIB_ENABLED
#error "CYSLYN_TRACE requires enabled CyInsightLib instrumentation"
#endif

namespace cyslyn::detail::trace {
CYI_VALUE_DEFINE(QueueEvents, "CySlyn.EventQueue.events", "events", UInt64);
CYI_VALUE_DEFINE(QueueTextBytes, "CySlyn.EventQueue.textBytes", "bytes", UInt64);
CYI_VALUE_DEFINE(QueueDropped, "CySlyn.EventQueue.dropped", "events", UInt64);
CYI_VALUE_DEFINE(QueueTruncated, "CySlyn.EventQueue.truncated", "texts", UInt64);
} // namespace cyslyn::detail::trace

#define CYSLYN_TRACE_SCOPE(name) CYI_SCOPE(name)
#define CYSLYN_TRACE_EVENT(name) CYI_EVENT(name)
#define CYSLYN_TRACE_VALUE(metric, value) CYI_VALUE_SET(::cyslyn::detail::trace::metric, value)
#else
#define CYSLYN_TRACE_SCOPE(...) ((void)0)
#define CYSLYN_TRACE_EVENT(...) ((void)0)
#define CYSLYN_TRACE_VALUE(...) ((void)0)
#endif
