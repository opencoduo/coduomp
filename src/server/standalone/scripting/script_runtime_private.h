#ifndef CODUO_SCRIPT_RUNTIME_PRIVATE_H
#define CODUO_SCRIPT_RUNTIME_PRIVATE_H

#include "compat/coduo_x87_eval.h"
#include "server/standalone/bindings/coduo_engine_structs.h"
#include "qcommon/q_cpu.h"
#include "math/q_math.h"
#include "scripting/script_callbacks.h"
#include "scripting/script_error_reporting.h"
#include "scripting/script_notify.h"
#include "scripting/script_runtime_state.h"
#include "scripting/script_serialization.h"
#include "scripting/script_thread.h"
#include "scripting/script_temp_memory.h"
#include "scripting/script_usage.h"
#include "scripting/script_value.h"

WIDE_FLOAT FUN_080b085c(float value);

#endif
