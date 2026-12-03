#pragma once
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace nt1::mqtt {
inline std::string setting(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return value && *value ? value : fallback;
}

inline std::vector<std::string> client_options() {
    const auto home = setting("HOME", "");
    const auto dir = setting("NT1_CERT_DIR", home.empty() ? "" : home + "/.nt1-demo/certs");
    auto certificate = [&](const char* name, const char* filename) {
        const auto path = setting(name, dir.empty() ? "" : dir + "/" + filename);
        if (!std::filesystem::is_regular_file(path) || !std::ifstream(path))
            throw std::runtime_error(std::string("Missing or unreadable mTLS file: ") + name + " (" + path + ")");
        return path;
    };
    return {"-V", "mqttv5", "-h", setting("MQTT_HOST", "127.0.0.1"), "-p", setting("MQTT_PORT", "8883"),
            "--cafile", certificate("MQTT_CA", "ca.crt"), "--cert", certificate("MQTT_CERT", "client.crt"),
            "--key", certificate("MQTT_KEY", "client.key"), "--tls-version", "tlsv1.2"};
}
} // namespace nt1::mqtt
