#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

/**
 * Caricamento del firmware sulla scheda, senza avrdude ne' Arduino IDE.
 *
 * L'ATmega328P delle schede Uno ha il bootloader Optiboot: dopo un riavvio ascolta per circa un
 * secondo a 115200 baud 8N1 e parla STK500v1. Si scrive una pagina da 128 byte alla volta, poi
 * si rilegge tutto e si confronta: un firmware caricato e' sempre anche verificato.
 * Il bootloader non si tocca, quindi un caricamento fallito si ripete senza conseguenze.
 */
namespace local::flash {
    constexpr size_t PAGE = 128;            ///< byte per pagina della flash dell'ATmega328P
    constexpr size_t MAX_PROGRAM = 32256;   ///< 32 KB meno i 512 byte di Optiboot
    constexpr unsigned BOOTLOADER_BAUD = 115200;

    struct Image {
        std::vector<uint8_t> bytes; ///< dall'indirizzo 0; i buchi valgono 0xFF
        std::string error;          ///< vuoto se il file e' valido
    };

    /// Intel HEX (quello che produce arduino-cli) -> immagine della flash. Controlla ogni checksum.
    Image parseHex(const std::string &text);

    /// Il canale verso il bootloader: la porta seriale, o un bootloader finto nei test.
    class Link {
    public:
        virtual ~Link() = default;
        virtual bool write(const uint8_t *data, size_t size) = 0;
        /// Byte arrivati, attendendo al massimo ~50 ms: quanti, 0 se nessuno, -1 su errore.
        virtual int read(uint8_t *buffer, int size) = 0;
        /// Riavvia la scheda (DTR), cosi' parte il bootloader.
        virtual void reset() = 0;
    };

    /// fase ("sync", "write", "verify"), byte fatti, byte totali
    using Progress = std::function<void(const char *phase, size_t done, size_t total)>;

    /// Carica e verifica. "" se riuscito, altrimenti il motivo.
    std::string upload(Link &link, const Image &image, const Progress &progress = {});

    /// Come upload(), sulla porta seriale `device` (COM3, /dev/ttyUSB0).
    std::string uploadToPort(const std::string &device, const Image &image, const Progress &progress = {});
}
