#include "pch.h"
#include "../include/ConfigurationManager.h"
#include "../include/Helpers.h"
#include <fstream>
#include <sstream>
#include <regex>

namespace OIDCCredentialProvider {

// Simple JSON value class for parsing
class JsonValue {
public:
    enum Type { STRING, NUMBER, BOOLEAN, ARRAY, OBJECT, NULL_VALUE };
    
    Type type_;
    std::wstring stringValue_;
    double numberValue_;
    bool boolValue_;
    std::map<std::wstring, std::shared_ptr<JsonValue>> objectValue_;
    std::vector<std::shared_ptr<JsonValue>> arrayValue_;
    
    JsonValue(Type type = NULL_VALUE) : type_(type), numberValue_(0.0), boolValue_(false) {}
    
    void SetString(const std::wstring& value) {
        type_ = STRING;
        stringValue_ = value;
    }
    
    void SetNumber(double value) {
        type_ = NUMBER;
        numberValue_ = value;
    }
    
    void SetBool(bool value) {
        type_ = BOOLEAN;
        boolValue_ = value;
    }
    
    void SetArray() {
        type_ = ARRAY;
        arrayValue_.clear();
    }
    
    void SetObject() {
        type_ = OBJECT;
        objectValue_.clear();
    }
    
    void AddArrayElement(std::shared_ptr<JsonValue> element) {
        if (type_ == ARRAY) {
            arrayValue_.push_back(element);
        }
    }
    
    void AddObjectMember(const std::wstring& key, std::shared_ptr<JsonValue> value) {
        if (type_ == OBJECT) {
            objectValue_[key] = value;
        }
    }
};

// Simple JSON parser class
class SimpleJsonParser {
private:
    std::wstring json_;
    size_t pos_;
    
    void SkipWhitespace() {
        while (pos_ < json_.length() && (json_[pos_] == L' ' || json_[pos_] == L'\t' || json_[pos_] == L'\n' || json_[pos_] == L'\r')) {
            pos_++;
        }
    }
    
    std::wstring ParseString() {
        if (pos_ >= json_.length() || json_[pos_] != L'"') return L"";
        pos_++; // Skip opening quote
        
        std::wstring result;
        while (pos_ < json_.length() && json_[pos_] != L'"') {
            if (json_[pos_] == L'\\' && pos_ + 1 < json_.length()) {
                pos_++;
                switch (json_[pos_]) {
                    case L'"': result += L'"'; break;
                    case L'\\': result += L'\\'; break;
                    case L'/': result += L'/'; break;
                    case L'b': result += L'\b'; break;
                    case L'f': result += L'\f'; break;
                    case L'n': result += L'\n'; break;
                    case L'r': result += L'\r'; break;
                    case L't': result += L'\t'; break;
                    default: result += json_[pos_]; break;
                }
            } else {
                result += json_[pos_];
            }
            pos_++;
        }
        
        if (pos_ < json_.length()) pos_++; // Skip closing quote
        return result;
    }
    
    double ParseNumber() {
        size_t start = pos_;
        if (pos_ < json_.length() && json_[pos_] == L'-') pos_++;
        while (pos_ < json_.length() && (iswdigit(json_[pos_]) || json_[pos_] == L'.')) {
            pos_++;
        }
        
        std::wstring numberStr = json_.substr(start, pos_ - start);
        return _wtof(numberStr.c_str());
    }
    
    bool ParseKeyword(const std::wstring& keyword) {
        if (pos_ + keyword.length() <= json_.length() && 
            json_.substr(pos_, keyword.length()) == keyword) {
            pos_ += keyword.length();
            return true;
        }
        return false;
    }
    
    std::shared_ptr<JsonValue> ParseValue();
    std::shared_ptr<JsonValue> ParseObject();
    std::shared_ptr<JsonValue> ParseArray();
    
public:
    SimpleJsonParser(const std::wstring& json) : json_(json), pos_(0) {}
    
