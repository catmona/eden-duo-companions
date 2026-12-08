// lab host shim: Android system properties for the MSVC host build of the module (lab.py).
// The lab harness fills them from a scenario's "props" ({"debug.acnh.card": "1", ...}).
#pragma once
#define PROP_VALUE_MAX 92
extern "C" int __system_property_get(const char* name, char* value);
