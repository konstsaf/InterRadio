# InterRadio documentation

[Русский индекс](ru/README.md) · [Project README](../README.en.md)

- [Build, flashing and operating guide](device-guide.md)
- [Software architecture](architecture.md)
- [Requirements and hardware configuration](requirements.md)
- [Station catalog: model, storage and API](station-catalog.md)
- [Language-pack format and runtime](localization.md)
- [ADR-0001: platform and dependencies](decisions/0001-platform-stack.md)
- [Third-party notices](../THIRD_PARTY_NOTICES.md) · [Russian](ru/third-party-notices.md)
- [Release bundle and validation checklist](../release/README.md)

The documents describe the current implementation. Limitations and features explicitly marked as not implemented must not be treated as delivered functionality.

Build: pio run -e esp32s3_devkitc1.
OTA image: .pio/build/esp32s3_devkitc1/firmware.bin.
Language packages: python3 tools/build_language_packs.py --all; output directory dist/.

Project license: GPL-3.0-only. Third-party components retain their own licenses.
