#pragma once
#include <string>
#include <vector>
#include <map>
#include <memory>
#include <mutex>
#include <fstream>
#include <filesystem>

namespace OIDCCredentialProvider {

    struct OIDCSettings {
        std::wstring clientId;
        std::wstring clientSecret;
        std::wstring authority;
        std::wstring redirectUri;
        std::vector<std::wstring> scopes;
        std::wstring tenantId;
        std::wstring responseType;
        std::wstring responseMode;
        std::wstring additionalParameters;
        DWORD timeout;
        DWORD maxRetries;
        std::wstring logLevel;
    };

    struct AuthenticationSettings {
        std::vector<std::wstring> allowedUsers;
        bool requireMfa;
        bool cacheTokens;
        bool tokenValidation;
        DWORD sessionTimeout;
        DWORD refreshThreshold;
        bool maxLoginAttempts;
        bool lockoutDuration;
    };

    struct UISettings {
        std::wstring displayName;
        std::wstring description;
        std::wstring iconPath;
        std::wstring backgroundColor;
        std::wstring textColor;
        bool showAdvancedOptions;
        std::wstring customCss;
        std::wstring language;
        std::wstring theme;
    };

    struct SecuritySettings {
        bool encryptTokens;
        bool validateCertificates;
        bool requireHttps;
        std::vector<std::wstring> allowedDomains;
        std::vector<std::wstring> blockedDomains;
        bool enableAuditing;
        std::wstring auditLogPath;
        std::wstring securityLevel;
    };

    struct LoggingSettings {
        bool enableLogging;
        std::wstring logLevel;
        std::wstring logFilePath;
        DWORD maxLogFileSize;
        DWORD maxLogFiles;
        bool enableEventLog;
        std::wstring eventLogSource;
        bool logToConsole;
    };

    struct RegistrySettings {
        std::wstring rootKey;
        std::wstring subKey;
        std::wstring configPath;
        std::wstring userConfigPath;
        bool autoRegister;
        bool defaultEnabled;
    };

    struct NetworkingSettings {
        std::wstring userAgent;
        DWORD connectTimeout;
        DWORD readTimeout;
        DWORD maxRedirects;
        bool enableSslVerification;
        bool useSystemProxy;
        std::wstring proxyServer;
        DWORD proxyPort;
        std::wstring proxyUsername;
        std::wstring proxyPassword;
        bool bypassProxyForLocal;
        // Additional members used in ConfigurationManager.cpp
        DWORD connectionTimeout;
        int maxRetries;
        DWORD retryDelay;
    };

    struct ComplianceSettings {
        bool enableCompliance;
        std::wstring complianceLevel;
        bool requireMfa;
        std::vector<std::wstring> allowedCountries;
        std::vector<std::wstring> blockedCountries;
        bool requireDeviceCompliance;
        bool auditMode;
        std::wstring reportingEndpoint;
        // Additional members used in ConfigurationManager.cpp
        bool nist80171Enabled;
        bool fips140Enabled;
        bool auditLogging;
        bool dataEncryption;
        bool accessControls;
        bool incidentResponse;
        bool securityAssessment;
        bool systemConfiguration;
        bool maintenanceUpdates;
        bool mediaProtection;
    };

    struct WebViewSettings {
        DWORD width;
        DWORD height;
        bool resizable;
        bool showToolbar;
        bool allowExternalNavigation;
        std::wstring userDataFolder;
        bool clearDataOnExit;
        bool enableDevTools;
        // Additional members used in ConfigurationManager.cpp
        std::wstring webView2RuntimePath;
        bool enableJavaScript;
        bool blockPopups;
        bool enableConsoleLogging;
        std::wstring customUserAgent;
        DWORD navigationTimeout;
        std::vector<std::wstring> allowedDomains;
    };

    struct AdvancedSettings {
        bool enableTelemetry;
        std::wstring telemetryEndpoint;
        std::map<std::wstring, std::wstring> customHeaders;
        bool enableExperimentalFeatures;
        bool enableBetaFeatures;
        bool enableCaching;
        DWORD cacheTimeout;
        DWORD maxCacheSize;
        // Additional members used in ConfigurationManager.cpp
        bool debugMode;
        bool performanceLogging;
        bool memoryOptimization;
        int concurrentOperations;
        std::map<std::wstring, std::wstring> cacheSettings;
        std::vector<std::wstring> experimentalFeatures;
        std::wstring fallbackProvider;
        std::vector<std::wstring> customExtensions;
        int threadPoolSize;
        DWORD operationTimeout;
    };