    std::shared_ptr<JsonValue> Parse() {
        SkipWhitespace();
        return ParseValue();
    }
};

std::shared_ptr<JsonValue> SimpleJsonParser::ParseValue() {
    SkipWhitespace();
    
    if (pos_ >= json_.length()) return nullptr;
    
    auto value = std::make_shared<JsonValue>();
    
    if (json_[pos_] == L'"') {
        value->SetString(ParseString());
    }
    else if (json_[pos_] == L'{') {
        return ParseObject();
    }
    else if (json_[pos_] == L'[') {
        return ParseArray();
    }
    else if (json_[pos_] == L't' || json_[pos_] == L'f') {
        if (ParseKeyword(L"true")) {
            value->SetBool(true);
        } else if (ParseKeyword(L"false")) {
            value->SetBool(false);
        }
    }
    else if (json_[pos_] == L'n') {
        if (ParseKeyword(L"null")) {
            value->type_ = JsonValue::NULL_VALUE;
        }
    }
    else if (iswdigit(json_[pos_]) || json_[pos_] == L'-') {
        value->SetNumber(ParseNumber());
    }
    
    return value;
}

std::shared_ptr<JsonValue> SimpleJsonParser::ParseObject() {
    if (pos_ >= json_.length() || json_[pos_] != L'{') return nullptr;
    pos_++; // Skip opening brace
    
    auto value = std::make_shared<JsonValue>();
    value->SetObject();
    
    SkipWhitespace();
    
    while (pos_ < json_.length() && json_[pos_] != L'}') {
        SkipWhitespace();
        
        if (json_[pos_] != L'"') break;
        
        std::wstring key = ParseString();
        SkipWhitespace();
        
        if (pos_ >= json_.length() || json_[pos_] != L':') break;
        pos_++; // Skip colon
        
        SkipWhitespace();
        auto memberValue = ParseValue();
        if (memberValue) {
            value->AddObjectMember(key, memberValue);
        }
        
        SkipWhitespace();
        if (pos_ < json_.length() && json_[pos_] == L',') {
            pos_++; // Skip comma
        }
        SkipWhitespace();
    }
    
    if (pos_ < json_.length() && json_[pos_] == L'}') {
        pos_++; // Skip closing brace
    }
    
    return value;
}

std::shared_ptr<JsonValue> SimpleJsonParser::ParseArray() {
    if (pos_ >= json_.length() || json_[pos_] != L'[') return nullptr;
    pos_++; // Skip opening bracket
    
    auto value = std::make_shared<JsonValue>();
    value->SetArray();
    
    SkipWhitespace();
    
    while (pos_ < json_.length() && json_[pos_] != L']') {
        SkipWhitespace();
        auto element = ParseValue();
        if (element) {
            value->AddArrayElement(element);
        }
        
        SkipWhitespace();
        if (pos_ < json_.length() && json_[pos_] == L',') {
            pos_++; // Skip comma
        }
        SkipWhitespace();
    }
    
    if (pos_ < json_.length() && json_[pos_] == L']') {
        pos_++; // Skip closing brace
    }
    
    return value;
}

} // namespace OIDCCredentialProvider

// Static member initialization
std::unique_ptr<OIDCCredentialProvider::ConfigurationManager> OIDCCredentialProvider::ConfigurationManager::instance_ = nullptr;
std::mutex OIDCCredentialProvider::ConfigurationManager::instanceMutex_;

// Constructor
OIDCCredentialProvider::ConfigurationManager::ConfigurationManager() : managedJsonObject_(nullptr) {
    // Initialize configuration file path
    WCHAR exePath[MAX_PATH];
    GetModuleFileNameW(nullptr, exePath, MAX_PATH);
    std::wstring moduleDir = std::wstring(exePath);
    size_t lastBackslash = moduleDir.find_last_of(L'\\');
    if (lastBackslash != std::wstring::npos) {
        moduleDir = moduleDir.substr(0, lastBackslash);
    }
    
    // Try multiple possible locations for the configuration file
    std::vector<std::wstring> possiblePaths = {
        moduleDir + L"\\resources\\settings.json",
        moduleDir + L"\\settings.json",
        moduleDir + L"\\..\\resources\\settings.json"
    };
    
    for (const auto& path : possiblePaths) {
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
            configFilePath_ = path;
            break;
        }
    }
    
    if (configFilePath_.empty()) {
        configFilePath_ = possiblePaths[0]; // Default to first path
    }
    
    // Initialize last modified time
    ZeroMemory(&lastModified_, sizeof(FILETIME));
}

