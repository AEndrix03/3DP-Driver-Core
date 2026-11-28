#include "Flasher.hpp"
#include "local/NativeSerialPort.hpp"

#include <chrono>
#include <cstdio>
#include <sstream>
#include <thread>

namespace local::flash {
    namespace {
        // STK500v1, il sottoinsieme che Optiboot capisce
        constexpr uint8_t GET_SYNC = 0x30, READ_SIGN = 0x75, ENTER_PROGMODE = 0x50, LEAVE_PROGMODE = 0x51,
                LOAD_ADDRESS = 0x55, PROG_PAGE = 0x64, READ_PAGE = 0x74, CRC_EOP = 0x20, INSYNC = 0x14, OK = 0x10;

        int hexDigit(char c) {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'A' && c <= 'F') return c - 'A' + 10;
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            return -1;
        }

        std::string hex2(unsigned value) {
            char text[8];
            std::snprintf(text, sizeof(text), "%02X", value & 0xFF);
            return text;
        }

        class Session {
        public:
            explicit Session(Link &link) : link_(link) {}

            /// Invia `command` e attende INSYNC, `payload` byte e OK.
            bool exchange(const std::vector<uint8_t> &command, size_t payload, std::vector<uint8_t> *out = nullptr,
                          int timeoutMs = 500) {
                if (!link_.write(command.data(), command.size())) return false;
                std::vector<uint8_t> reply;
                if (!receive(payload + 2, reply, timeoutMs)) return false;
                if (reply.front() != INSYNC || reply.back() != OK) return false;
                if (out) out->assign(reply.begin() + 1, reply.end() - 1);
                return true;
            }

            /// Dopo un riavvio: tentativi di sincronizzazione finche' il bootloader risponde (lui attende ~1 s).
            bool sync() {
                for (int attempt = 0; attempt < 8; ++attempt) {
                    drain();
                    const uint8_t command[] = {GET_SYNC, CRC_EOP};
                    if (!link_.write(command, sizeof(command))) return false;
                    std::vector<uint8_t> reply;
                    if (receive(2, reply, 150) && reply[0] == INSYNC && reply[1] == OK) {
                        drain(); // risposte ai tentativi precedenti arrivate in ritardo
                        return true;
                    }
                }
                return false;
            }

        private:
            bool receive(size_t count, std::vector<uint8_t> &out, int timeoutMs) {
                const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
                while (out.size() < count) {
                    uint8_t buffer[300];
                    const int want = static_cast<int>(std::min(sizeof(buffer), count - out.size()));
                    const int got = link_.read(buffer, want);
                    if (got < 0) return false;
                    out.insert(out.end(), buffer, buffer + got);
                    if (out.size() < count && std::chrono::steady_clock::now() > deadline) return false;
                }
                return true;
            }

            void drain() {
                uint8_t buffer[64];
                for (int i = 0; i < 40 && link_.read(buffer, sizeof(buffer)) > 0; ++i) {}
            }

            Link &link_;
        };

