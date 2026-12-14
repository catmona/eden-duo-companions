// WHY: Android system properties for the MSVC lab build; the lab fills them from a scenario's "props"
#pragma once
#define PROP_VALUE_MAX 92
extern "C" int __system_property_get(const char* name, char* value);