// Destructor
OIDCCredentialProvider::ConfigurationManager::~ConfigurationManager() {
    if (managedJsonObject_) {
        delete static_cast<OIDCCredentialProvider::JsonValue*>(managedJsonObject_);
        managedJsonObject_ = nullptr;
    }
}

// GetInstance
OIDCCredentialProvider::ConfigurationManager& OIDCCredentialProvider::ConfigurationManager::GetInstance() {
    std::lock_guard<std::mutex> lock(instanceMutex_);
    if (!instance_) {
        instance_ = std::unique_ptr<ConfigurationManager>(new ConfigurationManager());
    }
    return *instance_;
}

bool OIDCCredentialProvider::ConfigurationManager::LoadConfiguration() const {
    std::lock_guard<std::mutex> lock(configMutex_);
    
    // Clean up existing JSON object
    if (managedJsonObject_) {
        delete static_cast<OIDCCredentialProvider::JsonValue*>(managedJsonObject_);
        managedJsonObject_ = nullptr;
    }
    
    // Read file content
    std::wifstream file(configFilePath_);
    if (!file.is_open()) {
        return false;
    }
    
    std::wstringstream buffer;
    buffer << file.rdbuf();
    file.close();
    
    std::wstring jsonContent = buffer.str();
    if (jsonContent.empty()) {
        return false;
    }
    
    // Parse JSON
    OIDCCredentialProvider::SimpleJsonParser parser(jsonContent);
    auto jsonValue = parser.Parse();
    if (!jsonValue) {
        return false;
    }
    
    managedJsonObject_ = new OIDCCredentialProvider::JsonValue(*jsonValue);
    
    // Update last modified time
    HANDLE fileHandle = CreateFileW(configFilePath_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fileHandle != INVALID_HANDLE_VALUE) {
        GetFileTime(fileHandle, nullptr, nullptr, &lastModified_);
        CloseHandle(fileHandle);
    }
    
    return true;
}

bool OIDCCredentialProvider::ConfigurationManager::IsConfigurationModified() const {
    HANDLE fileHandle = CreateFileW(configFilePath_.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (fileHandle == INVALID_HANDLE_VALUE) {
        return false;
    }
    
    FILETIME currentModified;
    GetFileTime(fileHandle, nullptr, nullptr, &currentModified);
    CloseHandle(fileHandle);
    
    return CompareFileTime(&currentModified, &lastModified_) != 0;
}

void OIDCCredentialProvider::ConfigurationManager::RefreshIfNeeded() const {
    if (IsConfigurationModified()) {
        LoadConfiguration();
    }
}

bool OIDCCredentialProvider::ConfigurationManager::ReloadConfiguration() {
    return LoadConfiguration();
}

bool OIDCCredentialProvider::ConfigurationManager::IsConfigurationLoaded() const {
    std::lock_guard<std::mutex> lock(configMutex_);
    return managedJsonObject_ != nullptr;
}

std::wstring OIDCCredentialProvider::ConfigurationManager::GetConfigurationFilePath() const {
    return configFilePath_;
}

// Helper methods
std::wstring OIDCCredentialProvider::ConfigurationManager::GetWideString(const std::string& str) const {
    if (str.empty()) return L"";
    
    int len = MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, nullptr, 0);
    if (len == 0) return L"";
    
    std::wstring result(len - 1, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, str.c_str(), -1, &result[0], len);
    return result;
}

