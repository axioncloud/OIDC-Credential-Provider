#include "pch.h"
#include "EventLogging.h"
#include "helpers.h"
#include <fstream>
#include <ctime>

// Event logging helper implementation
void WriteEventLog(WORD wEventType, LPCWSTR lpszMessage)
{
    // Try to write to Windows Event Log first
    HANDLE hEventSource = RegisterEventSourceW(nullptr, L"OIDC Credential Provider");
    if (hEventSource)
    {
        ReportEventW(hEventSource, wEventType, 0, 1000, nullptr, 1, 0, &lpszMessage, nullptr);
        DeregisterEventSource(hEventSource);
    }
    
    // Also write to a debug file for easier debugging (using dynamic temp path)
    std::wstring debugLogPath = GetTempLogPath();
    std::wofstream debugFile(debugLogPath, std::ios::app);
    if (debugFile.is_open())
    {
        time_t now = time(0);
        struct tm timeinfo;
        localtime_s(&timeinfo, &now);
        
        wchar_t timestamp[26];
        wcsftime(timestamp, sizeof(timestamp)/sizeof(wchar_t), L"%Y-%m-%d %H:%M:%S", &timeinfo);
        
        const wchar_t* eventTypeStr = (wEventType == EVENTLOG_ERROR_TYPE) ? L"ERROR" :
                                      (wEventType == EVENTLOG_WARNING_TYPE) ? L"WARNING" : L"INFO";
        
        debugFile << timestamp << L" [" << eventTypeStr << L"] " << lpszMessage << std::endl;
        debugFile.close();
    }
}