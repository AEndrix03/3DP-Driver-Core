#include "Ports.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <windows.h>
#include <setupapi.h>
#endif

namespace local {
    namespace {
        std::string lower(std::string text) {
            for (char &c: text) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            return text;
        }

        /// Adattatori USB-seriale delle schede Arduino e dei cloni: WCH CH340, Arduino, FTDI, Silicon Labs CP210x.
        bool arduinoLike(const std::string &vid) {
            static const char *const known[] = {"1a86", "2341", "2a03", "0403", "10c4"};
            for (const char *v: known) if (vid == v) return true;
            return false;
        }

        std::string escape(const std::string &text) {
            std::string out;
            for (const char c: text) {
                if (c == '"' || c == '\\') out += '\\';
                if (static_cast<unsigned char>(c) >= 0x20) out += c;
            }
            return out;
        }
    }

#ifdef _WIN32
    std::vector<PortInfo> listPorts() {
        // classe "Ports" (COM e LPT) di Gestione dispositivi
        static const GUID ports = {0x4D36E978, 0xE325, 0x11CE, {0xBF, 0xC1, 0x08, 0x00, 0x2B, 0xE1, 0x03, 0x18}};
        std::vector<PortInfo> list;
        HDEVINFO set = SetupDiGetClassDevsA(&ports, nullptr, nullptr, DIGCF_PRESENT);
        if (set == INVALID_HANDLE_VALUE) return list;
        SP_DEVINFO_DATA info{};
        info.cbSize = sizeof(info);
        for (DWORD i = 0; SetupDiEnumDeviceInfo(set, i, &info); ++i) {
            HKEY key = SetupDiOpenDevRegKey(set, &info, DICS_FLAG_GLOBAL, 0, DIREG_DEV, KEY_READ);
            if (key == INVALID_HANDLE_VALUE) continue;
            char name[64] = {};
            DWORD size = sizeof(name) - 1, type = 0;
            const LONG read = RegQueryValueExA(key, "PortName", nullptr, &type, reinterpret_cast<BYTE *>(name), &size);
            RegCloseKey(key);
            if (read != ERROR_SUCCESS || type != REG_SZ) continue;
            PortInfo port;
            port.device = std::string(name, strnlen(name, sizeof(name)));
            if (port.device.rfind("COM", 0) != 0) continue; // stampanti parallele (LPT)

            char text[512] = {};
            if (SetupDiGetDeviceRegistryPropertyA(set, &info, SPDRP_FRIENDLYNAME, nullptr, reinterpret_cast<BYTE *>(text),
                                                  sizeof(text) - 1, nullptr)) {
                port.description = text;
            }
            std::memset(text, 0, sizeof(text));
            // "USB\VID_1A86&PID_7523&REV_0264"
            if (SetupDiGetDeviceRegistryPropertyA(set, &info, SPDRP_HARDWAREID, nullptr, reinterpret_cast<BYTE *>(text),
                                                  sizeof(text) - 2, nullptr)) {
                const std::string id = lower(text);
                const size_t vid = id.find("vid_"), pid = id.find("pid_");
                if (vid != std::string::npos && vid + 8 <= id.size()) port.vid = id.substr(vid + 4, 4);
                if (pid != std::string::npos && pid + 8 <= id.size()) port.pid = id.substr(pid + 4, 4);
            }
            port.likely = arduinoLike(port.vid);
            list.push_back(port);
        }
        SetupDiDestroyDeviceInfoList(set);
        std::sort(list.begin(), list.end(), [](const PortInfo &a, const PortInfo &b) {
            return a.device.size() != b.device.size() ? a.device.size() < b.device.size() : a.device < b.device;
        });
        return list;
    }
#else
    namespace {
        std::string readLine(const std::filesystem::path &file) {
            std::ifstream in(file);
            std::string line;
            std::getline(in, line);
            return line;
        }
    }

