#!/usr/bin/env bash
# Installa "3dp" (servizio locale della stampante, senza Kafka) per l'utente corrente.
#
#   curl -fsSL https://github.com/AEndrix03/3DP-Driver-Core/releases/latest/download/install.sh | bash
#   ./install.sh                    # dal pacchetto estratto: installa quello, senza scaricare
#
# Opzioni (con "| bash -s -- <opzioni>" quando arriva da curl):
#   --version v0.1.0   una release precisa invece dell'ultima
#   --service          avvio automatico (servizio systemd dell'utente)
#   --flash            alla fine carica il firmware sulla scheda collegata
#   --yes              risponde si' alle domande (permessi della porta, regola udev)
#   --prefix <dir>     dove installare (default ~/.local: programma in lib/3dp, comando in bin)
#
# Cosa fa: copia il programma, da' all'utente l'accesso alle porte seriali (gruppo dialout/uucp),
# crea /dev/3dp con una regola udev (nome fisso, ModemManager lontano). Le ultime due chiedono sudo
# e vengono chieste prima. Niente altro viene installato o modificato.
set -euo pipefail

REPO="AEndrix03/3DP-Driver-Core"
USER="${USER:-$(id -un)}"
VERSION="latest"
PREFIX="${PREFIX:-$HOME/.local}"
SERVICE=""
FLASH=""
YES=""
while [ $# -gt 0 ]; do
    case "$1" in
        --version) VERSION="$2"; shift ;;
        --prefix) PREFIX="$2"; shift ;;
        --service) SERVICE=1 ;;
        --flash) FLASH=1 ;;
        --yes | -y) YES=1 ;;
        -h | --help) sed -n '2,17p' "$0" 2>/dev/null || true; exit 0 ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

say() { printf '\033[1m3dp:\033[0m %s\n' "$*"; }
warn() { printf '\033[1;33m3dp:\033[0m %s\n' "$*" >&2; }
die() { printf '\033[1;31m3dp:\033[0m %s\n' "$*" >&2; exit 1; }

# Domanda si'/no. Con "curl | bash" lo stdin e' lo script: si legge dal terminale.
ask() {
    [ -n "$YES" ] && return 0
    if [ -r /dev/tty ]; then
        printf '%s [s/N] ' "$1" > /dev/tty
        local answer=""
        read -r answer < /dev/tty || true
        case "$answer" in s | S | si | y | Y | yes) return 0 ;; esac
    fi
    return 1
}

[ "$(uname -s)" = "Linux" ] || die "this script is for Linux; on Windows use install.ps1 (see INSTALL.md)"
case "$(uname -m)" in
    x86_64 | amd64) ARCH="x64" ;;
    aarch64 | arm64) ARCH="arm64" ;;
    *) die "no ready-made package for $(uname -m): build it from source (LINUX.md, tools/build_local.sh)" ;;
esac

# --- il pacchetto: quello accanto allo script, oppure scaricato dalla release ---
WORK=""
cleanup() { if [ -n "$WORK" ]; then rm -rf "$WORK"; fi; }
trap cleanup EXIT
SOURCE=""
SELF_DIR="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" 2>/dev/null && pwd || true)"
if [ -n "$SELF_DIR" ] && [ -x "$SELF_DIR/bin/3dp" ]; then
    SOURCE="$SELF_DIR"
    say "installing the package in $SOURCE"
else
    if [ "$VERSION" = "latest" ]; then
        URL="https://github.com/$REPO/releases/latest/download/3dp-linux-$ARCH.tar.gz"
    else
        URL="https://github.com/$REPO/releases/download/$VERSION/3dp-linux-$ARCH.tar.gz"
    fi
    WORK="$(mktemp -d)"
    say "downloading $URL"
    if command -v curl >/dev/null 2>&1; then
        curl -fL --progress-bar -o "$WORK/3dp.tar.gz" "$URL" || die "download failed"
    elif command -v wget >/dev/null 2>&1; then
        wget -q --show-progress -O "$WORK/3dp.tar.gz" "$URL" || die "download failed"
    else
        die "curl or wget is needed to download the package"
    fi
    tar -xzf "$WORK/3dp.tar.gz" -C "$WORK" || die "the downloaded package is damaged"
    SOURCE="$WORK/3dp"
    [ -x "$SOURCE/bin/3dp" ] || die "the package does not contain bin/3dp"
fi

# Il programma deve partire qui: glibc troppo vecchia o architettura sbagliata si vedono subito
"$SOURCE/bin/3dp" version >/dev/null 2>&1 ||
    die "the program does not start on this system (glibc 2.35 or newer is needed): build it from source, see LINUX.md"

# --- copia: $PREFIX/lib/3dp (programma, profilo dello slicer, firmware) e il comando in $PREFIX/bin ---
TARGET="$PREFIX/lib/3dp"
if command -v systemctl >/dev/null 2>&1 && systemctl --user is-active --quiet 3dp.service 2>/dev/null; then
    say "stopping the 3dp service to replace it"
    systemctl --user stop 3dp.service
    RESTART=1