std::string OIDCCredentialProvider::ConfigurationManager::GetNarrowString(const std::wstring& wstr) const {
    if (wstr.empty()) return "";
    
    int len = WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, nullptr, 0, nullptr, nullptr);
    if (len == 0) return "";
    
    std::string result(len - 1, '\0');
    WideCharToMultiByte(CP_UTF8, 0, wstr.c_str(), -1, &result[0], len, nullptr, nullptr);
    return result;
}

std::wstring OIDCCredentialProvider::ConfigurationManager::ExpandEnvironmentVariables(const std::wstring& path) const {
    wchar_t expanded[MAX_PATH * 2];
    DWORD result = ExpandEnvironmentStringsW(path.c_str(), expanded, sizeof(expanded) / sizeof(wchar_t));
    return (result > 0) ? std::wstring(expanded) : path;
}

std::shared_ptr<OIDCCredentialProvider::JsonValue> OIDCCredentialProvider::ConfigurationManager::GetJsonValue(const std::wstring& section, const std::wstring& key) const {
    RefreshIfNeeded();
    
    std::lock_guard<std::mutex> lock(configMutex_);
    if (!managedJsonObject_) {
        if (!LoadConfiguration()) {
            return nullptr;
        }
    }
    
    auto* rootJson = static_cast<OIDCCredentialProvider::JsonValue*>(managedJsonObject_);
    if (!rootJson || rootJson->type_ != OIDCCredentialProvider::JsonValue::OBJECT) {
        return nullptr;
    }
    
    auto sectionIt = rootJson->objectValue_.find(section);
    if (sectionIt == rootJson->objectValue_.end()) {
        return nullptr;
    }
    
    auto sectionObj = sectionIt->second;
    if (!sectionObj || sectionObj->type_ != OIDCCredentialProvider::JsonValue::OBJECT) {
        return nullptr;
    }
    
    auto keyIt = sectionObj->objectValue_.find(key);
    if (keyIt == sectionObj->objectValue_.end()) {
        return nullptr;
    }
    
    return keyIt->second;
}

std::wstring OIDCCredentialProvider::ConfigurationManager::GetString(const std::wstring& section, const std::wstring& key, const std::wstring& defaultValue) const {
    auto jsonValue = GetJsonValue(section, key);
    return (jsonValue && jsonValue->type_ == OIDCCredentialProvider::JsonValue::STRING) ? 
           ExpandEnvironmentVariables(jsonValue->stringValue_) : defaultValue;
}

DWORD OIDCCredentialProvider::ConfigurationManager::GetDWORD(const std::wstring& section, const std::wstring& key, DWORD defaultValue) const {
    auto jsonValue = GetJsonValue(section, key);
    return (jsonValue && jsonValue->type_ == OIDCCredentialProvider::JsonValue::NUMBER) ? 
           static_cast<DWORD>(jsonValue->numberValue_) : defaultValue;
}

bool OIDCCredentialProvider::ConfigurationManager::GetBool(const std::wstring& section, const std::wstring& key, bool defaultValue) const {
    auto jsonValue = GetJsonValue(section, key);
    return (jsonValue && jsonValue->type_ == OIDCCredentialProvider::JsonValue::BOOLEAN) ? 
           jsonValue->boolValue_ : defaultValue;
}

std::vector<std::wstring> OIDCCredentialProvider::ConfigurationManager::GetStringArray(const std::wstring& section, const std::wstring& key) const {
    auto jsonValue = GetJsonValue(section, key);
    std::vector<std::wstring> result;
    
    if (jsonValue && jsonValue->type_ == OIDCCredentialProvider::JsonValue::ARRAY) {
        for (const auto& element : jsonValue->arrayValue_) {
            if (element && element->type_ == OIDCCredentialProvider::JsonValue::STRING) {
                result.push_back(element->stringValue_);
            }
        }
    }
    
    return result;
}

