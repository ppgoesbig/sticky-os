# Security

If you find a way to read a stored password, key or token from the board
without its USB cable, or any other security problem, please don't open a
public issue. Use GitHub's private reporting instead: **Security → Report a
vulnerability** on <https://github.com/Sticky-OS/sticky-os/security>.

## What to know before you rely on it

- **The USB cable is full access, unless the lock is on** (this fork,
  Settings → Lock, below). Without it, the board's flash isn't encrypted and
  secure boot isn't on. Anyone who has the board and a USB cable can read
  everything stored on it (`esptool read_flash`): the WiFi passwords, the
  OpenAI key, the MQTT password and the InfluxDB token, your notes and
  photos. The serial port also takes commands without a password, by design.
  Over the setup protocol (USB or Bluetooth) secrets can be written but are
  never sent back.
- **The lock** asks for a 6-digit PIN after 12 hours untouched (or 1, 4, 24),
  after 3 days in use without the PIN or a trusted WiFi, and at any start from
  off, which includes the reset a USB connection causes.
  - *Encrypted (AES-256-GCM):* notes, Ask's chats, waiting recordings, habits,
    and the settings' WiFi networks, passwords, keys, tokens, calendar links,
    town and transit stops. *Not encrypted:* photos on the board, recipes,
    games, battery readings, the other settings, and everything on the SD card.
  - The key is made from the PIN and a secret in the chip (an eFuse block, which
    software can use but not read), so a copy of the flash can't be opened
    elsewhere. Writing that secret is permanent; the board asks first.
  - Secure boot stays off so your own builds still install. So someone skilled
    could put their own firmware on the chip and try PINs there, about a second
    each: up to 11 days for all of them. The waits after wrong PINs are the
    firmware's and don't slow that down. Change your passwords and keys if you
    lose the board.
  - Until the PIN is due, whoever holds the board can use it.
  - Joining a trusted WiFi restarts the countdown. It has to have a password,
    and the board has to join it (WPA2 or later), so a network that copies the
    name isn't enough.
  - A forgotten PIN can't be recovered: *Forgot?* erases the private data.
- **Bluetooth** is only on in setup mode, which you start on the board. It
  needs the 6-digit code the board shows, and the link is encrypted (LE
  Secure Connections).
- **Releases aren't signed yet.** The board installs only from
  `github.com/Sticky-OS/sticky-os` releases over https (the certificate is
  checked), checks the size and SHA-256 published with the release and the
  image's own hash, and never installs an older version. But the checksum
  comes from the same release as the image, so it protects against a broken
  download, not against someone who could publish a release on the project.
  That is why **installing updates by itself is off by default**
  (`update.auto`): Settings → Software update shows a new version, and
  Install puts it on.
- **A custom release feed** (`update.url`, for forks) must be https; plain
  http works only in a build made with `-DSTICKY_OTA_ALLOW_HTTP` for testing.
- **Your own services.** `influx.url` may be `http://` and `mqtt.tls` may be
  turned off; the token and the password then travel in clear on your
  network. Use https and TLS unless the network is yours alone.
