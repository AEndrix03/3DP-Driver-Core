#pragma once

#include <string>
#include <vector>

namespace local {

    /// Una porta seriale presente nel sistema.
    struct PortInfo {
        std::string device;      ///< da passare a --port: "COM3", "/dev/ttyUSB0", "/dev/3dp"
        std::string description; ///< come la chiama il sistema: "USB-SERIAL CH340 (COM3)", "USB Serial"
        std::string vid, pid;    ///< USB, esadecimale minuscolo ("1a86"); vuoti se non e' USB
        bool likely = false;     ///< adattatore usato dalle schede Arduino (CH340, Arduino, FTDI, CP210x)
    };

    /// Porte seriali presenti adesso. Su Linux /dev/3dp (regola udev di LINUX.md) viene per prima.
    std::vector<PortInfo> listPorts();

    /**
     * La porta della stampante, scelta senza chiedere: /dev/3dp se c'e', altrimenti l'unico adattatore
     * da Arduino, altrimenti l'unica porta. Se non si puo' scegliere ritorna "" e spiega in `error`.
     */
    std::string pickPort(std::string &error);

    /// Elenco in JSON (per "3dp ports").
    std::string portsJson(const std::vector<PortInfo> &ports);
}