// Configuration section getters
OIDCCredentialProvider::OIDCSettings OIDCCredentialProvider::ConfigurationManager::GetOIDCSettings() const {
    OIDCCredentialProvider::OIDCSettings settings = {};
    settings.clientId = GetString(L"oidc", L"clientId", L"");
    settings.clientSecret = GetString(L"oidc", L"clientSecret", L"");
    settings.authority = GetString(L"oidc", L"authority", L"");
    settings.redirectUri = GetString(L"oidc", L"redirectUri", L"");
    settings.scopes = GetStringArray(L"oidc", L"scopes");
    settings.tenantId = GetString(L"oidc", L"tenantId", L"");
    settings.responseType = GetString(L"oidc", L"responseType", L"");
    settings.responseMode = GetString(L"oidc", L"responseMode", L"");
    settings.additionalParameters = GetString(L"oidc", L"additionalParameters", L"");
    settings.timeout = GetDWORD(L"oidc", L"timeout", 30000);
    settings.maxRetries = GetDWORD(L"oidc", L"maxRetries", 3);
    settings.logLevel = GetString(L"oidc", L"logLevel", L"INFO");
    return settings;
}

OIDCCredentialProvider::AuthenticationSettings OIDCCredentialProvider::ConfigurationManager::GetAuthenticationSettings() const {
    OIDCCredentialProvider::AuthenticationSettings settings = {};
    settings.allowedUsers = GetStringArray(L"authentication", L"allowedUsers");
    settings.requireMfa = GetBool(L"authentication", L"requireMfa", false);
    settings.cacheTokens = GetBool(L"authentication", L"cacheTokens", true);
    settings.tokenValidation = GetBool(L"authentication", L"tokenValidation", true);
    settings.sessionTimeout = GetDWORD(L"authentication", L"sessionTimeout", 3600);
    settings.refreshThreshold = GetDWORD(L"authentication", L"refreshThreshold", 300);
    settings.maxLoginAttempts = GetBool(L"authentication", L"maxLoginAttempts", false);
    settings.lockoutDuration = GetBool(L"authentication", L"lockoutDuration", false);
    return settings;
}

OIDCCredentialProvider::UISettings OIDCCredentialProvider::ConfigurationManager::GetUISettings() const {
    OIDCCredentialProvider::UISettings settings = {};
    settings.displayName = GetString(L"ui", L"displayName", L"OIDC Authentication");
    settings.description = GetString(L"ui", L"description", L"Sign in with your organization account");
    settings.iconPath = GetString(L"ui", L"iconPath", L"");
    settings.backgroundColor = GetString(L"ui", L"backgroundColor", L"#FFFFFF");
    settings.textColor = GetString(L"ui", L"textColor", L"#000000");
    settings.showAdvancedOptions = GetBool(L"ui", L"showAdvancedOptions", false);
    settings.customCss = GetString(L"ui", L"customCss", L"");
    settings.language = GetString(L"ui", L"language", L"en-US");
    settings.theme = GetString(L"ui", L"theme", L"default");
    return settings;
}

OIDCCredentialProvider::SecuritySettings OIDCCredentialProvider::ConfigurationManager::GetSecuritySettings() const {
    OIDCCredentialProvider::SecuritySettings settings = {};
    settings.encryptTokens = GetBool(L"security", L"encryptTokens", true);
    settings.validateCertificates = GetBool(L"security", L"validateCertificates", true);
    settings.requireHttps = GetBool(L"security", L"requireHttps", true);
    settings.allowedDomains = GetStringArray(L"security", L"allowedDomains");
    settings.blockedDomains = GetStringArray(L"security", L"blockedDomains");
    settings.enableAuditing = GetBool(L"security", L"enableAuditing", true);
    settings.auditLogPath = GetString(L"security", L"auditLogPath", L"");
    settings.securityLevel = GetString(L"security", L"securityLevel", L"standard");
    return settings;
}