    std::vector<PortInfo> listPorts() {
        namespace fs = std::filesystem;
        std::vector<PortInfo> list;
        std::error_code ec;
        for (const auto &entry: fs::directory_iterator("/sys/class/tty", ec)) {
            const std::string name = entry.path().filename().string();
            if (name.rfind("ttyUSB", 0) != 0 && name.rfind("ttyACM", 0) != 0) continue;
            PortInfo port;
            port.device = "/dev/" + name;
            // la cartella del dispositivo USB (quella con idVendor) sta qualche livello sopra l'interfaccia
            for (fs::path p = fs::canonical(entry.path() / "device", ec); !ec && p.has_relative_path() && p != "/sys";
                 p = p.parent_path()) {
                if (!fs::exists(p / "idVendor", ec)) continue;
                port.vid = lower(readLine(p / "idVendor"));
                port.pid = lower(readLine(p / "idProduct"));
                const std::string maker = readLine(p / "manufacturer"), product = readLine(p / "product");
                port.description = maker.empty() ? product : product.empty() ? maker : maker + " " + product;
                break;
            }
            ec.clear();
            if (port.description.empty()) port.description = name;
            port.likely = arduinoLike(port.vid);
            list.push_back(port);
        }
        std::sort(list.begin(), list.end(), [](const PortInfo &a, const PortInfo &b) { return a.device < b.device; });

        // /dev/3dp: il nome stabile dato dalla regola udev (LINUX.md); sostituisce la porta a cui punta
        const fs::path stable = fs::canonical("/dev/3dp", ec);
        if (!ec) {
            PortInfo port;
            port.device = "/dev/3dp";
            port.likely = true;
            port.description = "udev rule 3dp -> " + stable.string();
            for (auto it = list.begin(); it != list.end(); ++it) {
                if (it->device != stable.string()) continue;
                port.description = it->description + " (" + stable.string() + ")";
                port.vid = it->vid;
                port.pid = it->pid;
                list.erase(it);
                break;
            }
            list.insert(list.begin(), port);
        }
        return list;
    }
#endif

    std::string pickPort(std::string &error) {
        const auto ports = listPorts();
        std::vector<const PortInfo *> likely, usb;
        for (const auto &port: ports) {
            if (port.device == "/dev/3dp") return port.device;
            if (port.likely) likely.push_back(&port);
            if (!port.vid.empty()) usb.push_back(&port);
        }
        if (likely.size() == 1) return likely.front()->device;
        // nessun adattatore noto: va bene solo se c'e' un'unica porta USB (le seriali della scheda madre no)
        if (likely.empty() && usb.size() == 1) return usb.front()->device;

        std::ostringstream out;
        if (ports.empty()) {
            out << "no serial port found: is the board connected with a data USB cable?";
#ifdef _WIN32
            out << " On CH340 clones Windows also needs the WCH driver (see INSTALL.md)";
#endif
        } else {
            out << (likely.size() > 1 ? "more than one board found, choose with --port:" : "no Arduino board found, choose with --port:");
            for (const auto &port: ports) out << " " << port.device << (port.description.empty() ? "" : " (" + port.description + ")");
        }
        error = out.str();
        return "";
    }

    std::string portsJson(const std::vector<PortInfo> &ports) {
        std::string error;
        const std::string chosen = pickPort(error);
        std::ostringstream out;
        out << "{\"ok\":true,\"chosen\":\"" << escape(chosen) << "\",\"why\":\"" << escape(error) << "\",\"ports\":[";
        for (size_t i = 0; i < ports.size(); ++i) {
            const auto &p = ports[i];
            out << (i ? "," : "") << "{\"device\":\"" << escape(p.device) << "\",\"description\":\"" << escape(p.description)
                << "\",\"vid\":\"" << escape(p.vid) << "\",\"pid\":\"" << escape(p.pid) << "\",\"arduino\":"
                << (p.likely ? "true" : "false") << "}";
        }
        out << "]}";
        return out.str();
    }
}