        std::vector<uint8_t> loadAddress(size_t byteAddress) {
            const size_t word = byteAddress / 2; // il bootloader conta in parole da 16 bit
            return {LOAD_ADDRESS, static_cast<uint8_t>(word & 0xFF), static_cast<uint8_t>(word >> 8), CRC_EOP};
        }
    }

    Image parseHex(const std::string &text) {
        Image image;
        std::istringstream in(text);
        std::string line;
        size_t base = 0, number = 0;
        bool ended = false;
        auto fail = [&](const std::string &why) {
            image.bytes.clear();
            image.error = "line " + std::to_string(number) + ": " + why;
            return image;
        };
        while (std::getline(in, line)) {
            ++number;
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (line.empty()) continue;
            if (ended) return fail("data after the end record");
            if (line[0] != ':' || line.size() < 11 || (line.size() - 1) % 2 != 0) return fail("not an Intel HEX record");
            std::vector<uint8_t> record;
            for (size_t i = 1; i < line.size(); i += 2) {
                const int high = hexDigit(line[i]), low = hexDigit(line[i + 1]);
                if (high < 0 || low < 0) return fail("not a hexadecimal digit");
                record.push_back(static_cast<uint8_t>(high * 16 + low));
            }
            uint8_t sum = 0;
            for (const uint8_t b: record) sum = static_cast<uint8_t>(sum + b);
            if (sum != 0) return fail("checksum mismatch");
            const size_t length = record[0];
            if (record.size() != length + 5) return fail("length does not match the record");
            const size_t address = (static_cast<size_t>(record[1]) << 8) | record[2];
            const uint8_t type = record[3];
            if (type == 0x00) {
                const size_t start = base + address;
                if (start + length > MAX_PROGRAM) {
                    return fail("data at 0x" + hex2(static_cast<unsigned>(start >> 8)) + hex2(static_cast<unsigned>(start)) +
                                " is beyond the program space (32256 bytes, the rest is the bootloader)");
                }
                if (image.bytes.size() < start + length) image.bytes.resize(start + length, 0xFF);
                for (size_t i = 0; i < length; ++i) image.bytes[start + i] = record[4 + i];
            } else if (type == 0x01) {
                ended = true;
            } else if (type == 0x02 && length == 2) {
                base = ((static_cast<size_t>(record[4]) << 8) | record[5]) * 16;
            } else if (type == 0x04 && length == 2) {
                base = ((static_cast<size_t>(record[4]) << 8) | record[5]) << 16;
            } else if (type != 0x03 && type != 0x05) {
                return fail("unknown record type " + hex2(type));
            }
        }
        if (!ended) return fail("missing end record (file cut short?)");
        if (image.bytes.empty()) return fail("no data");
        return image;
    }

    std::string upload(Link &link, const Image &image, const Progress &progress) {
        if (!image.error.empty()) return "invalid firmware image: " + image.error;
        if (image.bytes.empty() || image.bytes.size() > MAX_PROGRAM) return "invalid firmware image size";
        const auto report = [&](const char *phase, size_t done, size_t total) {
            if (progress) progress(phase, done, total);
        };

        Session session(link);
        report("sync", 0, 1);
        bool synced = false;
        for (int attempt = 0; attempt < 3 && !synced; ++attempt) {
            link.reset();
            std::this_thread::sleep_for(std::chrono::milliseconds(100)); // Optiboot parte dopo il riavvio
            synced = session.sync();
        }
        if (!synced) {
            return "the bootloader did not answer: check that the board is an Arduino Uno (ATmega328P with Optiboot), "
                   "that no other program holds the port and that the USB cable carries data";
        }

        std::vector<uint8_t> signature;
        if (!session.exchange({READ_SIGN, CRC_EOP}, 3, &signature)) return "cannot read the chip signature";
        // 1E 95 0F = ATmega328P, 1E 95 14 = ATmega328 (stessa flash)
        if (signature[0] != 0x1E || signature[1] != 0x95 || (signature[2] != 0x0F && signature[2] != 0x14)) {
            return "unexpected chip signature " + hex2(signature[0]) + " " + hex2(signature[1]) + " " + hex2(signature[2]) +
                   ": this firmware is for the ATmega328P (Arduino Uno)";
        }
        if (!session.exchange({ENTER_PROGMODE, CRC_EOP}, 0)) return "the bootloader refused programming mode";

        const size_t pages = (image.bytes.size() + PAGE - 1) / PAGE, total = pages * PAGE;
        std::vector<uint8_t> padded(image.bytes);
        padded.resize(total, 0xFF);

        for (size_t page = 0; page < pages; ++page) {
            const size_t at = page * PAGE;
            if (!session.exchange(loadAddress(at), 0)) return "no answer while setting address " + std::to_string(at);
            std::vector<uint8_t> command{PROG_PAGE, 0, static_cast<uint8_t>(PAGE), 'F'};
            command.insert(command.end(), padded.begin() + static_cast<long>(at), padded.begin() + static_cast<long>(at + PAGE));
            command.push_back(CRC_EOP);
            if (!session.exchange(command, 0, nullptr, 1000)) return "page at " + std::to_string(at) + " was not written";
            report("write", at + PAGE, total);
        }

        for (size_t page = 0; page < pages; ++page) {
            const size_t at = page * PAGE;
            std::vector<uint8_t> back;
            if (!session.exchange(loadAddress(at), 0) ||
                !session.exchange({READ_PAGE, 0, static_cast<uint8_t>(PAGE), 'F', CRC_EOP}, PAGE, &back)) {
                return "no answer while reading back address " + std::to_string(at);
            }
            for (size_t i = 0; i < PAGE; ++i) {
                if (back[i] != padded[at + i]) {
                    return "verification failed at byte " + std::to_string(at + i) + " (written " + hex2(padded[at + i]) +
                           ", read " + hex2(back[i]) + "): flash it again";
                }
            }
            report("verify", at + PAGE, total);
        }

        // il bootloader avvia il firmware appena caricato
        if (!session.exchange({LEAVE_PROGMODE, CRC_EOP}, 0)) return "the bootloader did not confirm the end (firmware verified)";
        return "";
    }

    namespace {
        class PortLink : public Link {
        public:
            explicit PortLink(NativeSerialPort &port) : port_(port) {}

            bool write(const uint8_t *data, size_t size) override {
                port_.sendRaw(std::string(reinterpret_cast<const char *>(data), size));
                return port_.isOpen();
            }

            int read(uint8_t *buffer, int size) override {
                return port_.readBytes(reinterpret_cast<char *>(buffer), size);
            }

            void reset() override { port_.pulseReset(); }

        private:
            NativeSerialPort &port_;
        };
    }

    std::string uploadToPort(const std::string &device, const Image &image, const Progress &progress) {
        NativeSerialPort port(device, BOOTLOADER_BAUD, 1);
        if (!port.isOpen()) return port.lastError();
        PortLink link(port);
        return upload(link, image, progress);
    }
}