OIDCCredentialProvider::LoggingSettings OIDCCredentialProvider::ConfigurationManager::GetLoggingSettings() const {
    OIDCCredentialProvider::LoggingSettings settings = {};
    settings.enableLogging = GetBool(L"logging", L"enableLogging", true);
    settings.logLevel = GetString(L"logging", L"logLevel", L"INFO");
    settings.logFilePath = GetString(L"logging", L"logFilePath", L"");
    settings.maxLogFileSize = GetDWORD(L"logging", L"maxLogFileSize", 10485760);
    settings.maxLogFiles = GetDWORD(L"logging", L"maxLogFiles", 5);
    settings.enableEventLog = GetBool(L"logging", L"enableEventLog", true);
    settings.eventLogSource = GetString(L"logging", L"eventLogSource", L"OIDCCredentialProvider");
    settings.logToConsole = GetBool(L"logging", L"logToConsole", false);
    return settings;
}

OIDCCredentialProvider::RegistrySettings OIDCCredentialProvider::ConfigurationManager::GetRegistrySettings() const {
    OIDCCredentialProvider::RegistrySettings settings = {};
    settings.rootKey = GetString(L"registry", L"rootKey", L"HKEY_LOCAL_MACHINE");
    settings.subKey = GetString(L"registry", L"subKey", L"SOFTWARE\\OIDCCredentialProvider");
    settings.configPath = GetString(L"registry", L"configPath", L"");
    settings.userConfigPath = GetString(L"registry", L"userConfigPath", L"");
    settings.autoRegister = GetBool(L"registry", L"autoRegister", false);
    settings.defaultEnabled = GetBool(L"registry", L"defaultEnabled", true);
    return settings;
}

OIDCCredentialProvider::NetworkingSettings OIDCCredentialProvider::ConfigurationManager::GetNetworkingSettings() const {
    OIDCCredentialProvider::NetworkingSettings settings = {};
    settings.userAgent = GetString(L"networking", L"userAgent", L"OIDCCredentialProvider/1.0");
    settings.connectTimeout = GetDWORD(L"networking", L"connectTimeout", 10000);
    settings.readTimeout = GetDWORD(L"networking", L"readTimeout", 30000);
    settings.maxRedirects = GetDWORD(L"networking", L"maxRedirects", 5);
    settings.enableSslVerification = GetBool(L"networking", L"enableSslVerification", true);
    settings.useSystemProxy = GetBool(L"networking", L"useSystemProxy", true);
    settings.proxyServer = GetString(L"networking", L"proxyServer", L"");
    settings.proxyPort = GetDWORD(L"networking", L"proxyPort", 8080);
    settings.proxyUsername = GetString(L"networking", L"proxyUsername", L"");
    settings.proxyPassword = GetString(L"networking", L"proxyPassword", L"");
    settings.bypassProxyForLocal = GetBool(L"networking", L"bypassProxyForLocal", true);
    settings.connectionTimeout = GetDWORD(L"networking", L"connectionTimeout", 10000);
    settings.maxRetries = static_cast<int>(GetDWORD(L"networking", L"maxRetries", 3));
    settings.retryDelay = GetDWORD(L"networking", L"retryDelay", 1000);
    return settings;
}

OIDCCredentialProvider::ComplianceSettings OIDCCredentialProvider::ConfigurationManager::GetComplianceSettings() const {
    OIDCCredentialProvider::ComplianceSettings settings = {};
    settings.enableCompliance = GetBool(L"compliance", L"enableCompliance", false);
    settings.complianceLevel = GetString(L"compliance", L"complianceLevel", L"standard");
    settings.requireMfa = GetBool(L"compliance", L"requireMfa", false);
    settings.allowedCountries = GetStringArray(L"compliance", L"allowedCountries");
    settings.blockedCountries = GetStringArray(L"compliance", L"blockedCountries");
    settings.requireDeviceCompliance = GetBool(L"compliance", L"requireDeviceCompliance", false);
    settings.auditMode = GetBool(L"compliance", L"auditMode", false);
    settings.reportingEndpoint = GetString(L"compliance", L"reportingEndpoint", L"");
    settings.nist80171Enabled = GetBool(L"compliance", L"nist80171Enabled", false);
    settings.fips140Enabled = GetBool(L"compliance", L"fips140Enabled", false);
    settings.auditLogging = GetBool(L"compliance", L"auditLogging", false);
    settings.dataEncryption = GetBool(L"compliance", L"dataEncryption", false);
    settings.accessControls = GetBool(L"compliance", L"accessControls", false);
    settings.incidentResponse = GetBool(L"compliance", L"incidentResponse", false);
    settings.securityAssessment = GetBool(L"compliance", L"securityAssessment", false);
    settings.systemConfiguration = GetBool(L"compliance", L"systemConfiguration", false);
    settings.maintenanceUpdates = GetBool(L"compliance", L"maintenanceUpdates", false);
    settings.mediaProtection = GetBool(L"compliance", L"mediaProtection", false);
    return settings;
}