fi
mkdir -p "$TARGET" "$PREFIX/bin"
rm -rf "$TARGET/bin" "$TARGET/config" "$TARGET/firmware"
cp -R "$SOURCE/bin" "$SOURCE/config" "$SOURCE/firmware" "$TARGET/"
cp "$SOURCE/INSTALL.md" "$TARGET/" 2>/dev/null || true
ln -sf "$TARGET/bin/3dp" "$PREFIX/bin/3dp"
say "installed $("$PREFIX/bin/3dp" version) in $TARGET"
case ":$PATH:" in
    *":$PREFIX/bin:"*) ;;
    *) warn "$PREFIX/bin is not in PATH: add  export PATH=\"$PREFIX/bin:\$PATH\"  to ~/.bashrc (or open a new terminal)" ;;
esac

# --- accesso alle porte seriali ---
GROUP=""
for candidate in dialout uucp; do
    if getent group "$candidate" >/dev/null 2>&1; then GROUP="$candidate"; break; fi
done
NEED_RELOGIN=""
if [ -n "$GROUP" ] && ! id -nG "$USER" | tr ' ' '\n' | grep -qx "$GROUP"; then
    if ask "Allow $USER to use serial ports (group $GROUP, needs sudo)?"; then
        sudo usermod -aG "$GROUP" "$USER" && NEED_RELOGIN=1
    else
        warn "without group $GROUP the board cannot be opened: sudo usermod -aG $GROUP $USER"
    fi
fi

RULE=/etc/udev/rules.d/99-3dp.rules
if [ -d /etc/udev/rules.d ] && [ ! -f "$RULE" ]; then
    if ask "Create /dev/3dp for the board and keep ModemManager away from it (udev rule, needs sudo)?"; then
        # CH340 (cloni), Arduino Uno originale; GROUP e MODE come le porte normali
        sudo tee "$RULE" >/dev/null <<EOF
SUBSYSTEM=="tty", ATTRS{idVendor}=="1a86", ATTRS{idProduct}=="7523", SYMLINK+="3dp", GROUP="${GROUP:-dialout}", MODE="0660", ENV{ID_MM_DEVICE_IGNORE}="1"
SUBSYSTEM=="tty", ATTRS{idVendor}=="2341", ATTRS{idProduct}=="0043", SYMLINK+="3dp", GROUP="${GROUP:-dialout}", MODE="0660", ENV{ID_MM_DEVICE_IGNORE}="1"
SUBSYSTEM=="tty", ATTRS{idVendor}=="2a03", ATTRS{idProduct}=="0043", SYMLINK+="3dp", GROUP="${GROUP:-dialout}", MODE="0660", ENV{ID_MM_DEVICE_IGNORE}="1"
EOF
        sudo udevadm control --reload-rules && sudo udevadm trigger --subsystem-match=tty || true
        say "udev rule created: the board is /dev/3dp"
    fi
fi

if command -v brltty >/dev/null 2>&1; then
    warn "brltty is installed: it grabs CH340 boards (the port disappears). If you do not use a braille display: sudo apt-get remove brltty"
fi

# --- avvio automatico ---
if [ -n "$SERVICE" ]; then
    command -v systemctl >/dev/null 2>&1 || die "systemd is not available: start it with 3dp serve"
    mkdir -p "$HOME/.config/systemd/user"
    cat > "$HOME/.config/systemd/user/3dp.service" <<EOF
[Unit]
Description=3dp - local 3D printer service
After=network.target

[Service]
ExecStart=$PREFIX/bin/3dp serve
Restart=on-failure
RestartSec=5

[Install]
WantedBy=default.target
EOF
    systemctl --user daemon-reload
    systemctl --user enable 3dp.service >/dev/null
    RESTART=1
    say "automatic start enabled (systemctl --user status 3dp; logs: journalctl --user -u 3dp)"
    say "to start it at power on even without logging in: sudo loginctl enable-linger $USER"
fi

if [ -n "$FLASH" ]; then
    if [ -n "$NEED_RELOGIN" ]; then
        warn "log out and in again (serial port permission), then run: 3dp flash"
    else
        "$PREFIX/bin/3dp" flash || warn "flash failed: see the message above, then run 3dp flash again"
    fi
fi

if [ -n "${RESTART:-}" ]; then
    if [ -n "$NEED_RELOGIN" ]; then
        warn "the service starts after you log out and in again (serial port permission)"
    else
        systemctl --user restart 3dp.service
    fi
fi

echo
say "done. Next steps:"
[ -n "$NEED_RELOGIN" ] && echo "  - log out and in again, so the serial port permission applies"
echo "  - try it without a board:   3dp serve --sim --open"
echo "  - with the board connected: 3dp flash   (once, writes the firmware)"
echo "                              3dp serve --open"
echo "  - page: http://127.0.0.1:7333   guide: $TARGET/INSTALL.md"
