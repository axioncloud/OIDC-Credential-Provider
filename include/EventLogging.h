#pragma once
#include <windows.h>

// Event logging helper function
void WriteEventLog(WORD wEventType, LPCWSTR lpszMessage);