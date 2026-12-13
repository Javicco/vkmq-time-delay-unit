#pragma once
#include <stdint.h>
namespace sim { extern int64_t us; }
inline int64_t esp_timer_get_time() { return sim::us; }