    // Forward declarations
    class JsonValue;

    class ConfigurationManager {
    private:
        static std::unique_ptr<ConfigurationManager> instance_;
        static std::mutex instanceMutex_;
        
        std::wstring configFilePath_;
        mutable void* managedJsonObject_;  // Will hold JsonValue object
        mutable std::mutex configMutex_;
        mutable FILETIME lastModified_;

        // Private constructor for singleton
        ConfigurationManager();
        
        // Delete copy constructor and assignment operator
        ConfigurationManager(const ConfigurationManager&) = delete;
        ConfigurationManager& operator=(const ConfigurationManager&) = delete;
        
        // Helper methods for JSON access
        std::shared_ptr<JsonValue> GetJsonValue(const std::wstring& section, const std::wstring& key) const;
        
        // Private helper methods
        std::wstring GetWideString(const std::string& str) const;
        std::string GetNarrowString(const std::wstring& wstr) const;
        std::wstring ExpandEnvironmentVariables(const std::wstring& path) const;
        
        // Configuration file monitoring
        bool IsConfigurationModified() const;
        void RefreshIfNeeded() const;
        bool LoadConfiguration() const;

    public:
        // Destructor
        ~ConfigurationManager();
        
        // Singleton access
        static ConfigurationManager& GetInstance();
        
        // Reload configuration from file
        bool ReloadConfiguration();
        
        // Check if configuration is valid and loaded
        bool IsConfigurationLoaded() const;
        
        // Get configuration file path
        std::wstring GetConfigurationFilePath() const;
        
        // Get configuration sections
        OIDCSettings GetOIDCSettings() const;
        AuthenticationSettings GetAuthenticationSettings() const;
        UISettings GetUISettings() const;
        SecuritySettings GetSecuritySettings() const;
        LoggingSettings GetLoggingSettings() const;
        RegistrySettings GetRegistrySettings() const;
        NetworkingSettings GetNetworkingSettings() const;
        ComplianceSettings GetComplianceSettings() const;
        WebViewSettings GetWebViewSettings() const;
        AdvancedSettings GetAdvancedSettings() const;
        
        // Get individual configuration values with defaults
        std::wstring GetString(const std::wstring& section, const std::wstring& key, const std::wstring& defaultValue = L"") const;
        DWORD GetDWORD(const std::wstring& section, const std::wstring& key, DWORD defaultValue = 0) const;
        bool GetBool(const std::wstring& section, const std::wstring& key, bool defaultValue = false) const;
        std::vector<std::wstring> GetStringArray(const std::wstring& section, const std::wstring& key) const;
    };

    // Convenience macros for easier access
    #define CONFIG_MANAGER ConfigurationManager::GetInstance()
    #define GET_OIDC_SETTINGS() CONFIG_MANAGER.GetOIDCSettings()
    #define GET_AUTH_SETTINGS() CONFIG_MANAGER.GetAuthenticationSettings()
    #define GET_UI_SETTINGS() CONFIG_MANAGER.GetUISettings()
    #define GET_SECURITY_SETTINGS() CONFIG_MANAGER.GetSecuritySettings()
    #define GET_LOGGING_SETTINGS() CONFIG_MANAGER.GetLoggingSettings()
    #define GET_REGISTRY_SETTINGS() CONFIG_MANAGER.GetRegistrySettings()
    #define GET_NETWORKING_SETTINGS() CONFIG_MANAGER.GetNetworkingSettings()
    #define GET_COMPLIANCE_SETTINGS() CONFIG_MANAGER.GetComplianceSettings()
    #define GET_WEBVIEW_SETTINGS() CONFIG_MANAGER.GetWebViewSettings()
    #define GET_ADVANCED_SETTINGS() CONFIG_MANAGER.GetAdvancedSettings()

} // namespace OIDCCredentialProvider