OIDCCredentialProvider::WebViewSettings OIDCCredentialProvider::ConfigurationManager::GetWebViewSettings() const {
    OIDCCredentialProvider::WebViewSettings settings = {};
    settings.width = GetDWORD(L"webview", L"width", 800);
    settings.height = GetDWORD(L"webview", L"height", 600);
    settings.resizable = GetBool(L"webview", L"resizable", true);
    settings.showToolbar = GetBool(L"webview", L"showToolbar", false);
    settings.allowExternalNavigation = GetBool(L"webview", L"allowExternalNavigation", false);
    settings.userDataFolder = GetString(L"webview", L"userDataFolder", L"");
    settings.clearDataOnExit = GetBool(L"webview", L"clearDataOnExit", true);
    settings.enableDevTools = GetBool(L"webview", L"enableDevTools", false);
    settings.webView2RuntimePath = GetString(L"webview", L"webView2RuntimePath", L"");
    settings.enableJavaScript = GetBool(L"webview", L"enableJavaScript", true);
    settings.blockPopups = GetBool(L"webview", L"blockPopups", true);
    settings.enableConsoleLogging = GetBool(L"webview", L"enableConsoleLogging", false);
    settings.customUserAgent = GetString(L"webview", L"customUserAgent", L"");
    settings.navigationTimeout = GetDWORD(L"webview", L"navigationTimeout", 30000);
    settings.allowedDomains = GetStringArray(L"webview", L"allowedDomains");
    return settings;
}

OIDCCredentialProvider::AdvancedSettings OIDCCredentialProvider::ConfigurationManager::GetAdvancedSettings() const {
    OIDCCredentialProvider::AdvancedSettings settings = {};
    settings.enableTelemetry = GetBool(L"advanced", L"enableTelemetry", false);
    settings.telemetryEndpoint = GetString(L"advanced", L"telemetryEndpoint", L"");
    // Note: customHeaders map would need special parsing - skipping for now
    settings.enableExperimentalFeatures = GetBool(L"advanced", L"enableExperimentalFeatures", false);
    settings.enableBetaFeatures = GetBool(L"advanced", L"enableBetaFeatures", false);
    settings.enableCaching = GetBool(L"advanced", L"enableCaching", true);
    settings.cacheTimeout = GetDWORD(L"advanced", L"cacheTimeout", 3600);
    settings.maxCacheSize = GetDWORD(L"advanced", L"maxCacheSize", 104857600);
    settings.debugMode = GetBool(L"advanced", L"debugMode", false);
    settings.performanceLogging = GetBool(L"advanced", L"performanceLogging", false);
    settings.memoryOptimization = GetBool(L"advanced", L"memoryOptimization", true);
    settings.concurrentOperations = static_cast<int>(GetDWORD(L"advanced", L"concurrentOperations", 4));
    // Note: cacheSettings map would need special parsing - skipping for now
    settings.experimentalFeatures = GetStringArray(L"advanced", L"experimentalFeatures");
    settings.fallbackProvider = GetString(L"advanced", L"fallbackProvider", L"");
    settings.customExtensions = GetStringArray(L"advanced", L"customExtensions");
    settings.threadPoolSize = static_cast<int>(GetDWORD(L"advanced", L"threadPoolSize", 4));
    settings.operationTimeout = GetDWORD(L"advanced", L"operationTimeout", 60000);
    return settings;
}